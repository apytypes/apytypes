"""Compare scalar and array operations in custom floating-point formats."""

import sys
import timeit
from pathlib import Path
from statistics import median

import arpfloat
import numpy as np
import verifloat
from mpf import floats as mpf
from mpf.rationals import Rational

from apytypes import APyFloat, APyFloatArray

sys.path.append(str(Path(__file__).resolve().parents[1] / "docs" / "_plots"))
from comparison_plot import plot_timings
from plot_theme import THEMES

FORMATS = [(4, 5), (10, 33), (13, 56)]
LIBRARIES = ("APyTypes", "arpfloat", "PyMPF", "VeriFloat")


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
    # arpfloat and PyMPF count the implicit leading bit in their precision.
    precision = man_bits + 1
    namespace = {
        "APyFloat": APyFloat,
        "exp_bits": exp_bits,
        "man_bits": man_bits,
        "fmt": verifloat.FPFormat(exp_bits, man_bits),
        "fp64": arpfloat.fp64,
        "sem": arpfloat.Semantics(exp_bits, precision, "NearestTiesToEven"),
        "mpf": mpf,
        "precision": precision,
        "rne": mpf.RM_RNE,
        "Rational": Rational,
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

    # PyMPF's fp_from_float casts another MPF, not a Python float.
    # from_rational sets the value in place, so allocate a fresh MPF each time.
    create = "mpf.MPF(exp_bits, precision)"
    convert = "from_rational(rne, Rational(*({}).as_integer_ratio()))"
    setup = (
        f"a = {create}; a.{convert.format(0.37)}; "
        f"b = {create}; b.{convert.format(-1.54)}"
    )
    operations = {
        "From float": f"{create}.{convert.format(0.37)}",
        "Addition": "mpf.fp_add(rne, a, b)",
        "Subtraction": "mpf.fp_sub(rne, a, b)",
        "Multiplication": "mpf.fp_mul(rne, a, b)",
        "Division": "mpf.fp_div(rne, a, b)",
        "Absolute value": "abs(b)",
        "Negation": "-a",
        "To float": "a.to_python_float()",
    }
    results["PyMPF"] = measure(
        "PyMPF", exp_bits, man_bits, operations, namespace, setup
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

    # arpfloat and PyMPF have no native arrays. VeriFloat uses 64-bit storage.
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
    colors = {
        "APyTypes": theme.blue,
        "arpfloat": theme.red,
        "PyMPF": theme.gold,
        "VeriFloat": theme.green,
    }
    panels = {
        f"{1 + exp + man}-bit (E{exp}M{man})": timings
        for (exp, man), timings in results.items()
    }
    plot_timings(
        panels,
        theme,
        colors,
        "comparison_float_array" if arrays else "comparison_float",
        relative=relative,
        dense_ticks=relative or not arrays,
    )


if __name__ == "__main__":
    for arrays, benchmark in [(False, benchmark_scalars), (True, benchmark_arrays)]:
        results = {fmt: benchmark(*fmt) for fmt in FORMATS}
        for theme in THEMES:
            with theme.style():
                plot(results, theme, relative=False, arrays=arrays)
                plot(results, theme, relative=True, arrays=arrays)
