// PVS/alpha-beta search, move ordering, histories, threads, and root search.
// Compiled into the single engine translation unit by ../amalgamate.py.
// ----------------------------------------------------------------------------
struct RootMove { Move move; Value score = -INF, prev = -INF; int selDepth = 0; std::vector<Move> pv; };

// Update eval instability.
static double update_eval_instability(Value currentEval) {
    if (!HasPreviousRootEval) {
        PreviousRootEval = currentEval;
        HasPreviousRootEval = true;
        return EvalInstability = 0.0;
    }

    const double delta =
        std::abs((double)currentEval - PreviousRootEval) / 100.0;

    EvalInstability =
        std::clamp(0.65 * EvalInstability + 0.35 * delta, 0.0, 1.0);

    PreviousRootEval = currentEval;

    return EvalInstability;
}

struct Stack { Move cur = 0, excluded = 0, killers[2] = { 0, 0 }; Value eval = NONE; int16_t(*cont)[64] = nullptr; };

struct Thread {
    int id;
    Position pos;
    std::atomic<U64> nodes{ 0 };
    // Keep the recursive hot path thread-local; publish in 1024-node batches.
    U64 localNodes = 0;
    // Per-iteration search-order diagnostics; thread-local to avoid hot-loop atomics.
    U64 diagSearchNodes = 0, diagMovesSearched = 0;
    U64 diagBetaCutoffs = 0, diagFirstMoveCutoffs = 0, diagTTMoveCutoffs = 0;
    U64 diagLmpPrunes = 0, diagHistoryPrunes = 0, diagFutilityPrunes = 0;
    U64 diagSeePrunes = 0, diagHistoryProtected = 0;
    // Thread-local qsearch counters: no atomics in the recursive hot path.
    U64 qsNodes = 0, qsEvals = 0, qsTTHits = 0, qsTTCutoffs = 0;
    U64 qsDeltaPrunes = 0, qsSEEPrunes = 0, qsIllegalMoves = 0;
    U64 qsMovesSearched = 0, qsCheckEvasions = 0;
    int rootDepth = 0, selDepth = 0, pvIdx = 0;
    std::atomic<int> completedDepth{ 0 };
    std::vector<RootMove> rootMoves;
    int16_t hist[2][64][64];
    int16_t capHist[16][64][7];
    // Short-horizon history helps distinguish quiet moves at shallow plies.
    int16_t lowPlyHist[4][2][64][64];
    // Continuation history is indexed by the previous move's piece/destination.
    int16_t cont[16][64][16][64];
    Move counter[16][64];
    Stack stackArr[MAX_PLY + 8];
    Stack* ss = stackArr + 4;
    Move pvt[MAX_PLY + 2][MAX_PLY + 2];
    int pvl[MAX_PLY + 2];
    int nmpMinPly = 0;

    Thread(int i) : id(i), pos(1024) { clear_history(); }
    void clear_history() {
        memset(hist, 0, sizeof hist);
        memset(capHist, 0, sizeof capHist);
        memset(lowPlyHist, 0, sizeof lowPlyHist);
        memset(cont, 0, sizeof cont);
        memset(counter, 0, sizeof counter);
    }


    int captureHistory[2][6][64][6] = {};
    static void upd(int16_t& h, int bonus) { int v = h; v += bonus - v * std::abs(bonus) / 16384; h = (int16_t)v; }

    void check_limits();
    void count_node() {
        if ((++localNodes & 1023) == 0) {
            nodes.fetch_add(1024, std::memory_order_relaxed);
            check_limits();
        }
    }
    void flush_nodes() {
        const U64 remainder = localNodes & 1023;
        if (remainder) {
            nodes.fetch_add(remainder, std::memory_order_relaxed);
            localNodes -= remainder;
        }
    }
    template <bool PV> Value search(Value alpha, Value beta, int depth, int ply, bool cutNode);
    template <bool PV> Value qsearch(Value alpha, Value beta, int ply);
    void iterate();
    void print_info(int depth);
    void update_stats(Move best, int depth, int ply, Move* quiets, int nq, Move* caps, int nc);
};

std::vector<std::unique_ptr<Thread>> Threads;
U64 total_nodes() { U64 n = 0; for (auto& t : Threads) n += t->nodes.load(std::memory_order_relaxed); return n; }

std::string score_str(Value v) {
    if (std::abs(v) >= MATE_IN_MAX) return "mate " + std::to_string(v > 0 ? (MATE - v + 1) / 2 : -(MATE + v) / 2);
    if (std::abs(v) >= TBWIN_IN_MAX) return "cp " + std::to_string(v > 0 ? 20000 - (TBWIN - v) : -20000 + (TBWIN + v));
    return "cp " + std::to_string(v * 100 / PAWN_CP);
}

// Staged move picker: TT move -> good captures -> killers -> counter -> quiets -> bad captures.
// Moves are generated lazily, so a cutoff on the first move never pays for generating the rest.
struct MovePicker {
    enum { TT, CAP_INIT, GOOD_CAP, K1, K2, CM, Q_INIT, QUIET, BAD_CAP, EV_INIT, EVASION, QC_INIT, QCAP, DONE };
    Thread& th; Position& pos; int ply, stage, cur = 0, end = 0, nbad = 0, curBad = 0;
    bool qs, inCheck;
    Move tt = 0, cm = 0, ml[256], bad[256], given[4] = { 0, 0, 0, 0 };   // killer1, killer2, counter actually returned
    int sc[256];
    bool useCont1 = false;
    bool useCont2 = false;
    bool useCont3 = false;
    bool useCont4 = false;
    bool useCont6 = false;

    MovePicker(Thread& t, int p, Move ttMove, bool qsearch);
    int quiet_score(Move m) const;
    int capture_score(Move m) const;
    Move pick() {
        int bi = cur;
        int best = sc[cur];

        for (int j = cur + 1; j < end; ++j) {
            if (sc[j] > best) {
                best = sc[j];
                bi = j;
            }
        }

        if (bi != cur) {
            std::swap(ml[cur], ml[bi]);
            std::swap(sc[cur], sc[bi]);
        }

        return ml[cur++];
    }
    Move next(bool skipQuiets = false);
};

MovePicker::MovePicker(Thread& t, int p, Move ttMove, bool qsearch) : th(t), pos(t.pos), ply(p), qs(qsearch) {
    inCheck = pos.in_check();
    if (ttMove && pos.pseudo_legal(ttMove) && (!qs || inCheck || (mtype(ttMove) == PROMO ? mpromo(ttMove) == QUEEN : pos.is_capture(ttMove)))) tt = ttMove;
    stage = TT;
    if (!qs && ply >= 1 && th.ss[ply - 1].cur && th.ss[ply - 1].cur != NULLMV) {
        Move pm = th.ss[ply - 1].cur; cm = th.counter[pos.board[mto(pm)]][mto(pm)];

    }
    useCont1 = ply >= 1 &&
        th.ss[ply - 1].cur &&
        th.ss[ply - 1].cur != NULLMV;

    useCont2 = ply >= 2 &&
        th.ss[ply - 2].cur &&
        th.ss[ply - 2].cur != NULLMV;
    useCont3 = ply >= 3 &&
        th.ss[ply - 3].cur &&
        th.ss[ply - 3].cur != NULLMV;
    useCont4 = ply >= 4 &&
        th.ss[ply - 4].cur &&
        th.ss[ply - 4].cur != NULLMV;
    useCont6 = ply >= 6 &&
        th.ss[ply - 6].cur &&
        th.ss[ply - 6].cur != NULLMV;
}
int MovePicker::capture_score(Move m) const {
    int from = mfrom(m);
    int to = mto(m);

    int attacker = pos.board[from];
    int victim = mtype(m) == EP ? PAWN : ptype(pos.board[to]);

    // MVV-LVA gives valuable victims and cheap attackers priority;
    // capture history breaks ties using what has worked in this position.
    int score = PieceValue[victim] * 16
        - PieceValue[ptype(attacker)] * 2;

    if (victim)
        score += th.capHist[attacker][to][victim] / 8;

    if (mtype(m) == PROMO)
        score += PieceValue[mpromo(m)];

    return score;
}
int capture_history_score(
    const Position& pos,
    const Thread& th,
    Move m,
    int side,
    int capturedPiece
) {
    int from = mfrom(m);
    int to = mto(m);
    int piece = pos.board[from];

    (void)side; // capHist is not indexed by side.

    return th.capHist[piece][to][capturedPiece];
}
void update_correction_history(int side, U64 key, int bonus) {
    std::atomic<int>& h = correctionHistory[side][key & 16383];
    int old = h.load(std::memory_order_relaxed);
    for (;;) {
        const int next = std::clamp(
            old + bonus - old * std::abs(bonus) / 1024,
            -1024, 1024
        );
        if (h.compare_exchange_weak(
                old, next,
                std::memory_order_relaxed,
                std::memory_order_relaxed))
            break;
    }
}
int MovePicker::quiet_score(Move m) const {
    int f = mfrom(m);
    int t = mto(m);
    int pc = pos.board[f];

    int s = th.hist[pos.side][f][t];

    if (useCont1)
        s += 2 * th.ss[ply - 1].cont[pc][t];

    if (useCont2)
        s += th.ss[ply - 2].cont[pc][t];

    if (useCont3)
        s += th.ss[ply - 3].cont[pc][t] / 2;

    if (useCont4)
        s += th.ss[ply - 4].cont[pc][t] / 2;

    if (useCont6)
        s += th.ss[ply - 6].cont[pc][t] / 2;

    if (ply < 4)
        s += th.lowPlyHist[ply][pos.side][f][t];

    if (mtype(m) == PROMO)
        s -= 20000;

    return s;
}
static bool has_legal_move(const Position& pos) {
    Move moves[256];
    const int n = pos.gen(moves, GEN_ALL);
    for (int i = 0; i < n; ++i)
        if (pos.legal(moves[i]))
            return true;
    return false;
}

Move MovePicker::next(bool skipQuiets) {
    for (;;) switch (stage) {
    case TT:
        stage = inCheck ? EV_INIT : qs ? QC_INIT : CAP_INIT;
        if (tt) return tt;
        break;
    case CAP_INIT:
        end = pos.gen(ml, GEN_CAPS); cur = 0;
        for (int i = 0; i < end; i++) sc[i] = capture_score(ml[i]);
        stage = GOOD_CAP; break;
    case GOOD_CAP:
        while (cur < end) {
            Move m = pick();
            if (m == tt) continue;
            if (!pos.see_ge(m, 0)) { bad[nbad++] = m; continue; }
            return m;
        }
        stage = K1; break;
    case K1: case K2: {
        int idx = stage == K1 ? 0 : 1;
        Move k = th.ss[ply].killers[idx];
        stage++;
        if (skipQuiets) break;
        if (k && k != tt && (idx == 0 || k != th.ss[ply].killers[0]) && !pos.is_capture(k) && mtype(k) != PROMO && pos.pseudo_legal(k)) { given[idx] = k; return k; }
        break;
    }
    case CM:
        stage = Q_INIT;
        if (!skipQuiets && cm && cm != tt && cm != th.ss[ply].killers[0] && cm != th.ss[ply].killers[1] && !pos.is_capture(cm) && mtype(cm) != PROMO && pos.pseudo_legal(cm)) { given[2] = cm; return cm; }
        break;
    case Q_INIT: {
        if (skipQuiets) { stage = BAD_CAP; break; }
        end = pos.gen(ml, GEN_QUIETS);
        cur = 0;

        int out = 0;
        for (int i = 0; i < end; i++) {
            Move m = ml[i];

            if (m == tt || m == given[0] ||
                m == given[1] || m == given[2] || m == given[3])
                continue;

            ml[out] = m;
            sc[out] = quiet_score(m);
            out++;
        }
        end = out;
        stage = QUIET; break;
    }
    case QUIET:
        if (!skipQuiets && cur < end) return pick();
        stage = BAD_CAP; break;
    case BAD_CAP:
        if (curBad < nbad) return bad[curBad++];
        stage = DONE; break;
    case EV_INIT:
        end = pos.gen(ml, GEN_ALL); cur = 0;
        for (int i = 0; i < end; i++) {
            Move m = ml[i];

            if (pos.is_capture(m)) {
                // In check, don't blindly put every capture ahead of every
                // blocking/quiet evasion. SEE separates sound captures from
                // losing ones, just as in the normal staged picker.
                const int cs = capture_score(m);
                sc[i] = (pos.see_ge(m, 0) ? 1000000 : -1000000) + cs;
            }
            else if (mtype(m) == PROMO) {
                // Promotions are forcing evasions and should not be buried
                // beneath ordinary quiet moves by the history penalty.
                sc[i] = 500000 + PieceValue[mpromo(m)] * 16;
            }
            else
                sc[i] = quiet_score(m);
        }
        stage = EVASION; break;
    case EVASION:
        // Ordering: TT -> SEE-safe captures -> promotions -> quiet evasions
        // -> SEE-losing captures. Keep every legal evasion available.
        while (cur < end) { Move m = pick(); if (m != tt) return m; }
        stage = DONE; break;
    case QC_INIT:
        end = pos.gen(ml, GEN_CAPS); cur = 0;
        for (int i = 0; i < end; i++) sc[i] = capture_score(ml[i]);
        stage = QCAP; break;
    case QCAP:
        while (cur < end) { Move m = pick(); if (m != tt) return m; }
        stage = DONE; break;
    default: return 0;
    }
}

void Thread::check_limits() {
    if (id != 0) return;
    if (completedDepth == 0) return;   // always finish depth 1 so a real move exists
    if (LIM.nodes && total_nodes() >= LIM.nodes) Stop = true;
    if (UseTime && !Pondering && now_ms() - StartTime >= MaximumTime) Stop = true;
}

void Thread::print_info(int depth) {
    if (QuietSearchOutput) return;
    // Publish this thread's sub-1024 node remainder before reporting UCI totals.
    flush_nodes();
    U64 searchNodes = 0, movesSearched = 0, betaCutoffs = 0;
    U64 firstMoveCutoffs = 0, ttMoveCutoffs = 0;
    U64 lmpPrunes = 0, historyPrunes = 0, futilityPrunes = 0;
    U64 seePrunes = 0, historyProtected = 0;
    U64 qNodes = 0, qEvals = 0, qTTHits = 0, qTTCutoffs = 0;
    U64 qDelta = 0, qSEE = 0, qIllegal = 0, qMoves = 0, qEvasions = 0;
    for (const auto& t : Threads) {
        qNodes += t->qsNodes;
        qEvals += t->qsEvals;
        qTTHits += t->qsTTHits;
        qTTCutoffs += t->qsTTCutoffs;
        qDelta += t->qsDeltaPrunes;
        qSEE += t->qsSEEPrunes;
        qIllegal += t->qsIllegalMoves;
        qMoves += t->qsMovesSearched;
        qEvasions += t->qsCheckEvasions;
        searchNodes += t->diagSearchNodes;
        movesSearched += t->diagMovesSearched;
        betaCutoffs += t->diagBetaCutoffs;
        firstMoveCutoffs += t->diagFirstMoveCutoffs;
        ttMoveCutoffs += t->diagTTMoveCutoffs;
        lmpPrunes += t->diagLmpPrunes;
        historyPrunes += t->diagHistoryPrunes;
        futilityPrunes += t->diagFutilityPrunes;
        seePrunes += t->diagSeePrunes;
        historyProtected += t->diagHistoryProtected;
    }
    i64 el = std::max<i64>(1, now_ms() - StartTime);
    U64 n = total_nodes();
    size_t cnt = std::min<size_t>(OptMultiPV, rootMoves.size());
    for (size_t i = 0; i < cnt; i++) {
        const RootMove& rm = rootMoves[i];
        Value v = rm.score != -INF ? rm.score : rm.prev;
        if (v == -INF) continue;
        std::string s = "info depth " + std::to_string(depth) + " seldepth " + std::to_string(std::max(rm.selDepth, 1)) + " multipv " + std::to_string(i + 1) +
            " score " + score_str(v) + " nodes " + std::to_string(n) + " nps " + std::to_string(n * 1000 / el) + " hashfull " + std::to_string(TT.hashfull()) +
            " tbhits " + std::to_string(TBHits.load()) + " time " + std::to_string(el) + " pv";
        for (Move m : rm.pv) s += " " + move_str(m);
        puts(s.c_str());
    }
    if (OptDebug) {
    printf("info string searchstats depth %d nodes %llu moves %llu avg_moves_per_node %.3f beta_cutoffs %llu first_move_cutoffs %llu first_move_rate %.2f%% tt_move_cutoffs %llu\n",
        depth,
        (unsigned long long)searchNodes,
        (unsigned long long)movesSearched,
        searchNodes ? (double)movesSearched / (double)searchNodes : 0.0,
        (unsigned long long)betaCutoffs,
        (unsigned long long)firstMoveCutoffs,
        betaCutoffs ? 100.0 * (double)firstMoveCutoffs / (double)betaCutoffs : 0.0,
        (unsigned long long)ttMoveCutoffs);
    printf("info string pruning depth %d lmp %llu history %llu futility %llu see %llu history_protected %llu\n",
        depth, (unsigned long long)lmpPrunes, (unsigned long long)historyPrunes,
        (unsigned long long)futilityPrunes, (unsigned long long)seePrunes,
        (unsigned long long)historyProtected);
    printf("info string qsearchstats depth %d nodes %llu evals %llu tt_hits %llu tt_cutoffs %llu delta_prunes %llu see_prunes %llu illegal %llu searched %llu check_evasions %llu\n",
        depth, (unsigned long long)qNodes, (unsigned long long)qEvals,
        (unsigned long long)qTTHits, (unsigned long long)qTTCutoffs,
        (unsigned long long)qDelta, (unsigned long long)qSEE,
        (unsigned long long)qIllegal, (unsigned long long)qMoves,
        (unsigned long long)qEvasions);
    }
    fflush(stdout);
}
void update_capture_history(
    Thread& th,
    int piece,
    int to,
    int captured,
    int bonus
) {
    int16_t& h = th.capHist[piece][to][captured];

    h += bonus - h * std::abs(bonus) / 1024;
    h = static_cast<int16_t>(std::clamp<int>(
        static_cast<int>(h), -16384, 16384
    ));
}
void Thread::update_stats(Move best, int depth, int ply, Move* quiets, int nq, Move* caps, int nc) {
    int us = pos.side, bonus = std::min(180 * depth - 100, 1600);
    auto updCont = [&](int pc, int to, int b) {
        for (int k : {1, 2, 3, 4, 6})
            if (ply >= k && ss[ply - k].cur && ss[ply - k].cur != NULLMV)
                upd(ss[ply - k].cont[pc][to], k <= 2 ? b : b / 2);
    };
    bool isCapture = pos.is_capture(best);

    if (!isCapture && mtype(best) != PROMO) {
        if (ss[ply].killers[0] != best) {
            ss[ply].killers[1] = ss[ply].killers[0];
            ss[ply].killers[0] = best;
        }

        if (ply >= 1 && ss[ply - 1].cur &&
            ss[ply - 1].cur != NULLMV) {
            int pc = pos.board[mto(ss[ply - 1].cur)];
            counter[pc][mto(ss[ply - 1].cur)] = best;
        }

        upd(hist[us][mfrom(best)][mto(best)], bonus);
        updCont(pos.board[mfrom(best)], mto(best), bonus);
        if (ply < 4)
            upd(lowPlyHist[ply][us][mfrom(best)][mto(best)], bonus);

        for (int i = 0; i < nq; i++) {
            Move q = quiets[i];
            upd(hist[us][mfrom(q)][mto(q)], -bonus);
            updCont(pos.board[mfrom(q)], mto(q), -bonus);
            if (ply < 4)
                upd(lowPlyHist[ply][us][mfrom(q)][mto(q)], -bonus);
        }
    }
    else if (isCapture) {
        int vic = mtype(best) == EP
            ? PAWN
            : ptype(pos.board[mto(best)]);

        upd(capHist[pos.board[mfrom(best)]][mto(best)][vic], bonus);
    }
    for (int i = 0; i < nc; i++) { Move c = caps[i]; int vic = mtype(c) == EP ? PAWN : ptype(pos.board[mto(c)]); upd(capHist[pos.board[mfrom(c)]][mto(c)][vic], -bonus); }
}

template <bool PV> Value Thread::qsearch(Value alpha, Value beta, int ply) {
    const Value alphaOriginal = alpha;
    if (OptDebug) ++qsNodes;
    pvl[ply] = ply;
    count_node();
    if (Stop.load(std::memory_order_relaxed)) return 0;
    if (PV) selDepth = std::max(selDepth, ply + 1);
    if (pos.is_draw(ply)) return 0;
    bool inCheck = pos.in_check();
    if (ply >= MAX_PLY) {
        if (!has_legal_move(pos))
            return inCheck ? -MATE + ply : 0;
        if (inCheck) return 0;
        if (OptDebug) ++qsEvals;
        return pos.evaluate();
    }

    TTData tt; U64 key = pos.key();
    TTable::Cl& tte = TT.at(key);   // computed once; reused by every probe/store below on this same key
    bool hit = TT.probe(tte, key, ply, tt);
    if (hit) if (OptDebug) ++qsTTHits;
    if (!PV && hit && tt.score != NONE && ((tt.bound & B_LOWER && tt.score >= beta) || (tt.bound & B_UPPER && tt.score <= alpha))) {
        if (OptDebug) ++qsTTCutoffs;
        return tt.score;
    }

    Value best, futBase = -INF;
    if (inCheck) best = -MATE + ply;
    else {
        Value ev;
        if (hit && tt.eval != NONE) ev = tt.eval;
        else { if (OptDebug) ++qsEvals; ev = pos.evaluate(); }
        best = ev;
        if (hit && tt.score != NONE && !(tt.bound == B_NONE) && ((tt.score > ev && (tt.bound & B_LOWER)) || (tt.score < ev && (tt.bound & B_UPPER)))) best = tt.score;
        if (best >= beta) {
            if (!has_legal_move(pos)) return 0;
            if (!hit) TT.store(tte, key, best, ev, 0, B_LOWER, false, 0, ply);
            return best;
        }
        if (best > alpha) alpha = best;
        futBase = ev + 200;
    }
    MovePicker mp(*this, ply, hit ? tt.move : 0, true);
    Move bestMove = 0, m; int moves = 0;
    while ((m = mp.next()) != 0) {
        if (!pos.legal(m)) { if (OptDebug) ++qsIllegalMoves; continue; }
        moves++;
        if (inCheck) if (OptDebug) ++qsCheckEvasions;
        if (!inCheck && best > -TBWIN_IN_MAX) {
            if (mtype(m) != PROMO && futBase + PieceValue[mtype(m) == EP ? PAWN : ptype(pos.board[mto(m)])] <= alpha && !pos.gives_check(m)) {
                if (OptDebug) ++qsDeltaPrunes;
                best = std::max(best, std::min(futBase, alpha));
                continue;
            }
            if (!pos.see_ge(m, 0)) { if (OptDebug) ++qsSEEPrunes; continue; }
        }
        if (OptDebug) ++qsMovesSearched;
        PREFETCH(&TT.at(pos.key_after(m)));
        pos.do_move(m);
        Value v = -qsearch<PV>(-beta, -alpha, ply + 1);
        pos.undo_move();
        if (Stop.load(std::memory_order_relaxed)) return 0;
        if (v > best) {
            best = v;
            if (v > alpha) {
                bestMove = m;
                if (PV) { pvt[ply][ply] = m; for (int k = ply + 1; k < pvl[ply + 1]; k++) pvt[ply][k] = pvt[ply + 1][k]; pvl[ply] = std::max(pvl[ply + 1], ply + 1); }
                if (v >= beta) break;
                alpha = v;
            }
        }
    }
    if (inCheck && !moves) return -MATE + ply;
    // Qsearch only generates captures outside check. If none are legal, test
    // quiet moves before accepting stand-pat: a stalemate is a draw, not an
    // ordinary static evaluation.
    if (!inCheck && !moves && !has_legal_move(pos))
        return 0;
    TT.store(tte, key, best, NONE, 0, best >= beta ? B_LOWER : best <= alphaOriginal ? B_UPPER : B_EXACT, false, bestMove, ply);
    return best;
}

template <bool PV> Value Thread::search(Value alpha, Value beta, int depth, int ply, bool cutNode) {
    const bool root = ply == 0;
    if (depth <= 0) return qsearch<PV>(alpha, beta, ply);
    if (OptDebug) ++diagSearchNodes;
    pvl[ply] = ply;
    count_node();
    if (Stop.load(std::memory_order_relaxed)) return 0;
    if (PV) selDepth = std::max(selDepth, ply + 1);
    const int us = pos.side;
    bool inCheck = pos.in_check();
    if (!root) {
        if (pos.is_draw(ply)) return 0;
        if (ply >= MAX_PLY) {
            if (!has_legal_move(pos))
                return inCheck ? -MATE + ply : 0;
            return inCheck ? 0 : pos.evaluate();
        }
        alpha = std::max(alpha, -MATE + ply); beta = std::min(beta, MATE - ply - 1);
        if (alpha >= beta) return alpha;
    }
    /* ss[ply + 1].killers[0] = ss[ply + 1].killers[1] = 0;*/
    ss[ply].cur = 0;
    Move excluded = ss[ply].excluded;
    U64 key = pos.key() ^ (excluded ? (U64)excluded * 0x9E3779B97F4A7C15ULL : 0);
    TTable::Cl& tte = TT.at(key);   // computed once; reused by every probe/store below on this same key
    TTData tt; bool hit = TT.probe(tte, key, ply, tt);
    Move ttMove = root ? rootMoves[pvIdx].pv.empty() ? 0 : rootMoves[pvIdx].pv[0] : (hit ? tt.move : 0);
    Value ttValue = hit ? tt.score : NONE;
    bool ttPv = PV || (hit && tt.pv);
    if (!PV && !excluded && hit && tt.depth >= depth && ttValue != NONE && pos.rule50() < 90 &&
        (tt.bound == B_EXACT || (tt.bound & B_LOWER ? ttValue >= beta : ttValue <= alpha))) return ttValue;

#ifdef USE_FATHOM
    if (!root && !excluded && TBLargestPieces && pos.rule50() == 0 && !pos.castling() && popcount(pos.occ()) <= TBLargestPieces &&
        (popcount(pos.occ()) < TBLargestPieces || depth >= OptSyzProbeDepth)) {
        unsigned w = tb_probe_wdl(pos.byColor[0], pos.byColor[1], pos.byType[KING], pos.byType[QUEEN], pos.byType[ROOK], pos.byType[BISHOP],
            pos.byType[KNIGHT], pos.byType[PAWN], 0, 0, pos.ep() < 0 ? 0 : pos.ep(), us == WHITE);
        if (w != TB_RESULT_FAILED) {
            TBHits++;
            int wdl = (int)w - 2;
            Value v = wdl <= -2 ? -TBWIN + ply : wdl >= 2 ? TBWIN - ply : wdl;
            int b = wdl <= -2 ? B_UPPER : wdl >= 2 ? B_LOWER : B_EXACT;
            if (b == B_EXACT || (b == B_LOWER ? v >= beta : v <= alpha)) { TT.store(tte, key, v, NONE, std::min(depth + 6, MAX_PLY), b, ttPv, 0, ply); return v; }
        }
    }
#endif

    Value eval;
    if (inCheck) { eval = ss[ply].eval = NONE; }
    else {
        eval = hit && tt.eval != NONE ? tt.eval : pos.evaluate();
        ss[ply].eval = eval;
        if (!hit && !excluded) TT.store(tte, key, NONE, eval, 0, B_NONE, ttPv, 0, ply);
        if (hit && ttValue != NONE && ((ttValue > eval && (tt.bound & B_LOWER)) || (ttValue < eval && (tt.bound & B_UPPER)))) eval = ttValue;
    }
    bool improving = !inCheck &&
        ply >= 2 &&
        ss[ply - 2].eval != NONE &&
        eval > ss[ply - 2].eval;

    if (!PV && !inCheck && !excluded) {
        if (depth <= 3 && eval + OptRazorMargin + 300 * depth * depth / 2 <= alpha) { Value v = qsearch<false>(alpha - 1, alpha, ply); if (v < alpha) return v; }
        if (depth < 9 && eval - OptReverseFutilityMargin * (depth - improving) >= beta && eval < TBWIN_IN_MAX && beta > -TBWIN_IN_MAX) return (eval + beta) / 2;
        if (ply >= 1 && ss[ply - 1].cur != NULLMV && eval >= beta && ss[ply].eval >= beta - 20 * depth + 200 && pos.npm(us) >= std::max(OptNullMinMaterial, 1) && ply >= nmpMinPly && beta > -TBWIN_IN_MAX) {
            int R = 3 + depth / 3 + std::min((eval - beta) / 200, 3);
            ss[ply].cur = NULLMV; ss[ply].cont = &cont[0][0][0];
            PREFETCH(&TT.at(pos.key() ^ ZSide ^ (pos.ep() >= 0 ? ZEp[pos.ep() & 7] : 0)));
            pos.do_null();
            Value v = -search<false>(-beta, -beta + 1, depth - R, ply + 1, !cutNode);
            pos.undo_null();
            if (Stop.load(std::memory_order_relaxed)) return 0;
            if (v >= beta) {
                if (v >= TBWIN_IN_MAX) v = beta;
                if (nmpMinPly || depth < 14) return v;
                nmpMinPly = ply + 3 * (depth - R) / 4;
                Value vv = search<false>(beta - 1, beta, depth - R, ply, false);
                nmpMinPly = 0;
                if (vv >= beta) return v;
            }
            ss[ply].cur = 0;
        }
        // ProbCut
        Value pb = beta + OptProbCutMargin - 60 * improving;
        if (depth >= 5 && std::abs(beta) < TBWIN_IN_MAX && !(hit && tt.depth >= depth - 3 && ttValue != NONE && ttValue < pb)) {
            Move pm[256]; int pn = pos.gen(pm, GEN_CAPS);
            // ProbCut is a cutoff search: test the most promising captures first.
            // Selection is cheap here because the capture list is small.
            for (int i = 0; i < pn; ++i) {
                int bestIndex = i;
                int bestScore = -1000000000;
                for (int j = i; j < pn; ++j) {
                    const int from = mfrom(pm[j]), to = mto(pm[j]);
                    const int attacker = pos.board[from];
                    const int victim = mtype(pm[j]) == EP ? PAWN : ptype(pos.board[to]);
                    int score = PieceValue[victim] * 16
                        - PieceValue[ptype(attacker)] * 2;
                    if (victim) score += capHist[attacker][to][victim] / 8;
                    if (mtype(pm[j]) == PROMO) score += PieceValue[mpromo(pm[j])];
                    if (score > bestScore) { bestScore = score; bestIndex = j; }
                }
                std::swap(pm[i], pm[bestIndex]);
            }
            for (int i = 0; i < pn; i++) {
                Move m = pm[i];
                if (m == excluded || !pos.legal(m) || !pos.see_ge(m, pb - eval)) continue;
                ss[ply].cur = m; ss[ply].cont = cont[pos.board[mfrom(m)]][mto(m)];
                PREFETCH(&TT.at(pos.key_after(m)));
                pos.do_move(m);
                Value v = -qsearch<false>(-pb, -pb + 1, ply + 1);
                if (v >= pb) v = -search<false>(-pb, -pb + 1, depth - 4, ply + 1, !cutNode);
                pos.undo_move();
                if (Stop.load(std::memory_order_relaxed)) return 0;
                if (v >= pb) { TT.store(tte, key, v, eval, depth - 3, B_LOWER, ttPv, m, ply); return v; }
            }
            ss[ply].cur = 0;
        }
    }
    if (depth >= 4 && !ttMove && (PV || cutNode)) depth--;   // internal iterative reduction

    Value best = -INF; Move bestMove = 0;
    int moveCount = 0, nq = 0, nc = 0; Move quiets[64], caps[32];
    MovePicker mp(*this, ply, root ? 0 : ttMove, false);
    size_t rootIdx = pvIdx;
    for (;;) {
        Move m;
        size_t currentRootIndex = 0;
        if (root) {
            if (rootIdx >= rootMoves.size()) break;
            currentRootIndex = rootIdx;
            m = rootMoves[rootIdx++].move;
        }   // root: previous-iteration order
        else if (!(m = mp.next())) break;
        if (m == excluded) continue;
        if (!pos.legal(m)) continue;
        moveCount++;
        int f = mfrom(m), t = mto(m), pc = pos.board[f];
        bool capture = pos.board[t] || mtype(m) == EP, promo = mtype(m) == PROMO;
        bool quiet = !capture && !promo;
        bool givesCheck = pos.gives_check(m);
        int newDepth = depth - 1;
        int r0 = LMR[std::min(depth, 63)][std::min(moveCount, 63)];
        int histScore = quiet ? mp.quiet_score(m) : 0;

        // Never prune legal evasions: a quiet or losing-looking move may be the only way out of check.
        if (!root && !inCheck && best > -TBWIN_IN_MAX && pos.has_nonpawn(us)) {
            const int lmrDepth = std::max(newDepth - r0, 0);
            if (!capture && !givesCheck) {
                // Coordinate quiet-move pruning: history is the shared signal.
                // Good history protects a move from LMP and relaxes its other
                // pruning thresholds; poor history modestly tightens them.
                const bool historyGood = histScore >= 3000;
                const int lateMoveThreshold = (3 + depth * depth) / (2 - improving);
                if (!PV && moveCount >= lateMoveThreshold && !historyGood) {
                    if (OptDebug) ++diagLmpPrunes;
                    continue;
                }
                if (lmrDepth < 7 && histScore < -3000 * depth) {
                    if (OptDebug) ++diagHistoryPrunes;
                    continue;
                }

                const int historyFutility = std::clamp(histScore / 32, -100, 100);
                const int futilityMargin = OptFutilityBase
                    + 150 * lmrDepth + historyFutility;
                if (lmrDepth < 8 && eval + futilityMargin <= alpha) {
                    if (OptDebug) ++diagFutilityPrunes;
                    continue;
                }

                const int historySee = std::clamp(histScore / 64, -80, 80);
                const int seeThreshold = -30 * lmrDepth * lmrDepth - historySee;
                if (!pos.see_ge(m, seeThreshold)) {
                    if (OptDebug) ++diagSeePrunes;
                    continue;
                }
                if (historyGood && !QuietSearchOutput) ++diagHistoryProtected;
            }
            else if (!pos.see_ge(m, -190 * depth)) {
                if (OptDebug) ++diagSeePrunes;
                continue;
            }
        }

        int ext = 0;
        if (!root && depth >= 7 && m == ttMove && !excluded && hit && std::abs(ttValue) < TBWIN_IN_MAX && (tt.bound & B_LOWER) && tt.depth >= depth - 3) {
            Value sBeta = ttValue - (82 + 65 * (ttPv && !PV)) * depth / 64;
            ss[ply].excluded = m;
            Value v = search<false>(sBeta - 1, sBeta, (depth - 1) / 2, ply, cutNode);
            ss[ply].excluded = 0;
            if (Stop.load(std::memory_order_relaxed)) return 0;
            if (v < sBeta) ext = (!PV && v < sBeta - 25) ? 2 : 1;
            else if (sBeta >= beta) return sBeta;
            else if (ttValue >= beta) ext = -1;
            else if (cutNode) ext = -1;
        }
        else if (givesCheck) ext = 1;
        newDepth += ext;

        if (OptDebug) ++diagMovesSearched; // Count only moves that survive pruning and enter search.
        ss[ply].cur = m; ss[ply].cont = cont[pc][t];
        PREFETCH(&TT.at(pos.key_after(m)));
        pos.do_move(m);

        // Conservative threat extension: verify quiet moves that create a
        // clean attack on an enemy queen or rook. Limit checks to early moves
        // at meaningful depth to keep the added work bounded.
        int childDepth = newDepth;
        if (!root && !inCheck && quiet && !givesCheck && ext == 0
            && depth >= 6 && moveCount <= 4) {
            U64 majorTargets = pos.pieces(us ^ 1, QUEEN) | pos.pieces(us ^ 1, ROOK);
            while (majorTargets) {
                int target = pop_lsb(majorTargets);
                if (pos.attacked_by(target, us) &&
                    !pos.attacked_by(target, us ^ 1)) {
                    childDepth++;
                    break;
                }
            }
        }

        Value v;
        if (depth >= 2 && moveCount > 1 + (root ? 1 : 0) && (!capture || !ttPv)) {
            int r = r0;

            // Search-context adjustments
            r += !PV;
            r -= improving;
            r += cutNode ? 2 : 0;
            r -= givesCheck;
            r -= ttPv;
            r -= inCheck;

            // EXPERIMENT: hyper-aggressive LMR.
            // Add one ply to late-move reductions, then another for quiet
            // moves after the first few candidates. Poor-history quiets get
            // one additional ply; positive history still protects candidates.
            // The existing fail-high path below verifies reduced moves at
            // full depth, and PV nodes get a full-window search when needed.
            r += 1;
            if (quiet && moveCount >= 6)
                r += 1;
            if (quiet && histScore < 0)
                r += 1;

            // Search-context adjustments
            if (quiet) {
                r -= histScore / 5500;
                if (histScore > 7000) r--;
                else if (histScore < -7000) r++;
            }

            // Volatile positions and forcing moves deserve more protection.
            if (EvalInstability.load(std::memory_order_relaxed) > 0.55 && quiet)
                r -= 1;
            if (givesCheck)
                r -= 1;
            if (moveCount == 2 && PV)
                r--;
            if (ttMove == m)
                r--;

            // Never reduce below zero or search a negative child depth.
            r = std::clamp(r, 0, std::max(0, childDepth - 1));

            int d = childDepth - r;
            v = -search<false>(-alpha - 1, -alpha, d, ply + 1, true);
            if (v > alpha && d < childDepth) v = -search<false>(-alpha - 1, -alpha, childDepth, ply + 1, !cutNode);
        }
        else if (!PV || moveCount > 1) v = -search<false>(-alpha - 1, -alpha, childDepth, ply + 1, !cutNode);
        else v = alpha + 1;
        if (PV && (moveCount == 1 || v > alpha)) v = -search<true>(-beta, -alpha, childDepth, ply + 1, false);
        pos.undo_move();
        if (Stop.load(std::memory_order_relaxed)) return 0;

        if (root) {
            RootMove& rm = rootMoves[currentRootIndex];
            rm.selDepth = selDepth;
            if (moveCount == 1 || v > alpha) {
                rm.score = v; rm.pv.assign(1, m);
                for (int k = 1; k < pvl[1]; k++) rm.pv.push_back(pvt[1][k]);
            }
            else rm.score = -INF;
        }
        if (v > best) {
            best = v;
            if (v > alpha) {
                bestMove = m;
                if (PV) { pvt[ply][ply] = m; for (int k = ply + 1; k < pvl[ply + 1]; k++) pvt[ply][k] = pvt[ply + 1][k]; pvl[ply] = std::max(pvl[ply + 1], ply + 1); }
                if (v >= beta) {
                    if (OptDebug) ++diagBetaCutoffs;
                    if (moveCount == 1) if (OptDebug) ++diagFirstMoveCutoffs;
                    if (!root && m == ttMove) if (OptDebug) ++diagTTMoveCutoffs;
                    break;
                }
                alpha = v;
            }
        }
        if (m != bestMove) { if (capture && nc < 32) caps[nc++] = m; else if (quiet && nq < 64) quiets[nq++] = m; }
    }
    if (!moveCount)
        return excluded ? alpha : inCheck ? -MATE + ply : 0;

    if (!inCheck && !excluded && std::abs(best) < TBWIN_IN_MAX &&
        std::abs(eval) < TBWIN_IN_MAX) {
        int corrBonus = std::clamp(
            (best - eval) * depth / 8,
            -256, 256
        );

        update_correction_history(us, pos.key(), corrBonus);
    }

    if (bestMove)
        update_stats(bestMove, depth, ply, quiets, nq, caps, nc);
    if (!excluded && !(root && pvIdx > 0))
        TT.store(tte, key, best, ss[ply].eval, depth, best >= beta ? B_LOWER : (PV && bestMove) ? B_EXACT : B_UPPER, ttPv, bestMove, ply);
    return best;
}

void Thread::iterate() {
    for (auto& s : stackArr) { s = Stack(); s.cont = &cont[0][0][0]; }
    nmpMinPly = 0; completedDepth = 0;
    if (id == 0) {
        EvalInstability = 0.0;
        PreviousRootEval = 0;
        HasPreviousRootEval = false;
    }
    int maxDepth = LIM.depth ? std::min(LIM.depth, MAX_PLY - 2) : MAX_PLY - 2;
    int multiPV = (int)std::min<size_t>(OptMultiPV, rootMoves.size());
    int stability = 0; Move lastBest = 0;
    for (rootDepth = 1; rootDepth <= maxDepth && !Stop; rootDepth++) {
        diagSearchNodes = diagMovesSearched = 0;
        diagBetaCutoffs = diagFirstMoveCutoffs = diagTTMoveCutoffs = 0;
        diagLmpPrunes = diagHistoryPrunes = diagFutilityPrunes = 0;
        diagSeePrunes = diagHistoryProtected = 0;
        qsNodes = qsEvals = qsTTHits = qsTTCutoffs = 0;
        qsDeltaPrunes = qsSEEPrunes = qsIllegalMoves = 0;
        qsMovesSearched = qsCheckEvasions = 0;
        // Full lazy SMP: helper threads wait for the main thread to reach the
        // current depth before starting it, so no helper races ahead of the
        // leader and wastes work on depths the main thread hasn't finished.
        if (id != 0 && rootDepth > 1) {
            while (!Stop && Threads[0]->completedDepth < rootDepth - 1)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        for (auto& rm : rootMoves) rm.prev = rm.score;
        for (pvIdx = 0; pvIdx < multiPV && !Stop; pvIdx++) {
            selDepth = 0;
            Value prev = rootMoves[pvIdx].prev == -INF ? 0 : rootMoves[pvIdx].prev;
            Value delta = 17
                + (stability < 2 ? 14 : stability < 4 ? 7 : 0)
                + (Value)std::lround(EvalInstability * 24.0);
            Value alpha = -INF, beta = INF;
            if (rootDepth >= 5) {
                alpha = std::max(prev - delta, -INF);
                beta = std::min(prev + delta, INF);
            }
            while (true) {
                Value v = search<true>(alpha, beta, rootDepth, 0, false);
                std::stable_sort(rootMoves.begin() + pvIdx, rootMoves.end(), [](const RootMove& a, const RootMove& b) { return a.score > b.score || (a.score == b.score && a.prev > b.prev); });
                if (Stop) break;
                if (v <= alpha) { beta = (alpha + beta) / 2; alpha = std::max(v - delta, -INF); }
                else if (v >= beta) beta = std::min(v + delta, INF);
                else break;
                delta += delta / 3 + 5;
            }
            std::stable_sort(rootMoves.begin(), rootMoves.begin() + pvIdx + 1, [](const RootMove& a, const RootMove& b) { return a.score > b.score || (a.score == b.score && a.prev > b.prev); });
            if (id == 0 && (Stop || pvIdx + 1 == multiPV)) print_info(rootDepth);
        }
        if (!Stop) completedDepth = rootDepth;
        if (id == 0 && !Stop) {
            if (rootMoves[0].move == lastBest) stability++; else { stability = 0; lastBest = rootMoves[0].move; }
            Value sc = rootMoves[0].score;
            update_eval_instability(sc);
            if (LIM.mate && std::abs(sc) >= MATE_IN_MAX && (MATE - std::abs(sc) + 1) / 2 <= LIM.mate) Stop = true;
            if (UseTime && !Pondering && sc >= MATE_IN_MAX && rootDepth >= MATE - sc + 2) Stop = true;
            if (UseTime && !Pondering) {
                double stabilityFactor = stability >= 6 ? 0.60 : stability >= 3 ? 0.80 : 1.0;
                if (rootMoves.size() == 1) stabilityFactor = 0.10;
                double instabilityFactor = 1.0;
                if (rootMoves[0].prev != -INF && std::abs(sc - rootMoves[0].prev) >= 80) instabilityFactor = 1.15;
                if (stability == 0) instabilityFactor = std::max(instabilityFactor, 1.10);
                double complexityFactor = OptAdaptiveTime ? (0.85 + 0.55 * SearchComplexity) : 1.0;
                i64 target = (i64)(OptimumTime * complexityFactor * stabilityFactor * instabilityFactor);
                target = std::clamp<i64>(target, 1, std::max<i64>(1, MaximumTime));
                if (now_ms() - StartTime >= target) Stop = true;
            }
        }
    }
    flush_nodes();
}

// ----------------------------------------------------------------------------

// ============================================================================
// Root search driver (Alpha-Beta/PVS only).
// Kept in the search module alongside the Alpha-Beta worker implementation.
// ============================================================================
Position RootPos(8192);
std::thread SearchThread;

void setup_time(int us) {
    StartTime = now_ms();
    UseTime = false;
    if (LIM.infinite) return;
    if (LIM.movetime) {
        UseTime = true;
        OptimumTime = MaximumTime = std::max<i64>(1, LIM.movetime - OptOverhead);
        return;
    }
    if (LIM.timeGiven) {
        UseTime = true;
        i64 mtg = LIM.movestogo ? std::min(LIM.movestogo, 50) : 40;
        i64 avail = std::max<i64>(1, LIM.time[us] - OptOverhead);
        OptimumTime = std::min<i64>(avail * 8 / 10,
            avail / mtg + LIM.inc[us] * 3 / 4);
        if (OptPonder) OptimumTime += OptimumTime / 4;
        MaximumTime = std::min<i64>(avail * 8 / 10, OptimumTime * 2);
        OptimumTime = std::max<i64>(1, std::min(OptimumTime, MaximumTime));
    }
}

void start_search() {
    Stop = false;
    TT.gen++;
    TBHits = 0;
    const int us = RootPos.side;
    std::vector<RootMove> rms;
    Move ml[256];
    const int n = RootPos.gen(ml, GEN_ALL);
    for (int i = 0; i < n; ++i) {
        if (!RootPos.legal(ml[i])) continue;
        if (!LIM.searchmoves.empty() &&
            std::find(LIM.searchmoves.begin(), LIM.searchmoves.end(), ml[i]) == LIM.searchmoves.end())
            continue;
        RootMove rm;
        rm.move = ml[i];
        rms.push_back(rm);
    }
    if (rms.empty()) {
        puts("info depth 0 score mate 0");
        puts("bestmove 0000");
        fflush(stdout);
        return;
    }
#ifdef USE_FATHOM
    if (TBLargestPieces && popcount(RootPos.occ()) <= TBLargestPieces && !RootPos.castling()) {
        unsigned res[TB_MAX_MOVES];
        unsigned r = tb_probe_root(
            RootPos.byColor[WHITE], RootPos.byColor[BLACK],
            RootPos.byType[KING], RootPos.byType[QUEEN],
            RootPos.byType[ROOK], RootPos.byType[BISHOP],
            RootPos.byType[KNIGHT], RootPos.byType[PAWN],
            RootPos.rule50(), 0, RootPos.ep() < 0 ? 0 : RootPos.ep(),
            us == WHITE, res);
        if (r != TB_RESULT_FAILED) {
            const unsigned wdl0 = TB_GET_WDL(res[0]);
            const unsigned dtz0 = TB_GET_DTZ(res[0]);
            std::vector<RootMove> keep;
            for (int i = 0; i < TB_MAX_MOVES && res[i] != TB_RESULT_FAILED; ++i) {
                if (TB_GET_WDL(res[i]) != wdl0 ||
                    (wdl0 == TB_WIN && TB_GET_DTZ(res[i]) != dtz0))
                    continue;
                const unsigned pr = TB_GET_PROMOTES(res[i]);
                const int pt = pr == TB_PROMOTES_QUEEN ? QUEEN :
                    pr == TB_PROMOTES_ROOK ? ROOK :
                    pr == TB_PROMOTES_BISHOP ? BISHOP :
                    pr == TB_PROMOTES_KNIGHT ? KNIGHT : 0;
                for (const auto& rm : rms) {
                    if (mfrom(rm.move) == (int)TB_GET_FROM(res[i]) &&
                        mto(rm.move) == (int)TB_GET_TO(res[i]) &&
                        (mtype(rm.move) == PROMO ? mpromo(rm.move) : 0) == pt)
                        keep.push_back(rm);
                }
            }
            if (!keep.empty()) {
                rms = std::move(keep);
                TBHits += rms.size();
            }
        }
    }
#endif
    setup_time(us);
    SearchComplexity = std::clamp(
        std::log2((double)rms.size() + 1.0) / 4.0, 0.0, 1.0);

    while ((int)Threads.size() < OptThreads)
        Threads.emplace_back(new Thread((int)Threads.size()));
    while ((int)Threads.size() > OptThreads)
        Threads.pop_back();
    for (auto& t : Threads) {
        t->pos.copy_from(RootPos);
        t->rootMoves = rms;
        t->nodes = 0;
        t->localNodes = 0;
        t->completedDepth = 0;
    }

    std::vector<std::thread> helpers;
    for (size_t i = 1; i < Threads.size(); ++i)
        helpers.emplace_back([i] { Threads[i]->iterate(); });
    Threads[0]->iterate();
    while (!Stop && (Pondering || LIM.infinite))
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    Stop = true;
    for (auto& h : helpers) h.join();

    Thread* best = Threads[0].get();
    for (auto& t : Threads) {
        if (t->completedDepth > best->completedDepth &&
            t->rootMoves[0].score >= best->rootMoves[0].score - 20 &&
            t->rootMoves[0].score != -INF)
            best = t.get();
    }
    if (best != Threads[0].get())
        best->print_info(best->completedDepth);
    const RootMove& rm = best->rootMoves[0];
    std::string out = "bestmove " + move_str(rm.move);
    if (rm.pv.size() > 1)
        out += " ponder " + move_str(rm.pv[1]);
    if (!QuietSearchOutput) {
        puts(out.c_str());
        fflush(stdout);
    }
}
