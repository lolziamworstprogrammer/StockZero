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
import json
import random
import sys
import torch
from torch import nn
import torch.nn.functional as F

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
        dynamo=False,
    )
    print(f"Exported ONNX model to {path}")


def export_cpp(path: pathlib.Path, model: ZeroNet):
    """Write a PyTorch checkpoint in the native C++ ZERONN2 binary format."""
    model.eval()
    tensors = [
        model.input_weight,
        model.output_weight,
        model.output_bias,
        model.hidden_bias,
        model.side_bias,
        model.value_weight,
        model.value_bias,
    ]
    with path.open("wb") as stream:
        stream.write(MAGIC)
        for tensor in tensors:
            values = tensor.detach().cpu().to(torch.float64).contiguous().reshape(-1).tolist()
            if values:
                stream.write(struct.pack("<" + "d" * len(values), *values))
    print(f"Exported native C++ checkpoint to {path}")


def load_selfplay(path: pathlib.Path):
    boards, sides, materials, moves, policies, values = [], [], [], [], [], []
    with path.open("r", encoding="utf-8") as stream:
        for line_no, line in enumerate(stream, 1):
            if not line.strip():
                continue
            row = json.loads(line)
            pieces, legal, target = row["board"], row["moves"], row["policy"]
            if len(pieces) != 64 or not legal or len(legal) != len(target):
                raise ValueError(f"Invalid self-play record on line {line_no}")
            feature = [0.0] * 768
            for square, piece in enumerate(pieces):
                if piece:
                    plane = (0 if piece > 0 else 6) + abs(piece) - 1
                    feature[plane * 64 + square] = 1.0
            boards.append(feature)
            sides.append(int(row["side"]))
            materials.append(float(row["material"]))
            moves.append([int(x) for x in legal])
            policies.append([float(x) for x in target])
            values.append(float(row["value"]))
    if not boards:
        raise ValueError("Dataset contains no training positions")
    return (torch.tensor(boards, dtype=torch.float32),
            torch.tensor(sides, dtype=torch.long),
            torch.tensor(materials, dtype=torch.float32),
            moves, policies, torch.tensor(values, dtype=torch.float32))


def train_model(dataset: pathlib.Path, output: pathlib.Path, epochs: int,
                batch_size: int, learning_rate: float):
    boards, sides, materials, legal_moves, policy_targets, values = load_selfplay(dataset)
    model = ZeroNet()
    optimizer = torch.optim.AdamW(model.parameters(), lr=learning_rate, weight_decay=1e-5)
    step = 0
    if output.exists():
        step = load_checkpoint(output, model, optimizer)
        print(f"Resuming {output} at step {step}")
    count = boards.shape[0]
    order = list(range(count))
    for epoch in range(1, epochs + 1):
        random.shuffle(order)
        model.train()
        policy_total = value_total = 0.0
        optimizer.zero_grad(set_to_none=True)
        pending = 0
        for index in order:
            logits, prediction = model(boards[index:index+1], sides[index:index+1],
                                       materials[index:index+1])
            legal = torch.tensor(legal_moves[index], dtype=torch.long)
            target = torch.tensor(policy_targets[index], dtype=torch.float32)
            selected = logits[0].index_select(0, legal)
            policy_loss = -(target * F.log_softmax(selected, dim=0)).sum()
            value_loss = F.mse_loss(prediction[0], values[index])
            ((policy_loss + value_loss) / batch_size).backward()
            policy_total += float(policy_loss.detach())
            value_total += float(value_loss.detach())
            pending += 1
            if pending == batch_size:
                torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
                optimizer.step()
                optimizer.zero_grad(set_to_none=True)
                step += 1
                pending = 0
        if pending:
            torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            optimizer.step()
            optimizer.zero_grad(set_to_none=True)
            step += 1
        save_checkpoint(output, model, optimizer, step)
        print(f"epoch {epoch}/{epochs} positions {count} policy_loss {policy_total/count:.6f} "
              f"value_loss {value_total/count:.6f} steps {step} saved {output}")


def main():
    parser = argparse.ArgumentParser(description="Zero PyTorch model tools")
    sub = parser.add_subparsers(dest="command", required=True)
    init = sub.add_parser("init", help="create a fresh .pth checkpoint")
    init.add_argument("--output", default="zero.pth")
    imp = sub.add_parser("import-cpp", help="import an existing ZERONN2 zero.nn")
    imp.add_argument("input", nargs="?", default="zero.nn")
    imp.add_argument("--output", default="zero.pth")
    tr = sub.add_parser("train", help="train from exported Zero self-play JSONL")
    tr.add_argument("dataset", nargs="?", default="zero-selfplay.jsonl")
    tr.add_argument("--output", default="zero.pth")
    tr.add_argument("--epochs", type=int, default=5)
    tr.add_argument("--batch-size", type=int, default=128)
    tr.add_argument("--lr", type=float, default=0.001)
    cpp = sub.add_parser("export-cpp", help="export a .pth checkpoint to native C++ zero.nn")
    cpp.add_argument("input", nargs="?", default="zero.pth")
    cpp.add_argument("--output", default="zero.nn")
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
    elif args.command == "train":
        train_model(pathlib.Path(args.dataset), pathlib.Path(args.output),
                    max(1, args.epochs), max(1, args.batch_size), args.lr)
    elif args.command == "export-cpp":
        load_checkpoint(pathlib.Path(args.input), model)
        export_cpp(pathlib.Path(args.output), model)
    elif args.command == "export":
        load_checkpoint(pathlib.Path(args.input), model)
        export_onnx(pathlib.Path(args.output), model)

if __name__ == "__main__":
    main()
