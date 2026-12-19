#define STOCKZERO_ANDROID_JNI
#include "../../../../../engine.cpp"
#include <jni.h>
#include <mutex>
static std::mutex engineMutex;
static bool engineReady = false;
static std::string fromJava(JNIEnv* env, jstring value) {
    if (!value) return {};
    const char* chars = env->GetStringUTFChars(value, nullptr);
    std::string result = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(value, chars);
    return result;
}
static jstring toJava(JNIEnv* env, const std::string& value) { return env->NewStringUTF(value.c_str()); }
static std::string currentState() {
    const char* pieces = ".PNBRQK..pnbrqk";
    std::string board; board.reserve(64);
    for (int rank = 7; rank >= 0; --rank) for (int file = 0; file < 8; ++file) board += pieces[RootPos.board[rank * 8 + file]];
    Move moves[256]; int count = RootPos.gen(moves, GEN_ALL), legalCount = 0; std::string legal;
    for (int i = 0; i < count; ++i) if (RootPos.legal(moves[i])) { if (!legal.empty()) legal += ","; legal += move_str(moves[i]); ++legalCount; }
    int repetitions = 0; for (int i = 0; i <= RootPos.sp; ++i) if (RootPos.st[i].key == RootPos.key()) ++repetitions;
    bool insufficient = !(RootPos.byType[PAWN] | RootPos.byType[ROOK] | RootPos.byType[QUEEN]) && popcount(RootPos.byType[KNIGHT] | RootPos.byType[BISHOP]) <= 1;
    bool draw = RootPos.rule50() >= 100 || repetitions >= 3 || insufficient;
    bool mate = legalCount == 0 && RootPos.in_check(), stale = legalCount == 0 && !RootPos.in_check();
    bool terminal = draw || mate || stale;
    return board + "|" + (RootPos.side == WHITE ? "w" : "b") + "|" + (RootPos.in_check() ? "1" : "0") + "|" + (terminal ? "1" : "0") + "|" + (mate ? "mate" : stale ? "stalemate" : draw ? "draw" : "playing") + "|" + legal;
}
extern "C" JNIEXPORT jboolean JNICALL Java_com_stockzero_app_NativeEngine_nativeInit(JNIEnv* env, jclass, jstring netPath) {
    std::lock_guard<std::mutex> lock(engineMutex); if (engineReady) return JNI_TRUE;
    setvbuf(stdout, nullptr, _IONBF, 0); init_tables(); NNUE16::init_tables(); init_lmr();
    OptHash = 32; TT.resize(OptHash); Threads.clear(); Threads.emplace_back(new Thread(0));
    OptThreads = 1; OptMultiPV = 1; OptUseMCTS = true; OptAdaptiveMCTS = true; OptMCTSSimulations = 128;
    OptEvalFile = fromJava(env, netPath); load_nnue();
    if (!RootPos.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1")) return JNI_FALSE;
    engineReady = true; return (NNUE::loaded || nnue16_is_loaded() || nnue_sf161_is_loaded()) ? JNI_TRUE : JNI_FALSE;
}
extern "C" JNIEXPORT jstring JNICALL Java_com_stockzero_app_NativeEngine_nativeGetState(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lock(engineMutex); return toJava(env, engineReady ? currentState() : "error");
}
extern "C" JNIEXPORT jboolean JNICALL Java_com_stockzero_app_NativeEngine_nativePlayMove(JNIEnv* env, jclass, jstring moveText) {
    std::lock_guard<std::mutex> lock(engineMutex); if (!engineReady) return JNI_FALSE;
    wait_search(); Move move = parse_move(RootPos, fromJava(env, moveText));
    if (!move || !RootPos.legal(move)) return JNI_FALSE; RootPos.do_move(move); return JNI_TRUE;
}
extern "C" JNIEXPORT jstring JNICALL Java_com_stockzero_app_NativeEngine_nativeEngineMove(JNIEnv* env, jclass, jint depth, jint hardTimeMs) {
    std::lock_guard<std::mutex> lock(engineMutex); if (!engineReady) return toJava(env, "");
    wait_search(); Move legal[256]; int count = RootPos.gen(legal, GEN_ALL); bool hasMove = false;
    for (int i = 0; i < count; ++i) if (RootPos.legal(legal[i])) { hasMove = true; break; }
    if (!hasMove) return toJava(env, "");
    LIM = Limits();
    if (depth > 0) LIM.depth = std::clamp((int)depth, 1, 30);
    else { int budget = std::clamp((int)hardTimeMs, 1000, 60000); LIM.time[WHITE] = budget; LIM.time[BLACK] = budget; LIM.timeGiven = true; LIM.movestogo = 30; }
    Pondering = false; start_search();
    if (Threads.empty() || Threads[0]->rootMoves.empty()) return toJava(env, "");
    Move best = Threads[0]->rootMoves[0].move; if (!best || !RootPos.legal(best)) return toJava(env, "");
    std::string result = move_str(best); RootPos.do_move(best); return toJava(env, result);
}
extern "C" JNIEXPORT void JNICALL Java_com_stockzero_app_NativeEngine_nativeNewGame(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(engineMutex); if (!engineReady) return;
    wait_search(); TT.clear(); for (auto& thread : Threads) thread->clear_history();
    RootPos.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}
