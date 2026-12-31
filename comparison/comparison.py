import sys
import timeit
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.colors import ListedColormap
from matplotlib.patches import Patch

sys.path.append(str(Path(__file__).resolve().parents[1] / "docs" / "_plots"))
from plot_theme import THEMES

root = Path(__file__).resolve().parents[1]
sys.path.append(str(root / "en_cl_fix" / "bittrue" / "models" / "python"))

libraries = {
    "APyTypes": "compare_apytypes",
    "en_cl_fix": "compare_en_cl_fix",
    "fixedpoint": "compare_fixedpoint",
    "fpbinary": "compare_fpbinary",
    "fxpmath": "compare_fxpmath",
    "numfi": "compare_numfi",
    "spfpm": "compare_spfpm",
    "verifloat": "compare_verifloat",
}

CREATE_TWO_SCALARS = (
    "a = lib.create_scalar(0.37, 32, 16); b = lib.create_scalar(-1.54, 32, 16)"
)
CREATE_TWO_LONG_SCALARS = (
    "a = lib.create_scalar(0.37, 320, 160); b = lib.create_scalar(-1.54, 320, 160)"
)
CREATE_TWO_ARRAYS = "import numpy as np; a = lib.create_array(np.random.rand(200, 200) - 0.5, 32, 16); b = lib.create_array(np.random.rand(200, 200), 32, 16)"
CREATE_SCALAR_AND_ARRAY = "import numpy as np; a = lib.create_array(np.random.rand(200, 200) - 0.5, 32, 16); b = lib.create_scalar(-0.37854, 32, 16)"
CREATE_SHORT_VECTOR = "import math;import numpy as np; a = lib.create_array(np.random.rand(20) - 0.5, 32, 16)"
CREATE_VECTOR = (
    "import numpy as np; a = lib.create_array(np.random.rand(200) - 0.5, 32, 16)"
)
benchmarks = {
    "Scalar creation, 32-bit": ("lib.create_scalar(0.37, 32, 16)", "pass"),
    "Scalar addition, 32-bit": ("c = a + b", CREATE_TWO_SCALARS),
    "Scalar multiplication, 32-bit": ("c = a * b", CREATE_TWO_SCALARS),
    "Scalar division, 32-bit": ("c = a / b", CREATE_TWO_SCALARS),
    "Scalar abs, 32-bit": ("c = abs(a)", CREATE_TWO_SCALARS),
    "Scalar negation, 32-bit": ("c = -a", CREATE_TWO_SCALARS),
    "Scalar right-shift, 32-bit": ("c = a >> 5", CREATE_TWO_SCALARS),
    "Scalar to float, 32-bit": ("c = float(a)", CREATE_TWO_SCALARS),
    "Scalar creation, 320-bit": ("lib.create_scalar(0.37, 160, 160)", "pass"),
    "Scalar addition, 320-bit": ("c = a + b", CREATE_TWO_LONG_SCALARS),
    "Scalar multiplication, 320-bit": ("c = a * b", CREATE_TWO_LONG_SCALARS),
    "Scalar division, 320-bit": ("c = a / b", CREATE_TWO_LONG_SCALARS),
    "Scalar abs, 320-bit": ("c = abs(a)", CREATE_TWO_LONG_SCALARS),
    "Scalar negation, 320-bit": ("c = -a", CREATE_TWO_LONG_SCALARS),
    "Scalar right-shift, 320-bit": ("c = a >> 50", CREATE_TWO_LONG_SCALARS),
    "Scalar to float, 320-bit": ("c = float(a)", CREATE_TWO_LONG_SCALARS),
    "Matrix-scalar addition": ("c = a + b", CREATE_SCALAR_AND_ARRAY),
    "Matrix-scalar multiplication": ("c = a * b", CREATE_SCALAR_AND_ARRAY),
    "Matrix-scalar division": ("c = a / b", CREATE_SCALAR_AND_ARRAY),
    "20-element vector summation": ("sum(a)", CREATE_SHORT_VECTOR),
    "200-element vector summation": ("sum(a)", CREATE_VECTOR),
    "20-element vector product": ("math.prod(a)", CREATE_SHORT_VECTOR),
    "Matrix creation": (
        "lib.create_array(a, 16, 16)",
        "import numpy as np; a = np.random.rand(200, 200)",
    ),
    "Matrix addition": ("c = a + b", CREATE_TWO_ARRAYS),
    "Matrix abs": ("c = abs(a)", CREATE_TWO_ARRAYS),
    "Matrix negation": ("c = -a", CREATE_TWO_ARRAYS),
    "Elementwise matrix multiplication": ("c = a * b", CREATE_TWO_ARRAYS),
    "Matrix multiplication": ("c = a @ b", CREATE_TWO_ARRAYS),
}


def benchmark():
    results = {}
    for lib_name, file in libraries.items():
        results[lib_name] = []
        for name, (func, setup) in benchmarks.items():
            setup_tmp = (
                f"import importlib; lib = importlib.import_module('{file}');" + setup
            )
            try:
                num, timing = timeit.Timer(stmt=func, setup=setup_tmp).autorange()
                results[lib_name].append(timing / num)
                print(f"{lib_name} {name} (average of {num}): {timing / num}")
            except Exception as e:
                results[lib_name].append(float("NaN"))
                print(f"{lib_name} {name}: Error ({e})")
    return results


def plot_timings(results, theme, *, relative):
    fig, ax = plt.subplots(layout="constrained", figsize=(8, 10))
    x = np.arange(len(benchmarks))
    width = 1 / (len(results) + 2)
    if relative:
        ax.axhline(1, lw=2, color=theme.blue)
    for i, (library, measurement) in enumerate(results.items()):
        offset = (i - (len(results) - 1) / 2) * width
        if relative:
            values = np.array(measurement) / np.array(results["APyTypes"])
            ax.bar(x + offset, values - 1, width, label=library, bottom=1)
        else:
            ax.bar(x + offset, measurement, width, label=library)

    ax.set_yscale("log")
    ax.set_ylabel("Relative time" if relative else "Time, s")
    ax.set_xticks(x, benchmarks.keys(), rotation=90)
    ax.set_xlim(-0.5, len(benchmarks) - 0.5)
    ax.grid(axis="y")
    fig.legend(loc="outside upper center", ncols=4, frameon=False)
    theme.save(fig, "comparison_relative" if relative else "comparison")


def plot_matrix(results, theme):
    fig, ax = plt.subplots(layout="constrained", figsize=(8, 5))
    working = np.array(list(results.values())) > 0
    ax.pcolormesh(
        working,
        cmap=ListedColormap([theme.red, theme.green]),
        vmin=0,
        vmax=1,
        edgecolors=theme.background,
        linewidth=0.5,
    )
    ax.invert_yaxis()
    ax.set_xticks(np.arange(len(benchmarks)) + 0.5, benchmarks.keys(), rotation=90)
    ax.set_yticks(np.arange(len(results)) + 0.5, results.keys())
    fig.legend(
        handles=[
            Patch(color=theme.green, label="Supported"),
            Patch(color=theme.red, label="Unsupported"),
        ],
        loc="outside upper center",
        ncols=2,
        frameon=False,
    )
    theme.save(fig, "comparison_matrix")


if __name__ == "__main__":
    results = benchmark()
    for theme in THEMES:
        with theme.style():
            plot_timings(results, theme, relative=False)
            plot_timings(results, theme, relative=True)
            plot_matrix(results, theme)
