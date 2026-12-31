"""Compare scalar and array operations in custom floating-point formats."""

import sys
import timeit
from pathlib import Path
from statistics import median

import arpfloat
import matplotlib.pyplot as plt
import numpy as np
import verifloat
from matplotlib.ticker import EngFormatter, LogLocator, NullFormatter

from apytypes import APyFloat, APyFloatArray

sys.path.append(str(Path(__file__).resolve().parents[1] / "docs" / "_plots"))
from plot_theme import THEMES

FORMATS = [(4, 5), (10, 33), (13, 56)]
LIBRARIES = ("APyTypes", "arpfloat", "VeriFloat")


def measure(library, exp_bits, man_bits, operations, namespace, setup="pass"):
    timings = dict.fromkeys(operations, np.nan)
    for name, stmt in operations.items():
        try:
            timer = timeit.Timer(stmt, setup, globals=namespace)
            count, _ = timer.autorange()
            seconds = median(timer.repeat(repeat=3, number=count)) / count
        except Exception as exc:
            print(f"{library} E{exp_bits}M{man_bits} {name}: Error ({exc})")
            continue
        timings[name] = seconds
        print(f"{library} E{exp_bits}M{man_bits} {name}: {seconds:.3g} s")
    return timings


def benchmark_scalars(exp_bits, man_bits):
    # arpfloat counts the implicit leading bit in its precision.
    namespace = {
        "APyFloat": APyFloat,
        "exp_bits": exp_bits,
        "man_bits": man_bits,
        "fmt": verifloat.FPFormat(exp_bits, man_bits),
        "fp64": arpfloat.fp64,
        "sem": arpfloat.Semantics(exp_bits, man_bits + 1, "NearestTiesToEven"),
    }
    # Time each library's native calls without adding a Python wrapper.
    libraries = {
        "APyTypes": (
            "APyFloat.from_float({}, exp_bits, man_bits)",
            "abs(b)",
            "float(a)",
        ),
        "VeriFloat": ("fmt({})", "abs(b)", "float(a)"),
        "arpfloat": ("fp64({}).cast(sem)", "b.abs()", "a.to_float64()"),
    }
    results = {}
    for library, (create, absolute, to_float) in libraries.items():
        setup = f"a = {create.format(0.37)}; b = {create.format(-1.54)}"
        operations = {
            "From float": create.format(0.37),
            "Addition": "a + b",
            "Subtraction": "a - b",
            "Multiplication": "a * b",
            "Division": "a / b",
            "Absolute value": absolute,
            "Negation": "-a",
            "To float": to_float,
        }
        results[library] = measure(
            library, exp_bits, man_bits, operations, namespace, setup
        )
    return results


def benchmark_arrays(exp_bits, man_bits):
    # Use identical inputs for every library and format, with nonzero divisors.
    rng = np.random.default_rng(42)
    x = rng.uniform(-1, 1, (200, 200))
    y = rng.uniform(0.5, 1.5, (200, 200))
    operations = {
        "From NumPy": "APyFloatArray.from_float(x, exp_bits, man_bits)",
        "Addition": "a + b",
        "Subtraction": "a - b",
        "Elementwise multiplication": "a * b",
        "Elementwise division": "a / b",
        "Scalar addition": "a + s",
        "Scalar multiplication": "a * s",
        "Scalar division": "a / s",
        "Absolute value": "abs(a)",
        "Negation": "-a",
        "Vector sum": "u.sum()",
        "Vector dot product": "u @ v",
        "Matrix multiplication": "a @ b",
        "To NumPy": "a.to_numpy()",
    }
    a = APyFloatArray.from_float(x, exp_bits, man_bits)
    b = APyFloatArray.from_float(y, exp_bits, man_bits)
    namespace = {
        "APyFloatArray": APyFloatArray,
        "exp_bits": exp_bits,
        "man_bits": man_bits,
        "x": x,
        "a": a,
        "b": b,
        "s": APyFloat.from_float(-0.375, exp_bits, man_bits),
        "u": a[0],
        "v": b[0],
    }
    # Reserve the same bar positions even for libraries without native arrays.
    results = {library: dict.fromkeys(operations, np.nan) for library in LIBRARIES}
    results["APyTypes"] = measure("APyTypes", exp_bits, man_bits, operations, namespace)

    # arpfloat has no native arrays. VeriFloat stores array elements in 64 bits.
    if 1 + exp_bits + man_bits <= 64:
        fmt = verifloat.FPFormat(exp_bits, man_bits)
        a, b = fmt.array(x), fmt.array(y)
        namespace = {
            "fmt": fmt,
            "x": x,
            "a": a,
            "b": b,
            "s": fmt(-0.375),
            "u": a[0],
            "v": b[0],
            "matmul": verifloat.matmul,
            # Match APyTypes: round each product before adding it in index order.
            "acc": verifloat.Accumulator(fmt, order="sequential", product=fmt),
        }
        operations.update(
            {
                "From NumPy": "fmt.array(x)",
                "Vector sum": "u.sum(acc=acc)",
                "Vector dot product": "matmul(u, v, acc=acc)",
                "Matrix multiplication": "matmul(a, b, acc=acc)",
            }
        )
        results["VeriFloat"] = measure(
            "VeriFloat", exp_bits, man_bits, operations, namespace
        )
    return results


def plot(results, theme, *, relative, arrays=False):
    colors = {"APyTypes": theme.blue, "arpfloat": theme.red, "VeriFloat": theme.green}
    fig, axes = plt.subplots(
        1,
        len(results),
        sharey=True,
        figsize=(3.5 * len(results), 6),
        layout="constrained",
        squeeze=False,
    )
    for ax, ((exp_bits, man_bits), timings) in zip(
        axes[0], results.items(), strict=True
    ):
        baseline = timings["APyTypes"]
        scale = np.array(list(baseline.values())) if relative else 1
        x = np.arange(len(baseline))
        ax.set_title(f"{1 + exp_bits + man_bits}-bit (E{exp_bits}M{man_bits})")
        ax.set_yscale("log")
        if relative or not arrays:
            ax.yaxis.set_major_locator(LogLocator(subs=(1, 2, 5)))
        ax.yaxis.set_major_formatter("{x:g}" if relative else EngFormatter(unit="s"))
        ax.yaxis.set_minor_formatter(NullFormatter())
        ax.grid(axis="y")
        bars = sorted(timings, key=str.casefold)
        if relative:
            bars.remove("APyTypes")
            ax.axhline(1, color=theme.blue, lw=2, label="APyTypes")
        width = 0.8 / len(bars)
        bottom = 1 if relative else 0
        for i, library in enumerate(bars):
            values = np.array([timings[library][op] for op in baseline]) / scale
            offset = (i - (len(bars) - 1) / 2) * width
            ax.bar(
                x + offset,
                values - bottom,
                width,
                bottom=bottom,
                color=colors[library],
                label=library,
            )
        ax.set_xticks(x, baseline.keys(), rotation=90)
        ax.set_xlim(-0.5, len(x) - 0.5)
        ax.margins(y=0.1)
    fig.legend(
        *axes[0, 0].get_legend_handles_labels(),
        loc="outside upper center",
        ncols=3,
        frameon=False,
    )
    fig.supylabel("Time relative to APyTypes" if relative else "Time per operation")
    kind = "_array" if arrays else ""
    suffix = "_relative" if relative else ""
    theme.save(fig, f"comparison_float{kind}{suffix}")


if __name__ == "__main__":
    for arrays, benchmark in [(False, benchmark_scalars), (True, benchmark_arrays)]:
        results = {fmt: benchmark(*fmt) for fmt in FORMATS}
        for theme in THEMES:
            with theme.style():
                plot(results, theme, relative=False, arrays=arrays)
                plot(results, theme, relative=True, arrays=arrays)
