# StockZero split architecture

StockZero is being developed as two independently runnable UCI engines with a shared chess core.

## Shared infrastructure

The engines share position representation, legal move generation, make/unmake, attack tables, Zobrist hashing, common UCI parsing primitives, and platform/build utilities. Shared code must not depend on either search implementation.

## Independent executables

- `stock.exe`: deterministic Alpha-Beta/PVS engine with its own Stockfish-format NNUE evaluation.
- `zero.exe`: PUCT/MCTS engine with its own trainable policy/value neural network.
- `zero-train.exe`: offline self-play/training program. Training must not run inside a normal UCI search process.

Each engine has its own UCI identity, options, search lifecycle, evaluation backend, transposition/search data, and tests. The executables must not invoke one another.

## Separation rules

1. Search-specific state stays inside its engine.
2. Stock's NNUE weights and loader are not Zero's neural network.
3. Zero inference must use Zero-owned weights and a documented model format.
4. Zero's training targets come from self-play MCTS visits and game outcomes.
5. Shared infrastructure must remain search-agnostic.
6. Do not remove existing functionality until the corresponding standalone engine builds and passes tests.

## Migration status

The `stock` and `zero` branches are created from `experimental-search-lab`. The current source is still a combined engine. The split is incremental: first isolate shared interfaces and independent build targets, then separate search/evaluation paths, then add Zero's training pipeline. No branch should be described as a finished standalone engine until its executable builds and passes UCI/perft/regression tests.
