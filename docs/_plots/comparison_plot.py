"""Shared timing charts for the fixed- and floating-point comparisons."""

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.ticker import EngFormatter, LogLocator, NullFormatter


def plot_timings(results, theme, colors, name, *, relative, dense_ticks=False):
    """Plot one panel per format, using the same operation and library order."""
    fig, axes = plt.subplots(
        1,
        len(results),
        sharey=True,
        figsize=(max(10, 3.5 * len(results)), 6),
        layout="constrained",
        squeeze=False,
    )
    for ax, (title, timings) in zip(axes[0], results.items(), strict=True):
        baseline = timings["APyTypes"]
        scale = np.array(list(baseline.values())) if relative else 1
        x = np.arange(len(baseline))
        ax.set_title(title)
        ax.set_yscale("log")
        if dense_ticks:
            ax.yaxis.set_major_locator(LogLocator(subs=(1, 2, 5)))
        ax.yaxis.set_major_formatter("{x:g}" if relative else EngFormatter(unit="s"))
        ax.yaxis.set_minor_formatter(NullFormatter())
        ax.grid(axis="y")
        bars = list(colors)
        if relative:
            bars.remove("APyTypes")
            ax.axhline(1, color=colors["APyTypes"], lw=2, label="APyTypes")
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
        ncols=min(4, len(colors)),
        frameon=False,
    )
    fig.supylabel("Time relative to APyTypes" if relative else "Time per operation")
    suffix = "_relative" if relative else ""
    theme.save(fig, f"{name}{suffix}")
