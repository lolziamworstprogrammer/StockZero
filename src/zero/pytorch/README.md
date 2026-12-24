# Zero PyTorch companion

PyTorch is an optional checkpoint-conversion and ONNX-export stage. Zero's
original C++ PUCT engine and C++ self-play trainer remain the primary engine
and trainer. This workflow does not combine Zero with Stock.

## One-command Windows workflow

Run from the repository root:

```bat
fullmake-zero-train.bat
```

By default, the script builds the original C++ trainer and runs:

```bat
zero-train.exe --selfplay 1000 64 8
```

You can pass custom trainer arguments:

```bat
fullmake-zero-train.bat 100 64 8
```

When C++ training finishes and writes `zero.nn`, the script asks:

1. Convert the trained C++ checkpoint to `zero.pth`?
2. If conversion succeeds, export `zero.pth` to `zero.onnx` now?

Answer Y or N at each prompt. Saying N keeps the existing checkpoint and
skips that optional stage. The conversion copies the trained model weights;
it does not initialize a fresh network. The C++ `zero.nn` file is left
untouched.

Install the Python dependencies once before choosing conversion:

```bat
python -m pip install -r src/zero/pytorch/requirements.txt
```

## Manual conversion

The importer accepts the current binary `ZERONN2` C++ checkpoint:

```bash
python src/zero/pytorch/zero_torch.py import-cpp zero.nn --output zero.pth
```

The C++ checkpoint contains inference weights, not optimizer state, so
optimizer momentum/history cannot be recovered.

## Native C++ inference (recommended)

Zero already has a dependency-free C++ inference implementation for its
native `ZERONN2` checkpoint format. After training a model with PyTorch,
export it back to the format the normal engine reads:

```bash
python src/zero/pytorch/zero_torch.py export-cpp zero.pth --output zero.nn
```

Then build and run the ordinary engine:

```bat
fullmake-zero.bat
zero.exe
```

The engine loads `zero.nn` directly and evaluates the policy and value
heads inside its own C++ PUCT search. No ONNX Runtime, LibTorch, or other
inference runtime is required. The exporter preserves the ZERONN2 tensor
ordering and writes the parameters as little-endian float64 values expected
by the existing C++ loader.

**Important:** Back up an existing `zero.nn` before exporting over it.

## Manual ONNX export

```bash
python src/zero/pytorch/zero_torch.py export zero.pth --output zero.onnx
```

The ONNX inputs are `board` (float32 [batch, 768]), `side` (int64 [batch]),
and `material` (float32 [batch]); outputs are `policy_logits`
([batch, 4096]) and `value` ([batch]). Board features use the existing C++
ordering: six piece-type planes for White followed by six for Black, each
with 64 squares in a1..h8 order. The `side` input is 0 for White and 1 for
Black. `material` is the side-to-move material balance divided by 20.

## Optional PyTorch training from exported self-play data

This is separate from the original C++ trainer. The exporter writes JSONL
records for PyTorch training and does not run native C++ replay training:

```bat
zero.exe --selfplay-export 100 128 8 zero-selfplay.jsonl
python src/zero/pytorch/zero_torch.py train zero-selfplay.jsonl --output zero.pth --epochs 5 --batch-size 128
```

The PyTorch trainer uses legal-move-masked policy cross-entropy and value MSE.
Its checkpoints include optimizer state and can be resumed. The current
implementation loads the dataset into memory, so very large datasets need
substantial RAM.

## ONNX Runtime inference in C++

The default C++ build remains dependency-free and loads native `zero.nn`.
To use `zero.onnx`, build the optional ONNX Runtime version:

```bat
fullmake-zero-onnx.bat C:\\onnxruntime-win-x64
```

The ONNX Runtime DLL must be beside the executable or on `PATH`. Then select
the model through UCI:

```text
setoption name ModelFile value zero.onnx
isready
position startpos
go depth 20
```

ONNX export alone does not make the default executable load ONNX; the engine
must be built with ONNX Runtime support. Measure playing strength with matches:
lower training loss or successful export does not by itself prove the engine
has become stronger.


## Small Leela-inspired ResNet (new training path)

The experimental residual model is in `zero_resnet.py`. Its initial
configuration is deliberately modest:

- 13 input planes: 12 absolute-color piece planes plus a side-to-move plane.
- 64 convolution channels and 4 residual blocks.
- A policy head producing 4096 from-to logits, masked to legal moves during
  training.
- A three-class value head: loss, draw, win.

Generate training positions with the current independent C++ Zero self-play
exporter, then train the ResNet:

```bat
zero.exe --selfplay-export 100 128 8 zero-selfplay.jsonl
python src/zero/pytorch/zero_resnet.py train zero-selfplay.jsonl --output zero-resnet.pth --epochs 5 --batch-size 32
```

Training resumes from `zero-resnet.pth` when that checkpoint exists. Add
`--fresh` to start a new model. The trainer automatically uses CUDA when
PyTorch detects a CUDA device; use `--device cpu` to force CPU training.

**Integration status:** the native C++ engine can now load the exported
`zero-resnet.pb.gz` directly for PUCT inference. See the protobuf/gzip section
below. The `.pth` file itself is still not read by C++; convert it to `.pb.gz`
first.
Stock remains a separate Alpha-Beta engine.


## Zero protobuf/gzip checkpoints

Zero now has its own protobuf schema at `zero_checkpoint.proto` and a
converter at `zero_checkpoint.py`. The resulting `.pb.gz` stores every
ResNet state-dict tensor as a named tensor with dtype, shape, and raw bytes,
plus architecture metadata and the training step. Gzip compression is applied
to the serialized protobuf.

Install the added protobuf dependency with the other Python requirements:

```bat
python -m pip install -r src/zero/pytorch/requirements.txt
```

Export a trained ResNet checkpoint:

```bat
python src/zero/pytorch/zero_checkpoint.py export zero-resnet.pth --output zero-resnet.pb.gz
```

Import it back into a PyTorch inference checkpoint:

```bat
python src/zero/pytorch/zero_checkpoint.py import zero-resnet.pb.gz --output zero-resnet-imported.pth
```

The imported file contains model weights and training-step metadata; it does
not recreate AdamW optimizer state. Keep the original `.pth` when training
will be resumed.

**Compatibility:** `zero-resnet.pb.gz` is Zero's own protobuf format. It is
not a Leela Chess Zero network file and cannot be loaded by Lc0. Zero's native
C++ reader supports the current 13-plane, 64-channel, 4-block architecture.
It uses zlib for gzip decompression; install the MSYS2 UCRT64 zlib package and
build with `fullmake-zero.bat`. The engine tries `zero-resnet.pb.gz` at startup,
then falls back to legacy `zero.nn`. The first C++ implementation is CPU-only
and still needs numerical parity testing against PyTorch.
