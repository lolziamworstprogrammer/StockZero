# STOCK — Alpha-Beta UCI engine

This branch is the Alpha-Beta engine in the StockZero family.

## Product target

- Executable: `stock.exe` (or `stock` on Unix)
- UCI identity: `Stock`
- Search: iterative-deepening PVS / Alpha-Beta
- Evaluation: Stockfish-format NNUE, independent of Zero's model
- Search features: aspiration windows, transposition table, move ordering, history heuristics, LMR, pruning, extensions, quiescence, Lazy SMP, and optional Syzygy

## Explicit exclusions

Stock must not compile or execute MCTS/PUCT, MCTS hint tables, policy/value inference, self-play, or Zero training code. It must not depend on Zero's neural model.

## Build contract

The build should produce a standalone UCI executable named `stock` without requiring `zero.exe`, Python, ONNX Runtime, or Zero model files. Stock's own NNUE may be embedded or loaded from an external EvalFile.

## Current status

This branch currently starts from the combined experimental engine. Search extraction and a dedicated Stock-only build target are still pending. Do not treat this document as proof that the split is complete.
