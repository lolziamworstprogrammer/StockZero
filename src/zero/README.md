# Zero independent search core

This directory is the beginning of Zero's independent engine implementation.
The PUCT core here is standalone C++17 and does not include or call the legacy
combined search, Stock NNUE, Stock transposition table, or Stock thread globals.

## PUCT adapter

Implement a game adapter with:

- `State` and `Move` types.
- `legal_moves(state)` returning the legal moves.
- `evaluate(state, moves)` returning a side-to-move value in [-1, 1] and
  one prior per legal move.
- `apply(state, move)` returning the successor state.
- `terminal_value(state)` returning an optional terminal value from the
  current side-to-move's perspective.

Values are negated on every edge during backup. Priors are normalized by the
search core. The selected root move is the edge with the most visits.

## Standalone smoke test

From the repository root with a C++17 compiler:

```sh
g++ -std=c++17 -O2 -Wall -Wextra -pedantic src/zero/puct_test.cpp -o zero-puct-test
./zero-puct-test
```

This is a search-core milestone only. Zero still needs its own chess rules/state,
policy-value network, UCI loop, time management, and training pipeline before
it is a complete independent chess engine.
