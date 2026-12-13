#!/usr/bin/env python3
"""Generate a C++ byte-array translation unit from an uncompressed ONNX model."""
import sys
from pathlib import Path

def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: embed_leela.py input.onnx output.cpp")
    source = Path(sys.argv[1])
    output = Path(sys.argv[2])
    data = source.read_bytes()
    if not data:
        raise SystemExit(f"empty model: {source}")
    with output.open("w", encoding="ascii", newline="\n") as f:
        f.write('extern "C" { extern const unsigned char leela_blob[]; extern const unsigned long long leela_blob_size; }\n')
        f.write(f"const unsigned long long leela_blob_size = {len(data)}ULL;\n")
        f.write('extern "C" const unsigned char leela_blob[] =\n')
        for start in range(0, len(data), 64):
            f.write('"')
            f.write("".join(f"\\\\{byte:03o}" for byte in data[start:start + 64]))
            f.write('"\n')
        f.write(";\n")
    print(f"Embedded source generated: {output} ({len(data):,} model bytes)")

if __name__ == "__main__":
    main()
