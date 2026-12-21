// MCTS nodes, expansion, selection, simulations, and root integration.
// Compiled into the single engine translation unit by ../amalgamate.py.
#ifdef USE_LEELA
namespace LeelaDNN {
    bool evaluate_position(const Position&, std::vector<float>&, float&);
    bool enabled();
}
#endif

struct MCTSNode {
    MCTSNode* parent = nullptr;
    Move move = 0;
    int side = WHITE;
    U64 key = 0;
    int visits = 0;
    double valueSum = 0.0; // always from the root side's perspective
    double valueSqSum = 0.0; // second moment for variance-aware exploration
    float prior = 1.0f;
    float evalValue = 0.0f; // always from the root side's perspective
    bool hasEval = false;
    bool expanded = false;
    std::vector<std::pair<Move, float>> unexpanded;
    std::vector<MCTSNode*> children;
};

static float mcts_move_weight(const Position& p, Move m) {
    float score = 0.0f;
    int victim = mtype(m) == EP ? PAWN : ptype(p.board[mto(m)]);
    if (victim) score += 0.7f + std::min(1.0f, PieceValue[victim] / 2600.0f);
    if (mtype(m) == PROMO) score += 1.5f + PieceValue[mpromo(m)] / 2600.0f;
    if (p.gives_check(m)) score += 0.8f;
    if (!victim && mtype(m) != PROMO) {
        int f = mfrom(m), t = mto(m);
        int center = 6 - (std::abs(3 - (t & 7)) + std::abs(3 - (t >> 3)));
        score += 0.035f * center;
        if (ptype(p.board[f]) == KNIGHT || ptype(p.board[f]) == BISHOP) score += 0.08f;
    }
    return score;
}

static float mcts_pvs_prior(
    Thread& worker,
    const Position& pos,
    Move move,
    int depth = 2
) {
    // Run a genuine shallow alpha-beta/PVS search from the child position.
    // The returned score is converted back to the root side's perspective.
    worker.pos.copy_from(pos);
    worker.pos.do_move(move);

    for (auto& frame : worker.stackArr) {
        frame = Stack();
        frame.cont = &worker.cont[0][0][0];
    }
    worker.pvIdx = 0;
    worker.nmpMinPly = 0;
    worker.selDepth = 0;

    const Value childScore =
        worker.search<false>(-INF, INF, depth, 1, false);
    const double rootScore =
        -(double)childScore * 100.0 / PAWN_CP;

    return (float)rootScore;
}

static int mcts_policy_index(Move m) {
    const int from = mfrom(m), to = mto(m);
    auto baseMove = [](int a, int b) {
        const int df = std::abs((a & 7) - (b & 7));
        const int dr = std::abs((a >> 3) - (b >> 3));
        return a != b && (df == 0 || dr == 0 || df == dr ||
            (df == 1 && dr == 2) || (df == 2 && dr == 1));
    };
    int base = 0;
    for (int s = 0; s < from; ++s)
        for (int t = 0; t < 64; ++t)
            if (baseMove(s, t)) ++base;
    for (int t = 0; t < to; ++t)
        if (baseMove(from, t)) ++base;
    if (!baseMove(from, to)) return -1;

    if (mtype(m) != PROMO || mpromo(m) == KNIGHT)
        return base;

    const int pt = mpromo(m);
    const int promoOrder = pt == QUEEN ? 0 : pt == ROOK ? 1 : pt == BISHOP ? 2 : -1;
    if (promoOrder < 0) return base;

    int pair = 0;
    for (int s = 48; s < 56; ++s) {
        for (int t = 56; t < 64; ++t) {
            if (std::abs((s & 7) - (t & 7)) > 1) continue;
            if (s == from && t == to)
                return 1792 + pair * 3 + promoOrder;
            ++pair;
        }
    }
    return base;
}

static void mcts_expand(
    MCTSNode& node, Position& pos, bool root,
    const std::vector<RootMove>& rootMoves, Thread& worker,
    int rootSide, i64 deadline = 0
) {
    node.expanded = true;
#ifdef USE_LEELA
    {
        std::vector<float> policy;
        float wdlValue = 0.0f;
        if (LeelaDNN::evaluate_position(pos, policy, wdlValue) && policy.size() == 1858) {
            node.evalValue = pos.side == rootSide ? wdlValue : -wdlValue;
            node.hasEval = true;
            std::vector<Move> legalMoves;
            if (root) {
                legalMoves.reserve(rootMoves.size());
                for (const RootMove& rm : rootMoves) legalMoves.push_back(rm.move);
            } else {
                Move ml[256];
                const int n = pos.gen(ml, GEN_ALL);
                legalMoves.reserve(n);
                for (int i = 0; i < n; ++i)
                    if (pos.legal(ml[i])) legalMoves.push_back(ml[i]);
            }

            std::vector<std::pair<Move, float>> moves;
            moves.reserve(legalMoves.size());
            float maxLogit = -1.0e30f;
            for (Move move : legalMoves) {
                const int pi = mcts_policy_index(move);
                if (pi < 0 || pi >= (int)policy.size()) continue;
                maxLogit = std::max(maxLogit, policy[pi]);
                moves.emplace_back(move, policy[pi]);
            }

            // Never silently discard a legal move if a policy index is invalid.
            if (!moves.empty() && moves.size() == legalMoves.size()) {
                // Convert Leela logits to probabilities before applying search hints.
                double total = 0.0;
                for (auto& entry : moves) {
                    entry.second = std::exp(std::clamp(entry.second - maxLogit, -40.0f, 0.0f));
                    total += entry.second;
                }
                if (total > 0.0)
                    for (auto& entry : moves) entry.second = (float)(entry.second / total);

                // One-way AB -> MCTS guidance: read the verified TT move, never write
                // MCTS values or moves into the shared alpha-beta table.
                TTData cached{};
                const bool ttHit = TT.probe(TT.at(pos.key()), pos.key(), 0, cached);
                if (ttHit && cached.move) {
                    for (auto& entry : moves) {
                        if (entry.first == cached.move && entry.second < 0.20f)
                            entry.second = 0.20f;
                    }
                }

                // Seed Leela's root policy with a tiny shallow PVS ranking.
                // The policy remains the base distribution; PVS only nudges the
                // best few candidates and is bounded by the MCTS startup deadline.
                if (root && moves.size() > 1) {
                    std::vector<size_t> order(moves.size());
                    std::iota(order.begin(), order.end(), 0);
                    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
                        return moves[a].second > moves[b].second;
                    });
                    const size_t count = std::min<size_t>(4, order.size());
                    std::vector<std::pair<size_t, float>> boosts;
                    for (size_t j = 0; j < count; ++j) {
                        if (Stop.load(std::memory_order_relaxed) ||
                            (deadline && now_ms() >= deadline)) break;
                        const size_t idx = order[j];
                        const float score = mcts_pvs_prior(worker, pos, moves[idx].first, 3);
                        boosts.emplace_back(idx, score);
                    }
                    if (!boosts.empty()) {
                        float best = -1.0e30f;
                        for (const auto& b : boosts) best = std::max(best, b.second);
                        for (const auto& b : boosts) {
                            const float factor = std::exp(std::clamp((b.second - best) / 500.0f, -1.0f, 0.0f));
                            moves[b.first].second *= 0.85f + 0.30f * factor;
                        }
                    }
                }
                total = 0.0;
                for (const auto& entry : moves) total += entry.second;
                if (total > 0.0)
                    for (auto& entry : moves) entry.second = (float)(entry.second / total);
                node.unexpanded = std::move(moves);
                if (!QuietSearchOutput)
                    printf("info string StockZero Leela: policy priors %zu legal moves, WDL value %.3f\n",
                        node.unexpanded.size(), node.evalValue);
                return;
            }
            node.hasEval = false;
        }
    }
#endif

    if (root) {
        std::vector<std::pair<Move, float>> moves;
        std::vector<double> scores(rootMoves.size(), 0.0);
        std::vector<size_t> candidateOrder(rootMoves.size());
        for (size_t i = 0; i < rootMoves.size(); ++i) {
            worker.pos.copy_from(pos);
            worker.pos.do_move(rootMoves[i].move);
            scores[i] = -(double)worker.pos.evaluate() * 100.0 / PAWN_CP;
            candidateOrder[i] = i;
        }
        std::stable_sort(candidateOrder.begin(), candidateOrder.end(),
            [&](size_t a, size_t b) { return scores[a] > scores[b]; });
        const size_t candidateCount = std::min<size_t>(rootMoves.size(), 4);
        size_t pvsScored = 0;
        for (size_t j = 0; j < candidateCount; ++j) {
            if (Stop.load(std::memory_order_relaxed) || (deadline && now_ms() >= deadline))
                break;
            const size_t index = candidateOrder[j];
            scores[index] = mcts_pvs_prior(worker, pos, rootMoves[index].move, 2);
            ++pvsScored;
        }
        const double maxScore = *std::max_element(scores.begin(), scores.end());
        double total = 0.0;
        for (size_t i = 0; i < rootMoves.size(); ++i) {
            const double exponent = std::clamp((scores[i] - maxScore) / 180.0, -10.0, 0.0);
            const float prior = (float)std::exp(exponent);
            moves.emplace_back(rootMoves[i].move, prior);
            total += prior;
        }
        if (total > 0.0)
            for (auto& entry : moves) entry.second = (float)(entry.second / total);
        if (!QuietSearchOutput)
            printf("info string StockZero MCTS fallback priors: NNUE %zu moves, PVS %zu/%zu candidates\n",
                rootMoves.size(), pvsScored, candidateCount);
        node.unexpanded = std::move(moves);
    } else {
        Move ml[256];
        const int n = pos.gen(ml, GEN_ALL);
        std::vector<std::pair<Move, float>> moves;
        moves.reserve(n);
        float total = 0.0f;
        for (int i = 0; i < n; ++i) {
            if (!pos.legal(ml[i])) continue;
            const float weight = std::exp(std::clamp(mcts_move_weight(pos, ml[i]), -2.0f, 3.0f));
            moves.emplace_back(ml[i], weight);
            total += weight;
        }
        if (total > 0.0f)
            for (auto& entry : moves) entry.second /= total;
        node.unexpanded = std::move(moves);
    }
}

static double mcts_leaf_value(
    Thread& worker,
    const Position& pos,
    int rootSide,
    int ply,
    int depth
) {
    // Leela remains the primary evaluator. NNUE quiescence verifies tactical
    // leaves and can correct a materially divergent network value.

    if (pos.is_draw(ply))
        return 0.0;

#ifdef USE_LEELA
    {
        std::vector<float> policy;
        float wdlValue = 0.0f;
        if (LeelaDNN::evaluate_position(pos, policy, wdlValue)) {
            const double leelaRoot = pos.side == rootSide ? wdlValue : -wdlValue;
            worker.pos.copy_from(pos);
            const Value tactical = worker.qsearch<true>(-INF, INF, ply, true);
            if (Stop.load(std::memory_order_relaxed)) return leelaRoot;
            const double nnueCp = (double)tactical * 100.0 / PAWN_CP *
                (pos.side == rootSide ? 1.0 : -1.0);
            const double leelaCp = std::atanh(std::clamp(leelaRoot, -0.98, 0.98)) * 650.0;
            if (std::abs(nnueCp - leelaCp) > 150.0) {
                // Use a bounded blend rather than allowing one noisy qsearch
                // result to completely erase Leela's positional evaluation.
                const double verified = std::tanh(nnueCp / 650.0);
                return 0.35 * leelaRoot + 0.65 * verified;
            }
            return leelaRoot;
        }
    }
#endif

    // QSearch detects checkmate and stalemate without a separate full move scan.
    worker.pos.copy_from(pos);
    TTData cached;
    const U64 key = pos.key();
    const bool hit = TT.probe(TT.at(key), key, ply, cached);
    Value qscore;
    if (hit && cached.score != NONE && cached.bound == B_EXACT) {
        qscore = cached.score;
    } else {
        qscore = worker.qsearch<true>(-INF, INF, ply, true);
        if (Stop.load(std::memory_order_relaxed)) return 0.0;
    }
    double cp = (double)qscore * 100.0 / PAWN_CP;
    if (pos.side != rootSide) cp = -cp;
    return std::tanh(cp / 650.0);
}

static void run_root_mcts(const Position& rootPos, std::vector<RootMove>& rootMoves,
    int simulations, bool timeLimited) {
    if (simulations <= 0 || rootMoves.size() < 2) return;
    const int rootSide = rootPos.side;
    MCTSNode root;
    root.side = rootSide;
    root.key = rootPos.key();
    Position sim = rootPos; // retain the full history for Leela's input planes
    std::deque<MCTSNode> nodeArena;
    static std::unique_ptr<Thread> leafWorker = std::make_unique<Thread>(1);

    const i64 began = now_ms();
    // Run MCTS alongside Alpha-Beta for a meaningful slice of the move budget.
    // Keep at most 20% of optimum time for the sidecar, capped at one second.
    const i64 budget = timeLimited
        ? std::max<i64>(10, std::min<i64>(1000, OptimumTime / 5))
        : 250;
    const i64 deadline = began + budget;
    mcts_expand(root, sim, true, rootMoves, *leafWorker, rootSide, deadline);
    int completed = 0;

    for (int it = 0; it < simulations; ++it) {
        if (Stop.load(std::memory_order_relaxed) || now_ms() >= deadline) break;
        MCTSNode* node = &root;
        int ply = 0;

        while (node->expanded && now_ms() < deadline) {
            const int wideningLimit = std::max(1, (int)(1.5 * std::sqrt((double)node->visits + 1.0)));
            const bool canExpand = !node->unexpanded.empty() &&
                (int)node->children.size() < wideningLimit;
            if (canExpand || node->children.empty()) break;

            const double sign = node->side == rootSide ? 1.0 : -1.0;
            const double parentMean = node->visits ? node->valueSum / node->visits : 0.0;
            const double cpuctBase = 1.35 + 0.55 * std::log1p((double)node->visits / 19652.0);
            const double rootN = std::sqrt((double)node->visits + 1.0);
            MCTSNode* best = nullptr;
            double bestScore = -1e100;
            for (MCTSNode* child : node->children) {
                const double meanRoot = child->visits
                    ? child->valueSum / child->visits
                    : parentMean - sign * 0.12;
                // Implicit-minimax backup: blend rollout mean with the child's
                // static/PVS estimate, while retaining empirical values as visits grow.
                const double implicitWeight = OptExperimentalThings && child->hasEval
                    ? 1.0 / (1.0 + 0.35 * child->visits) : 0.0;
                const double qRoot = meanRoot * (1.0 - implicitWeight)
                    + (double)child->evalValue * implicitWeight;
                const double variance = child->visits > 1
                    ? std::max(0.0, child->valueSqSum / child->visits - meanRoot * meanRoot)
                    : 0.25;
                const double varianceBonus = OptExperimentalThings && child->visits > 1
                    ? 0.18 * std::sqrt(variance * std::log((double)node->visits + 1.0)
                        / (double)child->visits) : 0.0;
                // Slightly temper exploration for quiet continuations; checks
                // and captures retain full PUCT exploration pressure.
                const bool forcing = sim.is_capture(child->move) || sim.gives_check(child->move);
                const double cpuct = forcing ? cpuctBase : cpuctBase * 0.96;
                const double tacticalBonus = forcing && child->visits == 0 ? 0.025 : 0.0;
                const double u = cpuct * child->prior * rootN / (1.0 + child->visits);
                const double score = sign * qRoot + u + varianceBonus + tacticalBonus;
                if (score > bestScore) { bestScore = score; best = child; }
            }
            if (!best) break;
            sim.do_move(best->move);
            node = best;
            ++ply;
            if (sim.is_draw(ply)) break;
        }

        // A timed search has no fixed MCTS ply ceiling. The clock is the
        // stopping condition; if the deadline expires while traversing, undo
        // the partial path and leave the remaining clock to Alpha-Beta.
        if (now_ms() >= deadline) {
            for (int undo = 0; undo < ply; ++undo) sim.undo_move();
            break;
        }

        double value = 0.0;
        if (sim.is_draw(ply)) {
            value = 0.0;
        } else {
            if (!node->expanded)
                mcts_expand(*node, sim, false, rootMoves, *leafWorker, rootSide);

            const int wideningLimit = std::max(1, (int)(1.5 * std::sqrt((double)node->visits + 1.0)));
            if (!node->unexpanded.empty() && (int)node->children.size() < wideningLimit) {
                auto chosen = std::max_element(node->unexpanded.begin(), node->unexpanded.end(),
                    [](const auto& a, const auto& b) { return a.second < b.second; });
                const Move move = chosen->first;
                const float prior = chosen->second;
                *chosen = node->unexpanded.back();
                node->unexpanded.pop_back();

                sim.do_move(move);
                ++ply;
                nodeArena.emplace_back();
                MCTSNode* child = &nodeArena.back();
                child->parent = node;
                child->move = move;
                child->side = sim.side;
                child->key = sim.key();
                child->prior = prior;
                node->children.emplace_back(child);
                node = child;

                if (!sim.is_draw(ply))
                    mcts_expand(*node, sim, false, rootMoves, *leafWorker, rootSide);
                value = node->hasEval ? node->evalValue :
                    mcts_leaf_value(*leafWorker, sim, rootSide, ply, 3);
            } else {
                value = node->hasEval ? node->evalValue :
                    mcts_leaf_value(*leafWorker, sim, rootSide, ply, 3);
            }
        }

        for (MCTSNode* cur = node; cur; cur = cur->parent) {
            ++cur->visits;
            cur->valueSum += value;
            cur->valueSqSum += value * value;
        }
        ++completed;
        // Publish the current root leader during search for live AB move ordering.
        if ((completed & 3) == 0 && !root.children.empty()) {
            const MCTSNode* leader = nullptr;
            for (const MCTSNode* child : root.children)
                if (!leader || child->visits > leader->visits) leader = child;
            if (leader) mcts_hint_store(root.key, leader->move);
        }
        for (int undo = 0; undo < ply; ++undo) sim.undo_move();
    }

    auto publish_hint = [](const MCTSNode& node) {
        const MCTSNode* best = nullptr;
        for (const MCTSNode* child : node.children)
            if (!best || child->visits > best->visits) best = child;
        if (best && node.key) mcts_hint_store(node.key, best->move);
    };
    publish_hint(root);
    for (const MCTSNode& node : nodeArena) publish_hint(node);
    if (root.children.empty()) return;

    for (RootMove& rm : rootMoves) {
        rm.mctsVisits = 0;
        for (const MCTSNode* child : root.children)
            if (child->move == rm.move) { rm.mctsVisits = child->visits; break; }
    }
    std::stable_sort(rootMoves.begin(), rootMoves.end(),
        [](const RootMove& a, const RootMove& b) { return a.mctsVisits > b.mctsVisits; });

    if (!QuietSearchOutput)
        printf("info string StockZero PUCT: %d/%d simulations, %s priors, progressive widening, FPU\n",
            completed, simulations,
#ifdef USE_LEELA
            root.hasEval ? "Leela policy/WDL" : "fallback"
#else
            "NNUE/PVS"
#endif
        );
}

// ----------------------------------------------------------------------------
//  Search driver / UCI
// ----------------------------------------------------------------------------
Position RootPos(8192);
std::thread SearchThread;

void setup_time(int us) {
    StartTime = now_ms();
    UseTime = false;
    if (LIM.infinite) return;
    if (LIM.movetime) { UseTime = true; OptimumTime = MaximumTime = std::max<i64>(1, LIM.movetime - OptOverhead); return; }
    if (LIM.timeGiven) {   // a clock was sent: even 0 or negative means 'move now', never 'think forever'
        UseTime = true;
        i64 mtg = LIM.movestogo ? std::min(LIM.movestogo, 50) : 40;
        i64 avail = std::max<i64>(1, LIM.time[us] - OptOverhead);
        OptimumTime = std::min<i64>(avail * 8 / 10, avail / mtg + LIM.inc[us] * 3 / 4);
        if (OptPonder) OptimumTime += OptimumTime / 4;
        MaximumTime = std::min<i64>(avail * 8 / 10, OptimumTime * 2);
        OptimumTime = std::max<i64>(1, std::min(OptimumTime, MaximumTime));
    }
}

void start_search() {
    Stop = false; TT.gen++; TBHits = 0;
    mcts_hint_clear();
    int us = RootPos.side;
    std::vector<RootMove> rms;
    {
        Move ml[256]; int n = RootPos.gen(ml, GEN_ALL);
        for (int i = 0; i < n; i++) {
            if (!RootPos.legal(ml[i])) continue;
            if (!LIM.searchmoves.empty() && std::find(LIM.searchmoves.begin(), LIM.searchmoves.end(), ml[i]) == LIM.searchmoves.end()) continue;
            RootMove rm; rm.move = ml[i]; rms.push_back(rm);
        }
    }
    if (rms.empty()) { puts("info depth 0 score mate 0"); puts("bestmove 0000"); fflush(stdout); return; }
#ifdef USE_FATHOM
    if (TBLargestPieces && popcount(RootPos.occ()) <= TBLargestPieces && !RootPos.castling()) {
        unsigned res[TB_MAX_MOVES];
        unsigned r = tb_probe_root(RootPos.byColor[0], RootPos.byColor[1], RootPos.byType[KING], RootPos.byType[QUEEN], RootPos.byType[ROOK], RootPos.byType[BISHOP],
            RootPos.byType[KNIGHT], RootPos.byType[PAWN], RootPos.rule50(), 0, RootPos.ep() < 0 ? 0 : RootPos.ep(), us == WHITE, res);
        if (r != TB_RESULT_FAILED) {
            unsigned wdl0 = TB_GET_WDL(res[0]), dtz0 = TB_GET_DTZ(res[0]);
            std::vector<RootMove> keep;
            for (int i = 0; i < TB_MAX_MOVES && res[i] != TB_RESULT_FAILED; i++) {
                if (TB_GET_WDL(res[i]) != wdl0 || (wdl0 == TB_WIN && TB_GET_DTZ(res[i]) != dtz0)) continue;
                unsigned pr = TB_GET_PROMOTES(res[i]);
                int pt = pr == TB_PROMOTES_QUEEN ? QUEEN : pr == TB_PROMOTES_ROOK ? ROOK : pr == TB_PROMOTES_BISHOP ? BISHOP : pr == TB_PROMOTES_KNIGHT ? KNIGHT : 0;
                for (auto& rm : rms) if (mfrom(rm.move) == (int)TB_GET_FROM(res[i]) && mto(rm.move) == (int)TB_GET_TO(res[i]) && (mtype(rm.move) == PROMO ? mpromo(rm.move) : 0) == pt) keep.push_back(rm);
            }
            if (!keep.empty()) { rms = keep; TBHits += rms.size(); }
        }
    }
#endif
    setup_time(us);

    const RootComplexityFeatures rootFeatures =
        measure_root_complexity(RootPos, rms);

    SearchComplexity = estimate_root_complexity(RootPos, rms);

    int mctsBudget = choose_mcts_budget(
        RootPos, rootFeatures, SearchComplexity, OptMCTSSimulations
    );
#ifdef USE_LEELA
    // A single CPU Leela inference is relatively expensive; avoid starting the
    // sidecar when the remaining move budget cannot cover useful tree work.
    if (LeelaDNN::enabled() && UseTime && OptimumTime < 320)
        mctsBudget = 0;
#endif

    // Clock-aware mode selection. Pure PVS/Alpha-Beta is the panic mode;
    // PUCT is only a small strategic sidecar when the clock can afford it.
    // When enabled, Leela policy/WDL supplies MCTS priors and leaf values.
    // A clock below 60 seconds is AB-only. At exactly 60 seconds, hybrid is allowed.
    const bool mctsClockEligible =
        (!LIM.timeGiven || LIM.time[us] >= 60000) &&
        (!LIM.movetime || LIM.movetime >= 60000);
    if (!mctsClockEligible) mctsBudget = 0;

    const char* adaptiveMode = "AB";
    if (OptUseMCTS && mctsBudget > 0) {
        if (UseTime && OptAdaptiveTime) {
            const bool clockPanic = LIM.timeGiven && LIM.time[us] <= 3000;
            const bool tooLittleMoveTime = OptimumTime < 80;
            if (clockPanic || tooLittleMoveTime) {
                mctsBudget = 0;
            } else {
                // Preserve most of the move for the main Alpha-Beta search.
                const double timeScale = std::clamp(
                    (double)(OptimumTime - 80) / 320.0, 0.0, 1.0
                );
                mctsBudget = (int)std::lround(mctsBudget * timeScale);
            }
        }
        if (mctsBudget > 0) adaptiveMode = "PUCT+AB";
    }

    if (OptDebug && UseTime) {
        printf("info string adaptive mode %s optimum_ms %lld max_ms %lld clock_ms %lld complexity %.3f\n",
            adaptiveMode, (long long)OptimumTime, (long long)MaximumTime,
            (long long)(LIM.timeGiven ? LIM.time[us] : 0), SearchComplexity);
    }
    while ((int)Threads.size() < OptThreads) Threads.emplace_back(new Thread((int)Threads.size()));
    while ((int)Threads.size() > OptThreads) Threads.pop_back();
    for (auto& t : Threads) { t->pos.copy_from(RootPos); t->rootMoves = rms; t->nodes = 0; t->localNodes = 0; t->completedDepth = 0; }
    std::thread mctsThread;
    if (OptUseMCTS && mctsBudget > 0) {
        if (!QuietSearchOutput)
            printf("info string StockZero parallel PUCT+AB: mode %s complexity %.2f, simulations %d/%d\n",
                adaptiveMode, SearchComplexity, mctsBudget, OptMCTSSimulations);
        Position mctsPosition = RootPos;
        std::vector<RootMove> mctsRootMoves = rms;
        const bool mctsTimeLimited = UseTime;
        mctsThread = std::thread([mctsPosition = std::move(mctsPosition),
            mctsRootMoves = std::move(mctsRootMoves), mctsBudget, mctsTimeLimited]() mutable {
            run_root_mcts(mctsPosition, mctsRootMoves, mctsBudget, mctsTimeLimited);
        });
    }
    std::vector<std::thread> helpers;
    for (size_t i = 1; i < Threads.size(); i++) helpers.emplace_back([i] { Threads[i]->iterate(); });
    Threads[0]->iterate();
    if (mctsThread.joinable()) mctsThread.join();
    while (!Stop && (Pondering || LIM.infinite)) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    Stop = true;
    for (auto& h : helpers) h.join();
    Thread* best = Threads[0].get();
    for (auto& t : Threads) if (t->completedDepth > best->completedDepth && t->rootMoves[0].score >= best->rootMoves[0].score - 20 && t->rootMoves[0].score != -INF) best = t.get();
    if (best != Threads[0].get()) best->print_info(best->completedDepth);
    const RootMove& rm = best->rootMoves[0];
    std::string out = "bestmove " + move_str(rm.move);
    if (rm.pv.size() > 1) out += " ponder " + move_str(rm.pv[1]);
    if (!QuietSearchOutput) { puts(out.c_str()); fflush(stdout); }
}


// ----------------------------------------------------------------------------
// Native SPSA tuner. It pits two perturbed parameter sets against each other
// in paired self-play games (each set gets White once), then updates all
// parameters simultaneously. This is a compact local tuner, not a replacement
// for large distributed Fishtest runs.
// ----------------------------------------------------------------------------
