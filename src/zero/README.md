## Independent Zero engine

Zero now has its own standalone source and build path. It does not compile the combined engine, Stock search, Stock NNUE, Fathom, or shared engine globals.

Build with `fullmake-zero.bat` or `make -f Makefile.zero zero`. Run `zero.exe`, then send UCI commands. `go depth N` maps depth to a PUCT simulation budget; this is not Alpha-Beta depth.

Train with `fullmake-zero-train.bat 4 64` (games, simulations per move). Self-play updates Zero's own policy/value parameters and writes `zero.nn`. A fresh checkpoint is untrained; do not mistake initialization for a pretrained network.

This is an independent baseline, not Stockfish-strength. It still needs perft and tactical validation, repetition handling, draw rules, richer network architecture, and stronger training before serious play.