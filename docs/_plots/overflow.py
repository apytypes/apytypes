import matplotlib.pyplot as plt
import numpy as np
from matplotlib.ticker import MultipleLocator

from apytypes import APyFixedArray, OverflowMode

a = np.arange(-3, 2.9, 0.125)
integers = a % 1 == 0
afx = APyFixedArray.from_float(a, int_bits=4, frac_bits=3)

for mode in OverflowMode:
    fig, ax = plt.subplots(layout="constrained", figsize=(8, 3.6))
    ax.set_xlim(-3.2, 3.2)
    if mode is OverflowMode.ERROR:
        # An array cast would abort on the first overflow. Probe each input
        # separately and leave gaps where there is no numeric output.
        result = np.full_like(a, np.nan)
        for i, value in enumerate(afx):
            try:
                result[i] = float(value.cast(int_bits=1, frac_bits=3, overflow=mode))
            except OverflowError:
                continue
        first, last = np.flatnonzero(np.isfinite(result))[[0, -1]]
        xmin, xmax = ax.get_xlim()
        # Start shading at the first failing sample on each side.
        for left, right in [(xmin, a[first - 1]), (a[last + 1], xmax)]:
            ax.axvspan(left, right, color="mistyrose")
            ax.text(
                (left + right) / 2,
                0,
                "OverflowError",
                ha="center",
                va="center",
                color="darkred",
                backgroundcolor="mistyrose",
            )
        for x, offset, align in [(a[first], 10, "left"), (a[last], -10, "right")]:
            ax.annotate(
                f"${x:g}$",
                (x, x),
                xytext=(offset, 0),
                textcoords="offset points",
                ha=align,
                va="center",
                bbox={"facecolor": "white", "edgecolor": "none", "pad": 1},
            )
        ax.plot(a, result, "g")
    else:
        result = np.asarray(afx.cast(int_bits=1, frac_bits=3, overflow=mode))
        ax.plot(a, a, "g")
    ax.set_aspect("equal")
    ax.plot(a, result, "o")
    ax.plot(a[integers], result[integers], "ro")
    ax.xaxis.set_major_locator(MultipleLocator(1))
    ax.yaxis.set_major_locator(MultipleLocator(1))
    ax.set_title(mode.name)
    ax.set_ylim(-1.2, 1.2)
    ax.set_xlabel("x")
    ax.set_ylabel("O(x)")
    ax.yaxis.set_label_coords(-0.1, 0.5)
    ax.grid(True)
    fig.savefig(f"{mode.name}.png")
    plt.close(fig)
