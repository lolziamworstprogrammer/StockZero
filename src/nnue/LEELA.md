# Optional Leela ONNX inference and PUCT integration

Build with `USE_LEELA=1` for an external ONNX model, or `USE_LEELA=1 EMBED_L=1` to compile `LEELA_NET` (default `model.onnx`) into the executable.

To embed both StockZero NNUE and Leela:

    make clean
    make EMBED=1 EMBED_L=1 USE_LEELA=1

To select another uncompressed ONNX file, set `LEELA_NET=path/to/model.onnx`. The generated C++ byte array is compiled into the executable, so the model file is not needed at runtime. External `.onnx` and `.onnx.gz` loading remains supported. `EMBED_L=1` expects an uncompressed ONNX source file.

With `EMBED_L=1`, the default `LeelaFile` is `<embedded>`. Setting `LeelaFile` to an external `.onnx` or `.onnx.gz` file overrides the embedded model for that session.

## Network compatibility

The integrated model is the ONNX export of Leela network `791556.pb.gz`. Its metadata identifies:

- `INPUT_CLASSICAL_112_PLANE`
- `OUTPUT_WDL`
- `NETWORK_SE_WITH_HEADFORMAT`
- `POLICY_ATTENTION`
- `VALUE_WDL`

StockZero encodes the 112 input planes, including up to eight historical positions, classical castling planes, side-to-move, rule-50 count and constant planes. The 1,858 policy outputs are mapped to legal StockZero moves and normalized over legal moves only. The WDL head is converted to a side-to-move value (`win - loss`) for PUCT backup.

## UCI

    uci
    isready
    setoption name UseLeela value true
    leelatest
    go depth 12

`UseLeela` enables Leela policy priors and WDL leaf values inside MCTS. If the model is unavailable or inference fails, StockZero falls back to its NNUE/PVS root priors and QSearch leaf evaluation. Alpha-Beta remains the main search; PUCT is a bounded sidecar. The 17-ply MCTS path cap is preserved.

OpenCV DNN currently uses its default backend. GPU acceleration depends on the OpenCV build and is not guaranteed by this integration.
