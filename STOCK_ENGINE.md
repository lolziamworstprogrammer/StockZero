# STOCK — Independent Alpha-Beta UCI engine

## Target
- Executable: `stock.exe`
- UCI identity: `Stock`
- Search: Alpha-Beta / PVS, with Stock-owned pruning, move ordering, history, and transposition data.
- Evaluation: Stock-owned NNUE loader and evaluation.
- Build: Stock-only build scripts and generated artifacts.

## Independence requirements
Stock must not compile or link Zero's MCTS, PUCT, policy/value network, training code, or Zero-specific UCI options. It must build and run without any Zero source files or model files.

## Current repository status

**Not yet an independent executable.** The current branch still contains combined-engine code:
- `src/search/search.cpp` contains MCTS hint tables and MCTS-related move-ordering hooks.
- `src/search/mcts.cpp` is still included by the amalgamation build.
- `src/uci/uci.cpp` still exposes MCTS options and combined-engine commands.
- The current entry point and build target still produce the combined `engine.exe`.

These dependencies must be removed from Stock's source/build path before adding a Stock-only build script. Do not treat `fullmake.bat` as a Stock-only build.

## Acceptance tests
1. Clean build creates only `stock.exe`.
2. UCI reports `id name Stock`.
3. `uci`, `isready`, `position`, `go depth`, and `quit` work.
4. Source/build dependency scan finds no MCTS, PUCT, Zero network, or Zero trainer dependency.
5. Perft and Stock search regression tests pass.