# Zero PyTorch companion (migration stage 1)

This folder contains a PyTorch implementation of Zero's current small policy/value
network. It is deliberately separate from Stock and does not change the C++ PUCT
search or current trainer.

## Install

```bash
python -m pip install -r requirements.txt
```

## Create a native PyTorch checkpoint

```bash
python zero_torch.py init --output zero.pth
```

## Import existing C++ weights

The importer accepts the current binary `ZERONN2` `zero.nn` format:

```bash
python zero_torch.py import-cpp zero.nn --output zero.pth
```

This transfers inference weights. The old C++ checkpoint does not contain an
optimizer state, so optimizer momentum/history cannot be recovered.

## Export for eventual C++ inference

```bash
python zero_torch.py export zero.pth --output zero.onnx
```

The ONNX inputs are `board` (float32 [batch, 768]), `side` (int64 [batch]),
and `material` (float32 [batch]); outputs are `policy_logits` ([batch, 4096])
and `value` ([batch]). Board features use the existing C++ ordering:
piece type planes P,N,B,R,Q,K for the side-to-move's color first, then the
opponent's six planes; each plane has 64 squares in a1..h8 order. The `side`
input is 0 for White and 1 for Black. `material` is the existing side-to-move
material feature (material balance divided by 20).

## Current limitations

- This is a format-compatible model definition and conversion/export tool, not
  yet a replacement for C++ self-play training.
- No training dataset is generated or consumed yet. Next stage is exporting
  self-play positions, legal moves, visit-count policy targets, and game outcomes
  from C++, then training this model with PyTorch.
- C++ still loads `zero.nn`; it cannot load `.pth` or `.onnx` until ONNX
  Runtime inference is integrated and tested.
- Keep a backup of `zero.nn` before experimenting.

## C++ ONNX Runtime inference

The standalone engine can optionally use ONNX Runtime for policy/value inference.
The default build remains dependency-free and continues to use the native
`zero.nn` checkpoint.

On Windows, obtain the ONNX Runtime **Windows x64 CPU** package matching your
compiler/runtime, extract it, then build from the repository root:

```bat
fullmake-zero-onnx.bat C:\\onnxruntime-win-x64
```

Or set `ONNXRUNTIME_DIR` and use `make -f Makefile.zero zero`. The directory
must contain `include\\onnxruntime_cxx_api.h` and
`lib\\onnxruntime.lib`. The ONNX Runtime DLL must be beside the executable
or on `PATH`.

Start `zero-onnx.exe` and select the model through UCI:

```text
uci
setoption name ModelFile value zero.onnx
isready
position startpos
go depth 20
```

The ONNX model is evaluated once per expanded PUCT node. C++ filters the
4,096 policy logits to legal moves and normalizes those legal-move priors.
The value output is used as the side-to-move evaluation.

The ONNX build is opt-in via `ZERO_USE_ONNX`; normal Zero builds do not require
ONNX Runtime. This path is inference only. Self-play training still uses the
existing native C++ trainer until the PyTorch data/training pipeline is added.

## Self-play training workflow

Build the native Zero engine, then generate training examples. The exporter
appends JSONL records, so use a new filename for a fresh dataset or deliberately
reuse a file to accumulate more games:

```bash
./zero --selfplay-export 100 128 8 zero-selfplay.jsonl
```

On Windows, use the equivalent executable name:

```bat
zero.exe --selfplay-export 100 128 8 zero-selfplay.jsonl
```

Arguments are games, simulations per move, worker threads, and output JSONL.
Self-play currently also runs the legacy native trainer and updates `zero.nn`;
the JSONL is the separate dataset for PyTorch training.

Install dependencies, then train/resume the PyTorch checkpoint:

```bash
python -m pip install -r src/zero/pytorch/requirements.txt
python src/zero/pytorch/zero_torch.py train zero-selfplay.jsonl --output zero.pth --epochs 5 --batch-size 128
```

Training uses legal-move-masked policy cross-entropy over the recorded PUCT
visit distribution and value MSE against the final game result. Each epoch
saves `zero.pth` including optimizer state, so running the same command again
resumes training. The current trainer is CPU-based and loads the dataset into
memory; large datasets may require substantial RAM.

Export the trained checkpoint for the ONNX-enabled C++ engine:

```bash
python src/zero/pytorch/zero_torch.py export zero.pth --output zero.onnx
```

Then load `zero.onnx` using the UCI `ModelFile` option in an ONNX-enabled
build. Training quality still needs to be measured through engine matches;
lower training loss alone does not prove playing strength improved.
