// Root search driver: position ownership, time allocation, Syzygy root probing,
// and orchestration of the Alpha-Beta/PVS worker threads.
// This module deliberately contains no MCTS/PUCT or neural sidecar code.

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

    // A lightweight root branching estimate for adaptive time allocation.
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
