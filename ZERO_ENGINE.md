# ZERO — Independent MCTS / PUCT UCI engine

## Target
- Executable: `zero.exe`
- UCI identity: `Zero`
- Search: Zero-owned MCTS / PUCT tree search.
- Evaluation: Zero-owned trainable policy/value neural network.
- Trainer: separate `zero-train.exe` for self-play and offline optimization.
- Build: Zero-only build scripts and generated artifacts.

## Independence requirements
Zero must not compile or link Stock's Alpha-Beta/PVS search, Stock NNUE, Stock search driver, or Stock-specific UCI options. It must build and run without Stock source files or Stock NNUE weights.

## Zero's neural network
The model must have a documented board encoder, policy move mapping, tensor layout, checkpoint format, and inference implementation. The policy head supplies priors over legal moves; the value head estimates the game outcome from the side-to-move perspective. Random or untrained weights must never be represented as a trained model.

## Training
The separate trainer performs self-play, records MCTS visit distributions and game outcomes, trains the policy/value network, and writes versioned resumable checkpoints. Normal UCI inference must not run training.

## Current repository status

**Not yet an independent executable.** The current branch still uses combined-engine structures:
- `src/search/mcts.cpp` still depends on `RootMove`, shared search globals, and the combined search lifecycle.
- `src/search/search.cpp` still contains the Alpha-Beta search implementation and its data structures.
- `src/uci/uci.cpp` and `src/main.cpp` still provide the combined engine's UCI and startup path.
- `src/position/position_movegen.cpp` still has a compile-time dependency on the Stock NNUE accumulator type.
- The current build still generates the combined `engine.exe`.

The prior MCTS cleanup removed direct calls to PVS, qsearch, Stock NNUE evaluation, Leela inference, and TT probes from the MCTS leaf path. That was only an initial cleanup, not the standalone split. The existing `fullmake.bat` is not a Zero build.

## Acceptance tests
1. Clean build creates only `zero.exe` and does not require Stock NNUE weights.
2. UCI reports `id name Zero`.
3. `uci`, `isready`, `position`, `go depth`, and `quit` work.
4. Source/build dependency scan finds no Alpha-Beta/PVS or Stock NNUE dependency.
5. MCTS, model inference, and terminal handling pass unit tests.
6. Trainer can resume from a checkpoint and produce a new versioned checkpoint.