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
    const std::vector<RootMove>& rootMoves,
    int rootSide, i64 deadline = 0
) {
    (void)rootSide;
    node.expanded = true;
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

    // Zero's initial policy is a deterministic legal-move prior. It uses
    // chess features only; it never invokes Stock's PVS, NNUE, or TT.
    std::vector<std::pair<Move, float>> moves;
    moves.reserve(legalMoves.size());
    float total = 0.0f;
    for (Move move : legalMoves) {
        if (Stop.load(std::memory_order_relaxed) ||
            (deadline && now_ms() >= deadline)) break;
        const float weight = std::exp(std::clamp(mcts_move_weight(pos, move), -2.0f, 3.0f));
        moves.emplace_back(move, weight);
        total += weight;
    }
    if (total > 0.0f)
        for (auto& entry : moves) entry.second /= total;
    node.unexpanded = std::move(moves);
}

static double mcts_leaf_value(
    const Position& pos,
    int rootSide,
    int ply
) {
    if (pos.is_draw(ply)) return 0.0;

    // Resolve terminal positions from the chess rules, not from another
    // searcher. This also prevents a mate/stalemate from being treated as eval.
    Move legal[256];
    const int n = pos.gen(legal, GEN_ALL);
    bool hasLegalMove = false;
    for (int i = 0; i < n; ++i) {
        if (pos.legal(legal[i])) { hasLegalMove = true; break; }
    }
    if (!hasLegalMove) {
        if (!pos.in_check()) return 0.0;
        return pos.side == rootSide ? -1.0 : 1.0;
    }

    // Bootstrap evaluator for Zero while its own trainable policy/value
    // network is being implemented. This is handcrafted chess evaluation,
    // not Stock NNUE and not Alpha-Beta/qsearch.
    double cp = (double)pos.evaluate_handcrafted() * 100.0 / PAWN_CP;
    if (pos.side == BLACK) cp = -cp;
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
    Position sim = rootPos;
    std::deque<MCTSNode> nodeArena;

    const i64 began = now_ms();
    // Root-bandit only: no recursive MCTS tree and no deep PVS leaf searches.
    // Spend at most 2% of optimum time, capped at 100 ms.
    const i64 budget = timeLimited
        ? std::max<i64>(5, std::min<i64>(100, OptimumTime / 50))
        : 40;
    const i64 deadline = began + budget;
    mcts_expand(root, sim, true, rootMoves, rootSide, deadline);

    int completed = 0;
    for (int it = 0; it < simulations; ++it) {
        if (Stop.load(std::memory_order_relaxed) || now_ms() >= deadline) break;

        const int wideningLimit = std::max(1,
            (int)(1.5 * std::sqrt((double)root.visits + 1.0)));
        MCTSNode* selected = nullptr;

        // Progressive widening applies only at the root. Every legal move stays
        // in the unexpanded pool and can become an AB candidate later.
        if (!root.unexpanded.empty() &&
            (int)root.children.size() < wideningLimit) {
            auto chosen = std::max_element(root.unexpanded.begin(), root.unexpanded.end(),
                [](const auto& a, const auto& b) { return a.second < b.second; });
            const Move move = chosen->first;
            const float prior = chosen->second;
            *chosen = root.unexpanded.back();
            root.unexpanded.pop_back();

            nodeArena.emplace_back();
            selected = &nodeArena.back();
            selected->parent = &root;
            selected->move = move;
            selected->side = rootSide ^ 1;
            selected->prior = prior;
            root.children.push_back(selected);
        } else {
            const double rootN = std::sqrt((double)root.visits + 1.0);
            double bestScore = -1.0e100;
            for (MCTSNode* child : root.children) {
                const double q = child->visits
                    ? child->valueSum / child->visits : 0.0;
                const double u = 1.25 * child->prior * rootN /
                    (1.0 + child->visits);
                const double score = q + u;
                if (score > bestScore) {
                    bestScore = score;
                    selected = child;
                }
            }
        }

        if (!selected) break;
        Position leaf = rootPos;
        leaf.do_move(selected->move);
        const double value = mcts_leaf_value(leaf, rootSide, 1);
        if (Stop.load(std::memory_order_relaxed)) break;

        ++selected->visits;
        selected->valueSum += value;
        selected->valueSqSum += value * value;
        ++root.visits;
        root.valueSum += value;
        root.valueSqSum += value * value;
        ++completed;

        if ((completed & 3) == 0) {
            const MCTSNode* leader = nullptr;
            for (const MCTSNode* child : root.children)
                if (!leader || child->visits > leader->visits)
                    leader = child;
            if (leader) mcts_hint_store(root.key, leader->move);
        }
    }

    const MCTSNode* leader = nullptr;
    for (RootMove& rm : rootMoves) {
        rm.mctsVisits = 0;
        for (const MCTSNode* child : root.children) {
            if (child->move == rm.move) {
                rm.mctsVisits = child->visits;
                break;
            }
        }
    }
    for (const MCTSNode* child : root.children)
        if (!leader || child->visits > leader->visits) leader = child;
    if (leader) mcts_hint_store(root.key, leader->move);

    if (!QuietSearchOutput)
        printf("info string StockZero root bandit: %d/%d simulations, %zu root candidates\n",
            completed, simulations, root.children.size());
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
    if (rms.empty()) {
        // searchmoves may intentionally filter every legal move; that is not mate.
        if (LIM.searchmoves.empty()) {
            if (RootPos.in_check()) puts("info depth 0 score mate 0");
            else puts("info depth 0 score cp 0");
        }
        puts("bestmove 0000"); fflush(stdout); return;
    }
    // Insufficient material is an automatic draw even at the root.
    if (RootPos.insufficient_material()) {
        puts("info depth 0 score cp 0");
        printf("bestmove %s\n", move_str(rms.front().move).c_str());
        fflush(stdout);
        return;
    }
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
