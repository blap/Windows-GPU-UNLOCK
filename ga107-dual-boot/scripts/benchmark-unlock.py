#!/usr/bin/env python3
"""Benchmark FP16/BF16/TF32 GEMM throughput for the gpu-unlock verification.

Uses dense 8192^3 cuBLAS GEMM with FP32 accumulation, which is the path the
unlock affects. INT8/FP8/FP32 and token decode are not expected to change.
"""

from __future__ import annotations

import argparse
import json
import statistics
import subprocess
import sys


def smi_snapshot() -> dict:
    fields = "name,driver_version,clocks.sm,power.draw,power.limit,temperature.gpu"
    try:
        out = subprocess.run(
            ["nvidia-smi", f"--query-gpu={fields}", "--format=csv,noheader"],
            capture_output=True, text=True, timeout=10, check=False,
        )
    except (OSError, subprocess.TimeoutExpired):
        return {}
    if out.returncode:
        return {}
    values = [part.strip() for part in out.stdout.strip().split(",")]
    keys = ["name", "driver", "clocks_sm", "power_draw", "power_limit", "temperature"]
    return dict(zip(keys, values))


def set_matmul_flags(torch) -> None:
    torch.backends.cuda.matmul.allow_tf32 = True
    for flag in (
        "allow_fp16_reduced_precision_reduction",
        "allow_bf16_reduced_precision_reduction",
    ):
        try:
            setattr(torch.backends.cuda.matmul, flag, False)
        except AttributeError:
            pass


def measure(torch, dtype, size: int, warmup: int, iters: int) -> dict:
    a = torch.randn(size, size, device="cuda", dtype=dtype)
    b = torch.randn(size, size, device="cuda", dtype=dtype)
    for _ in range(warmup):
        torch.mm(a, b)
    torch.cuda.synchronize()

    times = []
    for _ in range(iters):
        start = torch.cuda.Event(enable_timing=True)
        end = torch.cuda.Event(enable_timing=True)
        start.record()
        torch.mm(a, b)
        end.record()
        torch.cuda.synchronize()
        times.append(start.elapsed_time(end))

    median_ms = statistics.median(times)
    tflops = 2 * size ** 3 / (median_ms / 1000) / 1e12
    return {
        "dtype": str(dtype).replace("torch.", ""),
        "median_ms": median_ms,
        "min_ms": min(times),
        "max_ms": max(times),
        "median_tflops": tflops,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--size", type=int, default=8192)
    parser.add_argument("--iters", type=int, default=20)
    parser.add_argument("--warmup", type=int, default=5)
    parser.add_argument("--dtypes", default="fp16,bf16,tf32",
                        help="fp16,bf16,tf32 (fp32 com allow_tf32),fp32")
    parser.add_argument("--json", dest="json_out", default=None)
    parser.add_argument("--baseline", default=None,
                        help="JSON de uma execucao anterior para comparar")
    args = parser.parse_args()

    try:
        import torch
    except ImportError:
        print("torch nao instalado. Ex.: pip install torch --index-url "
              "https://download.pytorch.org/whl/cu130", file=sys.stderr)
        return 2

    if not torch.cuda.is_available():
        print("CUDA indisponivel: o driver NVIDIA nao esta carregado.", file=sys.stderr)
        return 2

    set_matmul_flags(torch)
    before = smi_snapshot()
    if before:
        print(f"GPU: {before.get('name')} | driver {before.get('driver')} | "
              f"{before.get('power_draw')} / {before.get('power_limit')}")
    print(f"torch {torch.__version__} | CUDA {torch.version.cuda} | "
          f"matmul {args.size}^3 | {args.iters} iteracoes")

    wanted = [d.strip().lower() for d in args.dtypes.split(",") if d.strip()]
    mapping = {
        "fp16": (torch.float16, "FP16"),
        "bf16": (torch.bfloat16, "BF16"),
        "tf32": (torch.float32, "TF32"),
        "fp32": (torch.float32, "FP32"),
    }

    results = {}
    for name in wanted:
        if name not in mapping:
            print(f"dtype desconhecido: {name}", file=sys.stderr)
            return 2
        dtype, label = mapping[name]
        if name == "fp32":
            torch.backends.cuda.matmul.allow_tf32 = False
        try:
            row = measure(torch, dtype, args.size, args.warmup, args.iters)
        except RuntimeError as error:
            print(f"{label}: falhou ({error})", file=sys.stderr)
            return 1
        finally:
            if name == "fp32":
                torch.backends.cuda.matmul.allow_tf32 = True
        row["label"] = label
        results[name] = row
        print(f"{label:5s} {row['median_tflops']:8.2f} TFLOPS  "
              f"(mediana {row['median_ms']:7.2f} ms, min {row['min_ms']:7.2f}, "
              f"max {row['max_ms']:7.2f})")

    baseline = None
    if args.baseline:
        try:
            with open(args.baseline, encoding="utf-8") as handle:
                baseline = json.load(handle)
        except (OSError, ValueError) as error:
            print(f"baseline invalido: {error}", file=sys.stderr)
        else:
            print("\ncomparacao com o baseline:")
            for name, row in results.items():
                old = baseline.get("results", {}).get(name, {}).get("median_tflops")
                if old:
                    delta = (row["median_tflops"] / old - 1) * 100
                    print(f"  {row['label']:5s} {old:8.2f} -> "
                          f"{row['median_tflops']:8.2f} TFLOPS  ({delta:+.1f}%)")

    after = smi_snapshot()
    if after and after != before:
        print(f"\napos: {after.get('clocks_sm')} | {after.get('power_draw')} | "
              f"{after.get('temperature')} C")

    if args.json_out:
        payload = {
            "gpu": before,
            "gpu_after": after,
            "torch": torch.__version__,
            "cuda": torch.version.cuda,
            "size": args.size,
            "iters": args.iters,
            "warmup": args.warmup,
            "results": results,
        }
        with open(args.json_out, "w", encoding="utf-8") as handle:
            json.dump(payload, handle, indent=2)
        print(f"json: {args.json_out}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
