## Independent Zero engine

Zero has its own standalone source and build path. It does not compile Stock search, Stock NNUE, Fathom, or shared engine globals.

Build with `fullmake-zero.bat` or `make -f Makefile.zero zero`. Run `zero.exe`, then send UCI commands. `go depth N` maps to a PUCT simulation budget; this is not Alpha-Beta depth.

### Self-play training

Run `fullmake-zero-train.bat 1000 64 8` for 1,000 games, 64 simulations per move, and 8 workers. The trainer loads `zero.nn` when a valid checkpoint exists; otherwise it starts from fresh parameters. It saves the updated model after each worker wave.

Self-play now:
- Samples moves from visit counts instead of always taking the single most-visited move. It uses a higher temperature for the first 20 plies and a lower temperature later.
- Detects threefold repetitions and the 50-move draw condition.
- Treats stalemate and the 120-ply game cap as draws.
- Reports decisive/drawn game totals, policy cross-entropy, value mean-squared error, policy entropy, throughput, and replay-buffer size.

The replay buffer is currently in-memory and is lost when the trainer process exits. The current policy/value model is still a small linear parameterization, not a modern deep residual network. These changes improve data diversity and observability; they do not establish that Zero has become strong. Compare checkpoints in fixed, color-swapped matches before judging progress.

### Validation

The standalone CI build checks compilation, start-position perft at depth 3 (8,902 nodes), and a UCI smoke test. Perft depth 3 is a useful basic check, not proof that all legal-move edge cases are correct.

Zero remains an experimental independent MCTS/PUCT engine. It still needs broader perft positions, tactical validation, complete draw rules (including insufficient material and the 75-move rule), a stronger network, persistent replay, and statistically meaningful strength testing.
