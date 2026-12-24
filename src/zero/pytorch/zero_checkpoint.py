#!/usr/bin/env python3
"""Serialize Zero's own ResNet checkpoint as gzip-compressed Protocol Buffers."""
from __future__ import annotations

import argparse
import gzip
import math
import pathlib

import torch
from google.protobuf import descriptor_pb2, descriptor_pool, message_factory

from zero_resnet import BLOCKS, CHANNELS, FORMAT, INPUT_PLANES, ZeroResNet

def _checkpoint_class():
    file_desc = descriptor_pb2.FileDescriptorProto()
    file_desc.name = "zero_checkpoint.proto"
    file_desc.package = "zero.checkpoint"
    file_desc.syntax = "proto3"

    tensor = file_desc.message_type.add()
    tensor.name = "Tensor"
    fields = [
        ("name", 1, descriptor_pb2.FieldDescriptorProto.TYPE_STRING, False, None),
        ("dtype", 2, descriptor_pb2.FieldDescriptorProto.TYPE_STRING, False, None),
        ("shape", 3, descriptor_pb2.FieldDescriptorProto.TYPE_UINT32, True, None),
        ("raw_data", 4, descriptor_pb2.FieldDescriptorProto.TYPE_BYTES, False, None),
    ]
    for name, number, field_type, repeated, _ in fields:
        field = tensor.field.add()
        field.name, field.number, field.type = name, number, field_type
        field.label = (descriptor_pb2.FieldDescriptorProto.LABEL_REPEATED if repeated
                       else descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL)

    checkpoint = file_desc.message_type.add()
    checkpoint.name = "Checkpoint"
    specs = [
        ("format_version", 1, descriptor_pb2.FieldDescriptorProto.TYPE_UINT32, False, None),
        ("architecture", 2, descriptor_pb2.FieldDescriptorProto.TYPE_STRING, False, None),
        ("channels", 3, descriptor_pb2.FieldDescriptorProto.TYPE_UINT32, False, None),
        ("residual_blocks", 4, descriptor_pb2.FieldDescriptorProto.TYPE_UINT32, False, None),
        ("input_planes", 5, descriptor_pb2.FieldDescriptorProto.TYPE_UINT32, False, None),
        ("training_step", 6, descriptor_pb2.FieldDescriptorProto.TYPE_UINT64, False, None),
        ("tensors", 7, descriptor_pb2.FieldDescriptorProto.TYPE_MESSAGE, True,
         ".zero.checkpoint.Tensor"),
    ]
    for name, number, field_type, repeated, type_name in specs:
        field = checkpoint.field.add()
        field.name, field.number, field.type = name, number, field_type
        field.label = (descriptor_pb2.FieldDescriptorProto.LABEL_REPEATED if repeated
                       else descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL)
        if type_name:
            field.type_name = type_name

    pool = descriptor_pool.DescriptorPool()
    pool.Add(file_desc)
    return message_factory.GetMessageClass(
        pool.FindMessageTypeByName("zero.checkpoint.Checkpoint"))

CheckpointMessage = _checkpoint_class()

TORCH_DTYPES = {
    "torch.float32": ("float32", torch.float32),
    "torch.float64": ("float64", torch.float64),
    "torch.float16": ("float16", torch.float16),
    "torch.int64": ("int64", torch.int64),
    "torch.int32": ("int32", torch.int32),
    "torch.bool": ("bool", torch.bool),
}
PROTO_DTYPES = {name: dtype for name, dtype in TORCH_DTYPES.values()}

def _load_pth(path: pathlib.Path):
    data = torch.load(path, map_location="cpu", weights_only=True)
    if data.get("format") != FORMAT:
        raise ValueError("Not a supported Zero ResNet .pth checkpoint")
    if (data.get("channels"), data.get("blocks"), data.get("input_planes")) != (
            CHANNELS, BLOCKS, INPUT_PLANES):
        raise ValueError("Checkpoint architecture does not match this exporter")
    return data

def export_pb(args):
    source = pathlib.Path(args.input)
    target = pathlib.Path(args.output)
    data = _load_pth(source)
    message = CheckpointMessage()
    message.format_version = 1
    message.architecture = FORMAT
    message.channels = CHANNELS
    message.residual_blocks = BLOCKS
    message.input_planes = INPUT_PLANES
    message.training_step = int(data.get("step", 0))

    for name, tensor in sorted(data["model"].items()):
        dtype_key = str(tensor.dtype)
        if dtype_key not in TORCH_DTYPES:
            raise TypeError(f"Unsupported tensor dtype for {name}: {dtype_key}")
        dtype_name, _ = TORCH_DTYPES[dtype_key]
        tensor = tensor.detach().cpu().contiguous()
        entry = message.tensors.add()
        entry.name = name
        entry.dtype = dtype_name
        entry.shape.extend(list(tensor.shape))
        entry.raw_data = tensor.numpy().tobytes(order="C")

    compressed = gzip.compress(message.SerializeToString(deterministic=True), mtime=0)
    target.write_bytes(compressed)
    print(f"Exported {len(message.tensors)} tensors, step {message.training_step}: {target}")

def import_pb(args):
    source = pathlib.Path(args.input)
    target = pathlib.Path(args.output)
    message = CheckpointMessage()
    message.ParseFromString(gzip.decompress(source.read_bytes()))
    if (message.format_version != 1 or message.architecture != FORMAT
            or message.channels != CHANNELS
            or message.residual_blocks != BLOCKS
            or message.input_planes != INPUT_PLANES):
        raise ValueError("Unsupported or incompatible Zero protobuf checkpoint")

    model = ZeroResNet()
    expected = model.state_dict()
    restored = {}
    for entry in message.tensors:
        if entry.name not in expected:
            raise ValueError(f"Unexpected tensor in checkpoint: {entry.name}")
        if entry.name in restored:
            raise ValueError(f"Duplicate tensor in checkpoint: {entry.name}")
        if entry.dtype not in PROTO_DTYPES:
            raise ValueError(f"Unsupported tensor dtype: {entry.dtype}")
        dtype = PROTO_DTYPES[entry.dtype]
        count = math.prod(entry.shape)
        item_size = torch.empty((), dtype=dtype).element_size()
        if len(entry.raw_data) != count * item_size:
            raise ValueError(f"Tensor byte-size mismatch: {entry.name}")
        restored[entry.name] = torch.frombuffer(
            bytearray(entry.raw_data), dtype=dtype).clone().reshape(tuple(entry.shape))

    if set(restored) != set(expected):
        missing = sorted(set(expected) - set(restored))
        raise ValueError(f"Checkpoint is missing tensors: {missing}")
    model.load_state_dict(restored, strict=True)
    torch.save({
        "format": FORMAT,
        "channels": CHANNELS,
        "blocks": BLOCKS,
        "input_planes": INPUT_PLANES,
        "model": model.state_dict(),
        "step": int(message.training_step),
    }, target)
    print(f"Imported {len(restored)} tensors, step {message.training_step}: {target}")

def main():
    parser = argparse.ArgumentParser(description="Zero ResNet protobuf/gzip checkpoint tools")
    sub = parser.add_subparsers(dest="command", required=True)
    export_parser = sub.add_parser("export", help="convert .pth to .pb.gz")
    export_parser.add_argument("input")
    export_parser.add_argument("--output", default="zero-resnet.pb.gz")
    export_parser.set_defaults(func=export_pb)
    import_parser = sub.add_parser("import", help="convert .pb.gz to inference .pth")
    import_parser.add_argument("input")
    import_parser.add_argument("--output", default="zero-resnet-imported.pth")
    import_parser.set_defaults(func=import_pb)
    args = parser.parse_args()
    args.func(args)

if __name__ == "__main__":
    main()
