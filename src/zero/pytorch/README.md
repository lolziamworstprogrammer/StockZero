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
