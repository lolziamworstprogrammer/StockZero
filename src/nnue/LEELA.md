# Optional Leela ONNX loader and embedding

Build with USE_LEELA=1 for an external model, or USE_LEELA=1 EMBED_L=1 to compile LEELA_NET (default model.onnx) into the executable.

To embed both StockZero NNUE and Leela:

    make clean
    make EMBED=1 EMBED_L=1 USE_LEELA=1

To select another uncompressed ONNX file, set LEELA_NET=path/to/model.onnx. The generated C++ byte array is compiled into the executable, so the model file is not needed at runtime. External .onnx and .onnx.gz loading remains supported. EMBED_L currently expects an uncompressed ONNX source file.

With EMBED_L=1, the default LeelaFile is <embedded>. Setting LeelaFile to an external .onnx or .onnx.gz file overrides the embedded model for that session.

Test using UCI:

    uci
    isready
    setoption name UseLeela value true
    leelatest
    quit

Important: the current smoke test still uses a zero-filled [1,112,8,8] tensor. This checks loading and inference only; it is not a valid chess-position encoding, and Leela is not yet connected to search or move ordering. Exact input-plane history semantics and the official 1858-move policy mapping still need implementation and tests.
