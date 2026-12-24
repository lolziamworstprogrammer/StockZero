#!/usr/bin/env python3
"""PyTorch companion for Zero's independent C++ PUCT engine.

This first-stage model mirrors the current C++ ZERONN2 network exactly.
It provides native .pth checkpoints and ONNX export. Training-data ingestion
will be added separately; this script does not pretend to train from no data.
"""
from __future__ import annotations
import argparse
import pathlib
import struct
import sys
import torch
from torch import nn

H = 16
MAGIC = b"ZERONN2\0"
PARAMS = {
    "in": 768 * H,
    "out": 4096 * H,
    "outBias": 4096,
    "hiddenBias": H,
    "sideBias": 2 * H,
    "valueWeight": H,
    "valueBias": 1,
}

class ZeroNet(nn.Module):
    def __init__(self):
        super().__init__()
        self.input_weight = nn.Parameter(torch.empty(768, H))
        self.output_weight = nn.Parameter(torch.empty(4096, H))
        self.output_bias = nn.Parameter(torch.zeros(4096))
        self.hidden_bias = nn.Parameter(torch.zeros(H))
        self.side_bias = nn.Parameter(torch.zeros(2, H))
        self.value_weight = nn.Parameter(torch.empty(H))
        self.value_bias = nn.Parameter(torch.zeros(()))
        nn.init.normal_(self.input_weight, mean=0.0, std=0.025)
        nn.init.normal_(self.output_weight, mean=0.0, std=0.025)
        nn.init.normal_(self.value_weight, mean=0.0, std=0.025)

    def forward(self, board: torch.Tensor, side: torch.Tensor, material: torch.Tensor):
        # board: [batch, 768], flattened 12x64 piece-square one-hot planes.
        h = board @ self.input_weight
        h = torch.tanh(h + self.hidden_bias + self.side_bias[side.long()])
        logits = h @ self.output_weight.T + self.output_bias
        value = torch.tanh((h * self.value_weight).sum(dim=1) + material + self.value_bias)
        return logits, value

def save_checkpoint(path: pathlib.Path, model: ZeroNet, optimizer=None, step=0):
    payload = {"format": "zero-pytorch-v1", "hidden": H,
               "model": model.state_dict(), "step": int(step)}
    if optimizer is not None:
        payload["optimizer"] = optimizer.state_dict()
    torch.save(payload, path)

def load_checkpoint(path: pathlib.Path, model: ZeroNet, optimizer=None):
    data = torch.load(path, map_location="cpu", weights_only=True)
    if data.get("format") != "zero-pytorch-v1" or data.get("hidden") != H:
        raise ValueError("Unsupported Zero PyTorch checkpoint")
    model.load_state_dict(data["model"])
    if optimizer is not None and "optimizer" in data:
        optimizer.load_state_dict(data["optimizer"])
    return int(data.get("step", 0))

def import_cpp(path: pathlib.Path, model: ZeroNet):
    raw = path.read_bytes()
    expected = 8 + sum(PARAMS.values()) * 8
    if len(raw) != expected or raw[:8] != MAGIC:
        raise ValueError(f"{path} is not a compatible ZERONN2 checkpoint (expected {expected} bytes)")
    offset = 8
    state = model.state_dict()
    mapping = [
        ("input_weight", "in", (768, H)),
        ("output_weight", "out", (4096, H)),
        ("output_bias", "outBias", (4096,)),
        ("hidden_bias", "hiddenBias", (H,)),
        ("side_bias", "sideBias", (2, H)),
        ("value_weight", "valueWeight", (H,)),
        ("value_bias", "valueBias", ()),
    ]
    for target, _, shape in mapping:
        count = 1
        for dim in shape:
            count *= dim
        values = struct.unpack_from("<" + "d" * count, raw, offset)
        offset += count * 8
        tensor = torch.tensor(values, dtype=torch.float32).reshape(shape)
        state[target] = tensor
    model.load_state_dict(state)
    print(f"Imported {path} into the PyTorch model (inference weights only).")

def export_onnx(path: pathlib.Path, model: ZeroNet):
    model.eval()
    board = torch.zeros(1, 768, dtype=torch.float32)
    side = torch.zeros(1, dtype=torch.long)
    material = torch.zeros(1, dtype=torch.float32)
    torch.onnx.export(
        model, (board, side, material), str(path),
        input_names=["board", "side", "material"],
        output_names=["policy_logits", "value"],
        dynamic_axes={"board": {0: "batch"}, "side": {0: "batch"},
                      "material": {0: "batch"}, "policy_logits": {0: "batch"},
                      "value": {0: "batch"}},
        opset_version=17,
    )
    print(f"Exported ONNX model to {path}")

def main():
    parser = argparse.ArgumentParser(description="Zero PyTorch model tools")
    sub = parser.add_subparsers(dest="command", required=True)
    init = sub.add_parser("init", help="create a fresh .pth checkpoint")
    init.add_argument("--output", default="zero.pth")
    imp = sub.add_parser("import-cpp", help="import an existing ZERONN2 zero.nn")
    imp.add_argument("input", nargs="?", default="zero.nn")
    imp.add_argument("--output", default="zero.pth")
    exp = sub.add_parser("export", help="export a .pth checkpoint to ONNX")
    exp.add_argument("input", nargs="?", default="zero.pth")
    exp.add_argument("--output", default="zero.onnx")
    args = parser.parse_args()
    model = ZeroNet()
    if args.command == "init":
        save_checkpoint(pathlib.Path(args.output), model)
        print(f"Created fresh PyTorch checkpoint: {args.output}")
    elif args.command == "import-cpp":
        import_cpp(pathlib.Path(args.input), model)
        save_checkpoint(pathlib.Path(args.output), model)
        print(f"Saved PyTorch checkpoint: {args.output}")
    elif args.command == "export":
        load_checkpoint(pathlib.Path(args.input), model)
        export_onnx(pathlib.Path(args.output), model)

if __name__ == "__main__":
    main()
