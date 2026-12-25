# Stock — Independent Alpha-Beta UCI engine

## Architecture

Stock is a standalone chess engine:
- Search: Alpha-Beta / PVS only.
- Evaluation: Stock-owned NNUE.
- Search state: Stock-owned transposition table, histories, pruning, reductions, and move ordering.
- No MCTS, PUCT, Zero policy/value network, or Leela runtime is compiled into Stock.
- Zero remains on its separate `zero` branch and is not modified by Stock builds.

## Build on Windows (MSYS2 UCRT64)

From the repository root:

```bat
fullmake-stock.bat
```

This runs the PGO build with embedded NNUE and Syzygy support and produces `stock.exe`.

For a normal build:

```sh
make clean
make EMBED=1 FATHOM=1
```

The generated executable is `stock.exe` on Windows and `stock` on Linux.

## UCI identity and options

UCI identifies the engine as `Stock`. Its options cover Hash, Threads, MultiPV, Ponder, time management, NNUE selection, search tuning, and Syzygy. There are no MCTS/PUCT options.

## Validation still required

After building, run:
1. `uci` and confirm `id name Stock`.
2. `isready` and confirm `readyok`.
3. `position startpos` followed by `go depth 13`.
4. `position startpos` followed by `perft 3`; expected count: `8902`.
5. Confirm search output contains no PUCT, MCTS, or Leela messages.
