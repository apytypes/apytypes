"""Compare fixed-point scalar and array operations at two word lengths."""

import importlib
import math
import sys
import timeit
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.colors import ListedColormap
from matplotlib.patches import Patch

sys.path.append(str(Path(__file__).resolve().parents[1] / "docs" / "_plots"))
from comparison_plot import plot_timings
from plot_theme import THEMES

root = Path(__file__).resolve().parents[1]
sys.path.append(str(root / "en_cl_fix" / "bittrue" / "models" / "python"))

LIBRARIES = {
    "APyTypes": "compare_apytypes",
    "en_cl_fix": "compare_en_cl_fix",
    "fixedpoint": "compare_fixedpoint",
    "fpbinary": "compare_fpbinary",
    "fxpmath": "compare_fxpmath",
    "numfi": "compare_numfi",
    "spfpm": "compare_spfpm",
    "VeriFloat": "compare_verifloat",
}

WORD_LENGTHS = (32, 320)

SCALARS = "a = lib.create_scalar(0.37, i, f); b = lib.create_scalar(-1.54, i, f)"
SCALAR_OPS = {
    "From float": ("lib.create_scalar(0.37, i, f)", "pass"),
    "Addition": ("a + b", SCALARS),
    "Multiplication": ("a * b", SCALARS),
    "Division": ("a / b", SCALARS),
    "Absolute value": ("abs(a)", SCALARS),
    "Negation": ("-a", SCALARS),
    "Right shift": ("a >> shift", SCALARS),
    "To float": ("float(a)", SCALARS),
}

MATRIX = "a = lib.create_array(x, i, f)"
MATRICES = MATRIX + "; b = lib.create_array(y, i, f)"
MATRIX_SCALAR = MATRIX + "; s = lib.create_scalar(-0.37854, i, f)"
SHORT_VECTOR = "a = lib.create_array(u, i, f)"
ARRAY_OPS = {
    "From NumPy": ("lib.create_array(x, i, f)", "pass"),
    "Scalar addition": ("a + s", MATRIX_SCALAR),
    "Scalar multiplication": ("a * s", MATRIX_SCALAR),
    "Scalar division": ("a / s", MATRIX_SCALAR),
    "Vector sum (20)": ("sum(a)", SHORT_VECTOR),
    "Vector sum (200)": ("sum(a)", "a = lib.create_array(v, i, f)"),
    "Vector product (20)": ("math.prod(a)", SHORT_VECTOR),
    "Addition": ("a + b", MATRICES),
    "Absolute value": ("abs(a)", MATRIX),
    "Negation": ("-a", MATRIX),
    "Elementwise multiplication": ("a * b", MATRICES),
    "Matrix multiplication": ("a @ b", MATRICES),
}


def benchmark(bits, operations):
    # The adapters take integer and fractional widths, not total word length.
    rng = np.random.default_rng(42)
    namespace = {
        "i": bits // 2,
        "f": bits // 2,
        "shift": 5 if bits == 32 else 50,
        "math": math,
        "x": rng.random((200, 200)) - 0.5,
        "y": rng.random((200, 200)),
        "u": rng.random(20) - 0.5,
        "v": rng.random(200) - 0.5,
    }
    results = {}
    for library, module in LIBRARIES.items():
        timings = dict.fromkeys(operations, np.nan)
        results[library] = timings
        # numfi can silently cast wider inputs to invalid int64 values.
        if library == "numfi" and bits > 64:
            continue
        try:
            namespace["lib"] = importlib.import_module(module)
        except ImportError as exc:
            print(f"{library}: {exc}")
            continue
        for name, (stmt, setup) in operations.items():
            try:
                timer = timeit.Timer(stmt, setup, globals=namespace)
                count, elapsed = timer.autorange()
            except Exception as exc:
                print(f"{library} {bits}-bit {name}: Error ({exc})")
                continue
            timings[name] = elapsed / count
            print(f"{library} {bits}-bit {name}: {timings[name]:.3g} s")
    return results


def plot_matrix(results, theme, name):
    fig, axes = plt.subplots(
        1, len(results), sharey=True, figsize=(10, 4.5), layout="constrained"
    )
    for ax, (title, timings) in zip(axes, results.items(), strict=True):
        operations = timings["APyTypes"]
        working = [
            [np.isfinite(row[op]) for op in operations] for row in timings.values()
        ]
        ax.set_title(title)
        ax.pcolormesh(
            working,
            cmap=ListedColormap([theme.red, theme.green]),
            vmin=0,
            vmax=1,
            edgecolors=theme.background,
            linewidth=0.5,
        )
        ax.set_xticks(np.arange(len(operations)) + 0.5, operations.keys(), rotation=90)
        ax.set_yticks(np.arange(len(timings)) + 0.5, timings.keys())
    axes[0].invert_yaxis()
    fig.legend(
        handles=[
            Patch(color=theme.green, label="Completed"),
            Patch(color=theme.red, label="No result"),
        ],
        loc="outside upper center",
        ncols=2,
        frameon=False,
    )
    theme.save(fig, f"{name}_matrix")


def plot(results, theme, name):
    plot_matrix(results, theme, name)
    # Keep colors consistent, but don't reserve bars for entirely missing series.
    palette = plt.rcParams["axes.prop_cycle"].by_key()["color"]
    colors = {
        library: color
        for library, color in zip(LIBRARIES, palette, strict=True)
        if any(
            np.isfinite(list(panel[library].values())).any()
            for panel in results.values()
        )
    }
    for relative in (False, True):
        plot_timings(results, theme, colors, name, relative=relative)


if __name__ == "__main__":
    for name, operations in [
        ("comparison", SCALAR_OPS),
        ("comparison_array", ARRAY_OPS),
    ]:
        results = {f"{bits}-bit": benchmark(bits, operations) for bits in WORD_LENGTHS}
        for theme in THEMES:
            with theme.style():
                plot(results, theme, name)
