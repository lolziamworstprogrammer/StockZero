# ZERO — Neural MCTS UCI engine

This branch is the learning MCTS engine in the StockZero family.

## Product target

- Executable: `zero.exe` (or `zero` on Unix)
- UCI identity: `Zero`
- Search: tree-based PUCT / MCTS
- Evaluation: Zero-owned trainable neural network with policy and value heads
- Training executable: `zero-train.exe`
- Training: self-play, MCTS visit-distribution targets, game-outcome value targets, replay buffer, checkpointing, and model versioning

## Zero's own neural network

Zero must not use Stock's Stockfish NNUE as its policy/value network. The initial model target is a residual convolutional network over chess position planes, with:
- a policy head producing move logits mapped to legal moves;
- a value head estimating the side-to-move outcome in the range [-1, +1].

The model architecture, board encoder, move-index mapping, tensor layout, precision, and checkpoint format must be documented and tested together. Inference must load Zero-owned weights. Random/untrained weights must never be silently presented as a trained model.

## Search/training separation

`zero.exe` performs inference and MCTS only during normal UCI games. `zero-train.exe` handles self-play and optimization offline. Training must be resumable and must save versioned checkpoints. MCTS visit counts form the policy target; final game outcomes form the value target.

Zero must not invoke Stock's Alpha-Beta search as its primary search or as a hidden fallback. Shared board/move-generation code is allowed. A tactical terminal-state evaluator and draw rules are also allowed, but no PVS/Alpha-Beta search dependency.

## Current status

The first MCTS cleanup is committed: the MCTS evaluator no longer calls Stock's PVS, qsearch, NNUE evaluation, Leela backend, or transposition-table probes. Its temporary bootstrap uses legal-move tactical priors and the shared position's handcrafted evaluation.

**This is not yet the completed Zero split.** The current UCI driver still runs the combined engine's Alpha-Beta search alongside the root MCTS sidecar, and MCTS still uses the combined engine's `RootMove`/search-driver structures. The dedicated Zero-only UCI entry point, recursive PUCT tree, Zero-owned trainable policy/value network, self-play trainer, and verified `fullmake-zero.bat` build are still pending. Do not treat this branch as a standalone Zero executable yet.
