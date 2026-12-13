# Optional Leela ONNX loader

This is the first integration step: load an ONNX network with OpenCV DNN and
verify its policy/WDL outputs. It does **not** yet encode a chess position or
feed Leela scores into alpha-beta/MCTS.

## Build (MSYS2 UCRT64)

Install the MinGW UCRT64 OpenCV and zlib packages if they are not already
installed. The OpenCV pkg-config package name used by this Makefile is
`opencv5`.

From the repository root in the UCRT64 shell:

```sh
make clean
make USE_LEELA=1
```

The Leela-enabled build links OpenCV dynamically. Run it from the UCRT64
environment so the OpenCV DLL directory is on PATH.

## Test the model

With `model.onnx` in the working directory:

```text
uci
isready
setoption name LeelaFile value model.onnx
setoption name UseLeela value true
leelatest
quit
```

For a gzip-compressed model, use its path instead:

```text
setoption name LeelaFile value model.onnx.gz
```

A successful smoke test reports a policy output of 1858 entries and a WDL
output containing three finite float values.

The model loader accepts either a normal ONNX file or a gzip-compressed ONNX
file. Gzip data is decompressed into memory and passed to OpenCV; no temporary
extracted file is created.

## Important current limitation

The smoke test uses a zero-filled tensor with shape `[1, 112, 8, 8]`. This
only tests model loading, input binding, inference, and output dimensions.
It is **not** a valid chess-position encoding. Do not enable Leela as a search
evaluator yet. The exact input-plane format, history/repetition planes, and
the official 1858-move policy mapping must be implemented and tested before
connecting network outputs to move ordering or search values.
