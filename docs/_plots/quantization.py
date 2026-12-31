"""Generate the fixed-point figures for the quantization reference."""

import matplotlib.pyplot as plt
import numpy as np

from apytypes import APyFixedArray, QuantizationMode

MODES = [
    "RND",
    "RND_CONV",
    "RND_CONV_ODD",
    "RND_INF",
    "RND_MIN_INF",
    "RND_ZERO",
    "TRN",
    "TRN_INF",
    "TRN_ZERO",
    "TRN_AWAY",
    "JAM",
    "JAM_UNBIASED",
    "TRN_MAG",
    "STOCH_WEIGHTED",
    "STOCH_EQUAL",
]


def samples(limit, mode):
    """Return each input, possible integer output and its probability."""
    x = np.arange(-limit, limit, 0.125)
    if mode not in (QuantizationMode.STOCH_WEIGHTED, QuantizationMode.STOCH_EQUAL):
        source = APyFixedArray.from_float(x, int_bits=4, frac_bits=3)
        y = source.cast(int_bits=4, frac_bits=0, quantization=mode).to_numpy()
        return x, y, np.ones_like(x)

    # With integer targets the fractional part is the weight of the upper
    # neighbour. Keep exact inputs once, with probability one.
    lower = np.floor(x)
    inexact = x != lower
    p = x - lower
    if mode == QuantizationMode.STOCH_EQUAL:
        p[inexact] = 0.5
    return (
        np.r_[x, x[inexact]],
        np.r_[lower, lower[inexact] + 1],
        np.r_[1 - p, p[inexact]],
    )


def transfer(ax, x, y, probability, limit):
    ax.set_aspect("equal")
    ax.set_axisbelow(True)
    ax.plot([-limit, limit], [-limit, limit], "g")
    colors = np.select([x % 1 == 0, x % 1 == 0.5], ["red", "#ffcb35"], default="C0")
    ax.scatter(
        x, y, s=42 * probability, c=colors, edgecolors="white", linewidths=0.4, zorder=3
    )
    ticks = range(-limit, limit + 1)
    limits = (-limit - 0.2, limit + 0.2)
    ax.set(
        xlim=limits, ylim=limits, xticks=ticks, yticks=ticks, xlabel="x", ylabel="Q(x)"
    )
    ax.yaxis.set_label_coords(-0.1, 0.5)
    ax.grid(True)


def histogram(ax, errors, probability):
    values, inverse = np.unique(errors, return_inverse=True)
    mass = np.bincount(inverse, weights=probability) / probability.sum()
    ax.bar(values, mass, width=0.1)
    ax.axvline(np.average(errors, weights=probability), color="r")
    ax.grid(True)
    ax.set(xlim=(-1.1, 1.1), ylim=(0, 0.14), xlabel="x - Q(x)")


def comparison():
    fig, axes = plt.subplots(
        10, 3, layout="constrained", height_ratios=[8, 1] * 5, figsize=(8, 20)
    )
    for i, name in enumerate(MODES):
        row, col = divmod(i, 3)
        ax, hist = axes[2 * row : 2 * row + 2, col]
        x, y, probability = samples(3, getattr(QuantizationMode, name))
        transfer(ax, x, y, probability, 3)
        ax.set_title(name)
        histogram(hist, x - y, probability)
    fig.savefig("quantization.png")
    plt.close(fig)


def detail(name):
    x, y, probability = samples(4, getattr(QuantizationMode, name))
    fig = plt.figure(figsize=(8, 4), layout="constrained")
    fig.suptitle(name)
    grid = fig.add_gridspec(3, 2)
    transfer(fig.add_subplot(grid[:, 0]), x, y, probability, 4)
    for row, (title, mask) in enumerate(
        [
            ("All values", slice(None)),
            ("Negative values", x < 0),
            ("Non-negative values", x >= 0),
        ]
    ):
        ax = fig.add_subplot(grid[row, 1])
        histogram(ax, x[mask] - y[mask], probability[mask])
        ax.set_title(title)
    fig.savefig(f"{name}.png")
    plt.close(fig)


if __name__ == "__main__":
    comparison()
    for name in MODES:
        detail(name)
