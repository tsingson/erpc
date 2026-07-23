# Go/Python Binary Interop (Phase 1)

This folder validates cross-language binary interoperability for one shared IDL.

## What it verifies

1. Generate Python shim and Go shim from the same IDL.
2. Python serializes a struct to `py.bin`, Go deserializes and validates values.
3. Go serializes the same struct to `go.bin`, Python deserializes and validates values.
4. Assert `py.bin == go.bin` byte-for-byte.

## Run

```bash
python3 test/go_python_interop/verify_interop.py --erpcgen /path/to/erpcgen
```

Notes:

- Requires Go toolchain in PATH.
- Uses `erpc_python` runtime from this repository.
- Uses `test/go_python_interop/interop.erpc` by default.
