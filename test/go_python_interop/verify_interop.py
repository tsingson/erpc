#!/usr/bin/env python3

import argparse
import importlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def run(cmd, cwd=None):
    proc = subprocess.run(cmd, cwd=cwd, text=True, capture_output=True)
    if proc.returncode != 0:
        raise RuntimeError(
            "Command failed: {}\nstdout:\n{}\nstderr:\n{}".format(" ".join(cmd), proc.stdout, proc.stderr)
        )
    return proc.stdout


def expected_dict():
    return {
        "id": 42,
        "color": 2,
        "nested": {
            "x": -7,
            "name": "hello",
            "blob": [1, 2, 3, 4],
            "nums": [10, 20, 30],
        },
        "values": [-1, 2, -3],
        "payload": [170, 187, 204],
        "tag": "phase1",
        "ok": True,
        "ratio": 1.25,
        "score": 3.5,
        "fixed": [7, 8, 9],
    }


def to_py_dict(pkt):
    return {
        "id": int(pkt.id),
        "color": int(pkt.color),
        "nested": {
            "x": int(pkt.nested.x),
            "name": str(pkt.nested.name),
            "blob": list(pkt.nested.blob),
            "nums": [int(v) for v in pkt.nested.nums],
        },
        "values": [int(v) for v in pkt.values],
        "payload": list(pkt.payload),
        "tag": str(pkt.tag),
        "ok": bool(pkt.ok),
        "ratio": float(pkt.ratio),
        "score": float(pkt.score),
        "fixed": [int(v) for v in pkt.fixed],
    }


def create_py_packet(common):
    nested = common.Nested(
        x=-7,
        name="hello",
        blob=bytes([1, 2, 3, 4]),
        nums=[10, 20, 30],
    )

    pkt = common.Packet(
        id=42,
        color=common.Color.GREEN,
        nested=nested,
        values=[-1, 2, -3],
        payload=bytes([170, 187, 204]),
        tag="phase1",
        ok=True,
        ratio=1.25,
        score=3.5,
        fixed=[7, 8, 9],
    )
    return pkt


def write_go_helpers(workdir):
    go_mod = "module interoptest\n\ngo 1.21\n"
    (workdir / "go.mod").write_text(go_mod)

    go_encode = '''package main

import (
    "os"

    interop "interoptest/interop_go"
)

func main() {
    if len(os.Args) != 2 {
        panic("usage: go run go_encode.go <output.bin>")
    }

    pkt := interop.Packet{
        Id:    42,
        Color: interop.GREEN,
        Nested: interop.Nested{
            X:    -7,
            Name: "hello",
            Blob: []byte{1, 2, 3, 4},
            Nums: []uint16{10, 20, 30},
        },
        Values:  []int16{-1, 2, -3},
        Payload: []byte{170, 187, 204},
        Tag:     "phase1",
        Ok:      true,
        Ratio:   1.25,
        Score:   3.5,
        Fixed:   [3]uint32{7, 8, 9},
    }

    codec := interop.NewBinCodec()
    if err := pkt.Encode(codec); err != nil {
        panic(err)
    }
    if err := os.WriteFile(os.Args[1], codec.Bytes(), 0644); err != nil {
        panic(err)
    }
}
'''

    go_decode = '''package main

import (
    "encoding/json"
    "fmt"
    "os"

    interop "interoptest/interop_go"
)

func toInts(b []byte) []int {
    out := make([]int, len(b))
    for i, v := range b {
        out[i] = int(v)
    }
    return out
}

func main() {
    if len(os.Args) != 2 {
        panic("usage: go run go_decode.go <input.bin>")
    }

    raw, err := os.ReadFile(os.Args[1])
    if err != nil {
        panic(err)
    }

    codec := interop.NewBinCodec()
    codec.SetBytes(raw)

    var pkt interop.Packet
    if err := pkt.Decode(codec); err != nil {
        panic(err)
    }

    view := map[string]any{
        "id":    pkt.Id,
        "color": int(pkt.Color),
        "nested": map[string]any{
            "x":    pkt.Nested.X,
            "name": pkt.Nested.Name,
            "blob": toInts(pkt.Nested.Blob),
            "nums": pkt.Nested.Nums,
        },
        "values":  pkt.Values,
        "payload": toInts(pkt.Payload),
        "tag":     pkt.Tag,
        "ok":      pkt.Ok,
        "ratio":   pkt.Ratio,
        "score":   pkt.Score,
        "fixed":   pkt.Fixed,
    }

    enc := json.NewEncoder(os.Stdout)
    enc.SetEscapeHTML(false)
    if err := enc.Encode(view); err != nil {
        panic(err)
    }
    fmt.Print("")
}
'''

    (workdir / "go_encode.go").write_text(go_encode)
    (workdir / "go_decode.go").write_text(go_decode)


def normalize_go_json(d):
    d["id"] = int(d["id"])
    d["color"] = int(d["color"])
    d["nested"]["x"] = int(d["nested"]["x"])
    d["nested"]["nums"] = [int(v) for v in d["nested"]["nums"]]
    d["values"] = [int(v) for v in d["values"]]
    d["payload"] = [int(v) for v in d["payload"]]
    d["fixed"] = [int(v) for v in d["fixed"]]
    d["ratio"] = float(d["ratio"])
    d["score"] = float(d["score"])
    return d


def assert_close(actual, expected):
    for key in ("ratio", "score"):
        if abs(actual[key] - expected[key]) > 1e-6:
            raise AssertionError("float field mismatch for {}: {} vs {}".format(key, actual[key], expected[key]))

    act = dict(actual)
    exp = dict(expected)
    act.pop("ratio")
    act.pop("score")
    exp.pop("ratio")
    exp.pop("score")
    if act != exp:
        raise AssertionError("value mismatch:\nactual={}\nexpected={}".format(act, exp))


def main():
    parser = argparse.ArgumentParser(description="Verify Python/Go binary interop for one IDL")
    parser.add_argument("--erpcgen", required=True, help="Path to erpcgen executable")
    parser.add_argument("--idl", default=str(Path(__file__).with_name("interop.erpc")), help="IDL file path")
    args = parser.parse_args()

    if shutil.which("go") is None:
        raise RuntimeError("Go toolchain not found in PATH")

    erpcgen = Path(args.erpcgen).resolve()
    if not erpcgen.exists():
        raise RuntimeError("erpcgen not found: {}".format(erpcgen))

    idl = Path(args.idl).resolve()
    if not idl.exists():
        raise RuntimeError("IDL not found: {}".format(idl))

    repo_root = Path(__file__).resolve().parents[2]
    sys.path.insert(0, str(repo_root / "erpc_python"))
    import erpc.basic_codec  # pylint: disable=import-error

    expected = expected_dict()

    with tempfile.TemporaryDirectory(prefix="erpc_go_py_interop_") as td:
        workdir = Path(td)
        out_dir = workdir / "out"
        out_dir.mkdir(parents=True, exist_ok=True)

        run([str(erpcgen), "-g", "py", "-o", str(out_dir), str(idl)])
        run([str(erpcgen), "-g", "go", "-o", str(out_dir), str(idl)])

        sys.path.insert(0, str(out_dir))
        common = importlib.import_module("interop.common")

        py_bin = workdir / "py.bin"
        go_bin = workdir / "go.bin"

        py_codec = erpc.basic_codec.BasicCodec()
        pkt = create_py_packet(common)
        pkt._write(py_codec)
        py_bin.write_bytes(bytes(py_codec.buffer))

        write_go_helpers(out_dir)

        run(["go", "run", "go_encode.go", str(go_bin)], cwd=str(out_dir))

        go_view_raw = run(["go", "run", "go_decode.go", str(py_bin)], cwd=str(out_dir))
        go_view = normalize_go_json(json.loads(go_view_raw))
        assert_close(go_view, expected)

        py_codec2 = erpc.basic_codec.BasicCodec()
        py_codec2.buffer = bytearray(go_bin.read_bytes())
        pkt2 = common.Packet()._read(py_codec2)
        py_view = to_py_dict(pkt2)
        assert_close(py_view, expected)

        if py_bin.read_bytes() != go_bin.read_bytes():
            raise AssertionError("py.bin and go.bin differ; codecs are not byte-compatible")

        print("PASS: Python<->Go binary interop verified")
        print("PASS: py.bin == go.bin")


if __name__ == "__main__":
    main()
