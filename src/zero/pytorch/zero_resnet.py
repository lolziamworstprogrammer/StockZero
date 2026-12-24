#!/usr/bin/env python3
"""Small Leela-inspired residual network and trainer for Zero.

This stage trains a PyTorch ResNet from Zero's existing JSONL self-play export.
The native C++ inference bridge is a separate integration step.
"""
from __future__ import annotations

import argparse
import json
import pathlib
import random

import torch
from torch import nn
import torch.nn.functional as F

CHANNELS = 64
BLOCKS = 4
INPUT_PLANES = 13
FORMAT = "zero-resnet-v1"


class ResidualBlock(nn.Module):
    def __init__(self, channels: int = CHANNELS):
        super().__init__()
        self.conv1 = nn.Conv2d(channels, channels, 3, padding=1, bias=False)
        self.bn1 = nn.BatchNorm2d(channels)
        self.conv2 = nn.Conv2d(channels, channels, 3, padding=1, bias=False)
        self.bn2 = nn.BatchNorm2d(channels)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        residual = x
        x = F.relu(self.bn1(self.conv1(x)), inplace=True)
        x = self.bn2(self.conv2(x))
        return F.relu(x + residual, inplace=True)


class ZeroResNet(nn.Module):
    """13 input planes, four 64-channel residual blocks, policy and W/D/L heads."""
    def __init__(self):
        super().__init__()
        self.stem = nn.Sequential(
            nn.Conv2d(INPUT_PLANES, CHANNELS, 3, padding=1, bias=False),
            nn.BatchNorm2d(CHANNELS),
            nn.ReLU(inplace=True),
        )
        self.tower = nn.Sequential(*(ResidualBlock() for _ in range(BLOCKS)))

        self.policy_conv = nn.Conv2d(CHANNELS, 2, 1)
        self.policy_fc = nn.Linear(2 * 64, 4096)

        self.value_conv = nn.Conv2d(CHANNELS, 1, 1)
        self.value_fc = nn.Linear(64, 64)
        self.value_out = nn.Linear(64, 3)

    def forward(self, board: torch.Tensor):
        x = self.tower(self.stem(board))
        policy = self.policy_fc(F.relu(self.policy_conv(x), inplace=True).flatten(1))
        value = F.relu(self.value_fc(F.relu(self.value_conv(x), inplace=True).flatten(1)))
        return policy, self.value_out(value)


def encode_position(row: dict) -> torch.Tensor:
    pieces = row["board"]
    if len(pieces) != 64:
        raise ValueError("Each board must contain exactly 64 squares")
    board = torch.zeros(INPUT_PLANES, 8, 8, dtype=torch.float32)
    for square, piece in enumerate(pieces):
        if piece:
            plane = (0 if piece > 0 else 6) + abs(int(piece)) - 1
            if plane < 0 or plane >= 12:
                raise ValueError(f"Invalid piece code: {piece}")
            board[plane, square // 8, square % 8] = 1.0
    board[12].fill_(float(row["side"]))
    return board


def load_dataset(path: pathlib.Path):
    boards, legal_masks, policy_targets, value_targets = [], [], [], []
    with path.open("r", encoding="utf-8") as stream:
        for line_no, line in enumerate(stream, 1):
            if not line.strip():
                continue
            row = json.loads(line)
            moves = [int(x) for x in row["moves"]]
            visits = [float(x) for x in row["policy"]]
            if not moves or len(moves) != len(visits):
                raise ValueError(f"Invalid legal-move policy on line {line_no}")
            if any(m < 0 or m >= 4096 for m in moves):
                raise ValueError(f"Invalid move index on line {line_no}")
            target_sum = sum(visits)
            if target_sum <= 0:
                raise ValueError(f"Empty policy target on line {line_no}")
            mask = torch.zeros(4096, dtype=torch.bool)
            target = torch.zeros(4096, dtype=torch.float32)
            for move, weight in zip(moves, visits):
                mask[move] = True
                target[move] = weight / target_sum
            result = float(row["value"])
            # C++ export labels are from the side-to-move perspective:
            # negative = loss, zero = draw, positive = win.
            value_class = 2 if result > 0.25 else (0 if result < -0.25 else 1)
            boards.append(encode_position(row))
            legal_masks.append(mask)
            policy_targets.append(target)
            value_targets.append(value_class)
    if not boards:
        raise ValueError("Dataset contains no training positions")
    return (torch.stack(boards), torch.stack(legal_masks),
            torch.stack(policy_targets), torch.tensor(value_targets, dtype=torch.long))


def save_checkpoint(path: pathlib.Path, model: ZeroResNet, optimizer, step: int):
    torch.save({
        "format": FORMAT,
        "channels": CHANNELS,
        "blocks": BLOCKS,
        "input_planes": INPUT_PLANES,
        "model": model.state_dict(),
        "optimizer": optimizer.state_dict(),
        "step": step,
    }, path)


def train(args):
    device = torch.device("cuda" if args.device == "auto" and torch.cuda.is_available()
                          else "cpu" if args.device == "auto" else args.device)
    boards, masks, policies, values = load_dataset(pathlib.Path(args.dataset))
    model = ZeroResNet().to(device)
    optimizer = torch.optim.AdamW(model.parameters(), lr=args.lr, weight_decay=1e-4)
    step = 0
    output = pathlib.Path(args.output)
    if output.exists() and not args.fresh:
        checkpoint = torch.load(output, map_location=device, weights_only=True)
        expected = (checkpoint.get("format") == FORMAT
                    and checkpoint.get("channels") == CHANNELS
                    and checkpoint.get("blocks") == BLOCKS)
        if not expected:
            raise ValueError("Checkpoint architecture mismatch; use --fresh for a new model")
        model.load_state_dict(checkpoint["model"])
        if "optimizer" in checkpoint:
            optimizer.load_state_dict(checkpoint["optimizer"])
        step = int(checkpoint.get("step", 0))
        print(f"Resumed {output} at optimizer step {step}")

    boards = boards.to(device)
    masks = masks.to(device)
    policies = policies.to(device)
    values = values.to(device)
    count = boards.shape[0]
    indices = list(range(count))
    for epoch in range(1, args.epochs + 1):
        random.shuffle(indices)
        model.train()
        policy_sum = value_sum = 0.0
        for start in range(0, count, args.batch_size):
            batch_ids = indices[start:start + args.batch_size]
            ids = torch.tensor(batch_ids, dtype=torch.long, device=device)
            logits, value_logits = model(boards.index_select(0, ids))
            legal = masks.index_select(0, ids)
            target = policies.index_select(0, ids)
            masked_logits = logits.masked_fill(~legal, -1e9)
            policy_loss = -(target * F.log_softmax(masked_logits, dim=1)).sum(dim=1).mean()
            value_loss = F.cross_entropy(value_logits, values.index_select(0, ids))
            loss = policy_loss + value_loss
            optimizer.zero_grad(set_to_none=True)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            optimizer.step()
            step += 1
            batch_n = len(batch_ids)
            policy_sum += float(policy_loss.detach()) * batch_n
            value_sum += float(value_loss.detach()) * batch_n
        save_checkpoint(output, model, optimizer, step)
        print(f"epoch {epoch}/{args.epochs} positions {count} "
              f"policy_loss {policy_sum/count:.6f} value_loss {value_sum/count:.6f} "
              f"steps {step} device {device} saved {output}")


def main():
    parser = argparse.ArgumentParser(description="Train Zero's small residual network")
    sub = parser.add_subparsers(dest="command", required=True)
    trainer = sub.add_parser("train", help="train from Zero self-play JSONL")
    trainer.add_argument("dataset", nargs="?", default="zero-selfplay.jsonl")
    trainer.add_argument("--output", default="zero-resnet.pth")
    trainer.add_argument("--epochs", type=int, default=5)
    trainer.add_argument("--batch-size", type=int, default=32)
    trainer.add_argument("--lr", type=float, default=0.001)
    trainer.add_argument("--device", choices=("auto", "cpu", "cuda"), default="auto")
    trainer.add_argument("--fresh", action="store_true",
                         help="ignore an existing checkpoint and initialize new weights")
    args = parser.parse_args()
    train(args)


if __name__ == "__main__":
    main()
