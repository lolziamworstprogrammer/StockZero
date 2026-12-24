# Independent engine architecture

Stock and Zero are separate products during development. They must compile, launch, search, and pass tests without the other engine present.

## Stock
- Executable: `stock.exe`
- UCI identity: `Stock`
- Search: Alpha-Beta / PVS only
- Evaluation: Stock-owned NNUE and evaluation code
- Search state, transposition table, options, and tests belong to Stock.

## Zero
- Executable: `zero.exe`
- UCI identity: `Zero`
- Search: MCTS / PUCT only
- Evaluation: Zero-owned policy/value network
- Search state, model loader, inference, training, options, and tests belong to Zero.

## Hard separation rules
1. Neither executable may launch, link against, or call the other engine.
2. Stock must contain no MCTS search, MCTS options, or Zero model/training code.
3. Zero must contain no Alpha-Beta/PVS search, Stock NNUE, or Stock search driver.
4. Neither engine may require the other's source files, headers, weights, or generated artifacts to build.
5. Common chess rules code may be copied or extracted later, but neither engine may depend on the other's implementation.
6. Build scripts, UCI identity, benchmarks, and regression tests are engine-specific.
7. Do not create a hybrid executable until the user explicitly authorizes that phase.

## Migration gates
- Gate 1: independent source ownership and entry points.
- Gate 2: independent builds and UCI smoke tests.
- Gate 3: independent perft, tactical, and regression tests.
- Gate 4: independent strength testing and tuning.
- Gate 5: only then consider a separate hybrid project.

A branch is not considered independent until its own executable builds and passes its tests without the other engine's files.