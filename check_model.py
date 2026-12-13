#!/usr/bin/env python3
"""Inspect a Leela Chess Zero ONNX model and smoke-test it with OpenCV DNN.

Usage:
    pip install onnx opencv-python numpy
    python check_model.py [model.onnx]

This checks ONNX graph validity, input/output metadata, operator inventory,
OpenCV model loading, and one dummy forward pass. It does not validate the
chess-specific 112-plane encoder or the 1,858-move policy mapping.
"""

from __future__ import annotations

import argparse
from collections import Counter
from pathlib import Path
import sys

import cv2
import numpy as np
import onnx
from onnx import TensorProto


EXPECTED_INPUT_TAIL = (112, 8, 8)
EXPECTED_POLICY = (1858,)
EXPECTED_WDL = (3,)
EXPECTED_MLH = (1,)


def section(title: str) -> None:
    print(f"\n{'=' * 15} {title} {'=' * 15}")


def tensor_shape(value_info) -> tuple:
    """Return concrete dimensions and symbolic names from ONNX metadata."""
    dims = []
    for dim in value_info.type.tensor_type.shape.dim:
        if dim.HasField("dim_value"):
            dims.append(dim.dim_value)
        elif dim.HasField("dim_param"):
            dims.append(dim.dim_param)
        else:
            dims.append("?")
    return tuple(dims)


def tensor_dtype(value_info) -> str:
    return TensorProto.DataType.Name(value_info.type.tensor_type.elem_type)


def shape_matches(actual: tuple, expected_tail: tuple) -> bool:
    """Accept a symbolic/dynamic batch dimension, but require fixed tail dims."""
    return len(actual) == len(expected_tail) + 1 and actual[1:] == expected_tail


def finite_stats(name: str, array: np.ndarray) -> None:
    print(f"\n{name}")
    print("  shape: ", array.shape)
    print("  dtype: ", array.dtype)
    print("  finite:", bool(np.isfinite(array).all()))
    if array.size:
        print("  min:   ", float(np.min(array)))
        print("  max:   ", float(np.max(array)))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", nargs="?", default="model.onnx",
                        help="ONNX model path (default: model.onnx)")
    args = parser.parse_args()
    model_path = Path(args.model)

    print("StockZero Leela ONNX Model Inspector")
    print("Model:", model_path)

    if not model_path.is_file():
        print(f"[FAIL] Model file not found: {model_path}")
        return 1

    # 1. ONNX graph validation and shape inference.
    section("ONNX GRAPH")
    try:
        model = onnx.load(str(model_path))
        onnx.checker.check_model(model)
        print("[PASS] ONNX graph is valid.")
    except Exception as exc:
        print("[FAIL] ONNX validation:", exc)
        return 1

    try:
        model = onnx.shape_inference.infer_shapes(model)
        print("[PASS] Shape inference completed.")
    except Exception as exc:
        print("[WARN] Shape inference could not complete:", exc)

    graph = model.graph
    initializer_names = {initializer.name for initializer in graph.initializer}
    inputs = [item for item in graph.input if item.name not in initializer_names]

    # 2. Input metadata.
    section("INPUT TENSORS")
    input_ok = len(inputs) == 1

    for item in inputs:
        shape = tensor_shape(item)
        dtype = tensor_dtype(item)
        print("Name: ", item.name)
        print("Shape:", shape)
        print("Type: ", dtype)

        shape_ok = shape_matches(shape, EXPECTED_INPUT_TAIL)
        dtype_ok = dtype == "FLOAT"
        print("[PASS]" if shape_ok else "[FAIL]",
              "112x8x8 input tail (dynamic batch is allowed)" if shape_ok
              else "Expected [batch, 112, 8, 8].")
        print("[PASS]" if dtype_ok else "[FAIL]",
              "float32 input" if dtype_ok else "Expected FLOAT / float32.")
        input_ok = input_ok and shape_ok and dtype_ok

    if len(inputs) != 1:
        print(f"[FAIL] Expected exactly one runtime input; found {len(inputs)}.")
        input_ok = False

    # 3. Output metadata.
    section("OUTPUT TENSORS")
    output_by_name = {}
    for item in graph.output:
        shape = tensor_shape(item)
        dtype = tensor_dtype(item)
        output_by_name[item.name] = (shape, dtype)
        print(f"Name:  {item.name}")
        print(f"Shape: {shape}")
        print(f"Type:  {dtype}")

    expected_outputs = {
        "/output/policy": EXPECTED_POLICY,
        "/output/wdl": EXPECTED_WDL,
        "/output/mlh": EXPECTED_MLH,
    }
    metadata_ok = True
    for name, expected_tail in expected_outputs.items():
        actual = output_by_name.get(name)
        ok = actual is not None and shape_matches(actual[0], expected_tail)
        print("[PASS]" if ok else "[WARN]",
              f"{name} shape matches [batch, {', '.join(map(str, expected_tail))}]"
              if ok else f"{name} missing or has unexpected shape.")
        if name in ("/output/policy", "/output/wdl"):
            metadata_ok = metadata_ok and ok

    # 4. Operator inventory.
    section("OPERATOR INVENTORY")
    operators = Counter((node.domain or "ai.onnx", node.op_type)
                        for node in graph.node)
    for (domain, op_type), count in sorted(operators.items()):
        print(f"{domain}::{op_type}: {count}")
    print("\nTotal graph nodes:", len(graph.node))
    print("Unique operators:", len(operators))
    print("Note: inventory is informational; successful OpenCV inference is the compatibility smoke test.")

    # 5. OpenCV DNN load.
    section("OPENCV DNN")
    try:
        net = cv2.dnn.readNetFromONNX(str(model_path))
        print("[PASS] OpenCV loaded the model.")
    except Exception as exc:
        print("[FAIL] OpenCV could not load model:")
        print(exc)
        return 1

    # 6. Dummy forward pass.
    section("TEST INFERENCE")
    board_tensor = np.zeros((1, 112, 8, 8), dtype=np.float32)
    board_tensor[0, 111, :, :] = 1.0

    try:
        input_name = inputs[0].name
        net.setInput(board_tensor, input_name)

        output_names = list(net.getUnconnectedOutLayersNames())
        output_values = net.forward(output_names)
        runtime_outputs = dict(zip(output_names, output_values))

        runtime_ok = True
        for name, expected_tail in expected_outputs.items():
            if name not in runtime_outputs:
                print(f"[WARN] Runtime output {name} not returned.")
                if name in ("/output/policy", "/output/wdl"):
                    runtime_ok = False
                continue

            array = np.asarray(runtime_outputs[name])
            finite_stats(name, array)
            expected_shape = (1,) + expected_tail
            shape_ok = array.shape == expected_shape
            finite_ok = bool(np.isfinite(array).all())
            print("[PASS]" if shape_ok else "[FAIL]",
                  f"expected runtime shape {expected_shape}" if shape_ok
                  else f"expected {expected_shape}, got {array.shape}")
            print("[PASS]" if finite_ok else "[FAIL]",
                  "all output values are finite" if finite_ok
                  else "output contains NaN or infinity")

            if name in ("/output/policy", "/output/wdl"):
                runtime_ok = runtime_ok and shape_ok and finite_ok

            if name == "/output/wdl" and shape_ok and finite_ok:
                wdl = array.reshape(-1)
                if np.all((wdl >= 0.0) & (wdl <= 1.0)):
                    print("[INFO] WDL values are within [0, 1].")
                    if np.isclose(float(wdl.sum()), 1.0, atol=0.02):
                        print("[INFO] WDL values appear normalized.")
                    else:
                        print("[INFO] WDL values do not sum to 1; confirm whether this head emits logits.")
                else:
                    print("[INFO] WDL values look like logits or unbounded scores.")

        print("\n[PASS] OpenCV forward pass completed." if runtime_ok
              else "\n[FAIL] One or more required outputs failed runtime checks.")

    except Exception as exc:
        print("[FAIL] OpenCV inference failed:")
        print(exc)
        return 1

    # 7. Summary.
    section("SUMMARY")
    checks = {
        "ONNX graph": True,
        "Input metadata": input_ok,
        "Policy/WDL output metadata": metadata_ok,
        "OpenCV load and forward": runtime_ok,
    }
    for label, passed in checks.items():
        print(f"[{'PASS' if passed else 'FAIL'}] {label}")

    print("\nA successful dummy pass does not verify chess-plane encoding,")
    print("WDL perspective/semantics, or the canonical 1,858-move mapping.")

    return 0 if all(checks.values()) else 2


if __name__ == "__main__":
    sys.exit(main())
