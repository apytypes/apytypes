"""Generate the floating-point figures for the quantization reference."""

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.lines import Line2D
from matplotlib.ticker import PercentFormatter

from apytypes import APyFloatArray, QuantizationMode

# Use the same names as the reference rather than the enum's aliases.
MODES = {
    "RND": "Nearest, ties toward +∞",
    "RND_CONV": "Nearest, ties to even",
    "RND_CONV_ODD": "Nearest, ties to odd",
    "RND_INF": "Nearest, ties away from zero",
    "RND_MIN_INF": "Nearest, ties toward \N{MINUS SIGN}∞",
    "RND_ZERO": "Nearest, ties toward zero",
    "TRN": "Toward \N{MINUS SIGN}∞",
    "TRN_INF": "Toward +∞",
    "TRN_ZERO": "Toward zero",
    "TRN_AWAY": "Away from zero",
    "TRN_MAG": "Magnitude truncation",
    "JAM": "Jamming",
    "JAM_UNBIASED": "Unbiased jamming",
    "STOCH_WEIGHTED": "Weighted stochastic rounding",
    "STOCH_EQUAL": "Equal-probability stochastic rounding",
}
BLUE, RED, GOLD, GREEN = "#226fba", "#ce3642", "#ffcb35", "#27825e"
MUTED = "#486076"


def samples(magnitudes, bits, removed, mode):
    """Return inputs, outputs, local ULPs and probability mass for each outcome."""
    x = np.concatenate((-magnitudes[::-1], magnitudes))
    source = APyFloatArray.from_float(x, exp_bits=3, man_bits=bits + removed)
    ulp = np.exp2(np.floor(np.log2(abs(x))) - bits)
    if mode not in (QuantizationMode.STOCH_EQUAL, QuantizationMode.STOCH_WEIGHTED):
        y = source.cast(man_bits=bits, quantization=mode).to_numpy()
        return x, y, ulp, np.ones_like(x)

    # Show the exact distribution instead of a single random realization.
    lower = source.cast(man_bits=bits, quantization=QuantizationMode.TRN).to_numpy()
    upper = source.cast(man_bits=bits, quantization=QuantizationMode.TRN_INF).to_numpy()
    inexact = lower != upper
    p = (x - lower) / ulp
    if mode == QuantizationMode.STOCH_EQUAL:
        p[inexact] = 0.5
    return (
        np.r_[x, x[inexact]],
        np.r_[lower, upper[inexact]],
        np.r_[ulp, ulp[inexact]],
        np.r_[1 - p, p[inexact]],
    )


def legend(fig, top):
    handles = [
        Line2D([], [], marker="o", ls="", color=c, mec=edge, ms=7, label=name)
        for c, edge, name in [
            (RED, "white", "Exact in target format"),
            (GOLD, "#866407", "Midpoint (tie)"),
            (BLUE, "white", "Other input"),
        ]
    ]
    handles += [
        Line2D([], [], color=GREEN, label="Q(x) = x"),
        Line2D([], [], color=RED, ls="--", label="Mean error"),
    ]
    fig.legend(
        handles=handles,
        loc="upper center",
        bbox_to_anchor=(0.5, top),
        ncol=5,
        frameon=False,
        handlelength=1.6,
        columnspacing=2.2,
    )


def dots(ax, x, y, ulp, probability, size):
    ax.grid(True)
    # Classify the input, not the result: JAM can change an exact value.
    fraction = (x / ulp) % 1
    for mask, color, edge in [
        ((fraction != 0) & (fraction != 0.5), BLUE, "white"),
        (fraction == 0, RED, "white"),
        (fraction == 0.5, GOLD, "#866407"),
    ]:
        ax.scatter(
            x[mask],
            y[mask],
            s=size * probability[mask],
            color=color,
            edgecolors=edge,
            linewidths=0.5,
            zorder=3,
        )


def histogram(ax, errors, probability, removed, bound):
    values, inverse = np.unique(errors, return_inverse=True)
    mass = np.bincount(inverse, weights=probability) / probability.sum()
    ax.bar(values, mass, width=0.7 / 2**removed, color=BLUE)
    ax.axvline(np.average(errors, weights=probability), color=RED, ls="--", lw=1.8)
    ax.set(xlim=(-bound, bound), ylim=(0, 1.2 / 2**removed))
    ax.yaxis.set_major_formatter(PercentFormatter(1, decimals=0))
    ax.grid(axis="y")
    ax.set_xlabel("Signed error (local ULPs)")


def detail_row(fig, bottom, sign, data):
    mask = np.sign(data[0]) == sign
    x, y, ulp, probability = (values[mask] for values in data)
    limits = (0.94, 4.06) if sign > 0 else (-4.06, -0.94)
    ticks = sign * np.arange(1, 4.1, 0.5)
    transfer = fig.add_axes([0.085, bottom, 0.37, 0.37])
    signed = fig.add_axes([0.565, bottom + 0.218, 0.395, 0.152])
    hist = fig.add_axes([0.565, bottom, 0.395, 0.129])
    for ax in (transfer, signed):
        ax.axvspan(sign * 2, sign * 4, color="#eff5fb", zorder=-3)
        ax.axvline(sign * 2, color="#91a8bd", lw=1.2)
        ax.set(xlim=limits, xticks=ticks)
    transfer.plot([sign, sign * 4], [sign, sign * 4], color=GREEN, lw=1.5)
    dots(transfer, x, y, ulp, probability, 42)
    transfer.set(ylim=limits, yticks=ticks, xlabel="x", ylabel="Q(x)")
    if np.all(probability == 1):
        for v, dx, dy in [(1.875, -37, 45), (2.25, 42, -42)]:
            rounded = y[x == sign * v].item()
            label = f"{sign * v:g} → {rounded:g}".replace("-", "\N{MINUS SIGN}")
            transfer.annotate(
                label,
                (sign * v, rounded),
                xytext=(sign * dx, sign * dy),
                textcoords="offset points",
                ha="center",
                va="center",
                weight="bold",
                bbox={"fc": "white", "ec": "none", "pad": 2},
                arrowprops={"arrowstyle": "-", "color": MUTED, "shrinkB": 5},
            )
    signed.axhline(0, color="#91a8bd", lw=1)
    dots(signed, x, x - y, ulp, probability, 34)
    errors = (x - y) / ulp
    nearest = np.max(abs(errors)) <= 0.5
    step = 0.125 if nearest else 0.25
    signed.set(
        ylim=(-0.31, 0.39) if nearest else (-0.56, 0.72),
        yticks=np.arange(-2, 3) * step,
        ylabel="x \N{MINUS SIGN} Q(x)",
        xlabel="x",
    )
    for v, gap in [(1.5, 0.25), (3, 0.5)]:
        signed.text(
            sign * v,
            0.89,
            f"ULP = {gap}",
            transform=signed.get_xaxis_transform(),
            ha="center",
            weight="bold",
            fontsize=9,
        )
    histogram(hist, errors, probability, removed=3, bound=0.59 if nearest else 1.1)
    hist.set(xticks=np.arange(-2, 3) * 2 * step, ylabel="Share")
    interval = "1 ≤ x < 4" if sign > 0 else "\N{MINUS SIGN}4 < x ≤ \N{MINUS SIGN}1"
    hist.set_title(
        f"Error distribution for {interval}", loc="left", fontsize=11, weight="bold"
    )


def detail(name, label, mode):
    # All source values in two complete exponent ranges, excluding ±4.
    magnitudes = np.r_[np.arange(1, 2, 1 / 32), np.arange(2, 4, 1 / 16)]
    data = samples(magnitudes, 2, 3, mode)
    fig = plt.figure(figsize=(11, 11))
    fig.text(
        0.5,
        0.96,
        f"{name}   ·   {label}   ·   5 → 2 mantissa bits   ·   3 exponent bits",
        ha="center",
        fontsize=12,
        weight="bold",
    )
    legend(fig, 0.948)
    detail_row(fig, bottom=0.53, sign=1, data=data)
    detail_row(fig, bottom=0.065, sign=-1, data=data)
    fig.savefig(f"float_{name}.png")
    plt.close(fig)


def comparison():
    magnitudes = np.r_[
        np.arange(0.5, 1, 1 / 16), np.arange(1, 2, 1 / 8), np.arange(2, 4, 1 / 4)
    ]
    fig, axes = plt.subplots(
        10, 3, figsize=(11, 24), height_ratios=[3, 1] * 5, layout="constrained"
    )
    for i, name in enumerate(MODES):
        row, col = divmod(i, 3)
        ax, hist = axes[2 * row : 2 * row + 2, col]
        mode = getattr(QuantizationMode, name)
        x, y, ulp, probability = samples(magnitudes, 1, 2, mode)
        ax.axvspan(-0.5, 0.5, color="#f0f3f6")
        ax.plot([-4, 4], [-4, 4], color=GREEN, lw=1.4)
        dots(ax, x, y, ulp, probability, 21)
        ax.set(
            xlim=(-4.25, 4.25),
            ylim=(-4.25, 4.25),
            xticks=range(-4, 5, 2),
            yticks=range(-4, 5, 2),
            xlabel="x",
            aspect="equal",
        )
        ax.set_title(name, weight="bold")
        errors = (x - y) / ulp
        histogram(hist, errors, probability, removed=2, bound=1.15)
        hist.set_xticks([-1, -0.5, 0, 0.5, 1])
        if col == 0:
            ax.set_ylabel("Q(x)")
            hist.set_ylabel("Share")
    fig.savefig("float_quantization.png")
    plt.close(fig)


if __name__ == "__main__":
    plt.rcParams.update(
        {
            "font.size": 10,
            "text.color": "#182d45",
            "axes.labelcolor": "#182d45",
            "axes.edgecolor": "#a6b8c8",
            "axes.spines.top": False,
            "axes.spines.right": False,
            "xtick.color": MUTED,
            "ytick.color": MUTED,
            "axes.axisbelow": True,
            "grid.color": "#dce4ec",
            "grid.linewidth": 0.65,
            "xtick.major.size": 3,
            "ytick.major.size": 3,
            "savefig.dpi": 140,
        }
    )
    comparison()
    for name, label in MODES.items():
        detail(name, label, getattr(QuantizationMode, name))
