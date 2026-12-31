"""Shared Matplotlib styling for the documentation plots."""

from dataclasses import dataclass

import matplotlib.pyplot as plt


@dataclass(frozen=True)
class PlotTheme:
    suffix: str
    background: str
    text: str
    muted: str
    axis: str
    grid: str
    blue: str
    red: str
    green: str
    band: str
    omitted: str
    overflow: str
    gold: str = "#ffcb35"
    gold_edge: str = "#866407"
    extra_colors: tuple[str, ...] = ()

    def style(self):
        return plt.rc_context(
            {
                "figure.facecolor": self.background,
                "axes.facecolor": self.background,
                "axes.prop_cycle": plt.cycler(
                    color=[
                        self.blue,
                        self.red,
                        self.gold,
                        *self.extra_colors,
                        self.green,
                    ]
                ),
                "text.color": self.text,
                "axes.labelcolor": self.text,
                "axes.edgecolor": self.axis,
                "axes.spines.top": False,
                "axes.spines.right": False,
                "xtick.color": self.muted,
                "ytick.color": self.muted,
                "axes.axisbelow": True,
                "grid.color": self.grid,
                "grid.linewidth": 0.65,
                "xtick.major.size": 3,
                "ytick.major.size": 3,
                "savefig.dpi": 140,
            }
        )

    def dots(self, ax, x, y, probability, size, ulp=1):
        # Classify inputs (JAM can change exact values). Draw exact values and
        # ties last so neighbouring points don't obscure them on dense grids.
        fraction = (x / ulp) % 1
        for mask, color, edge in [
            ((fraction != 0) & (fraction != 0.5), self.blue, self.background),
            (fraction == 0, self.red, self.background),
            (fraction == 0.5, self.gold, self.gold_edge),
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
        ax.grid(True)

    def save(self, fig, name):
        fig.savefig(f"{name}{self.suffix}.png")
        plt.close(fig)


THEMES = (
    PlotTheme(
        suffix="",
        background="#ffffff",
        text="#182d45",
        muted="#486076",
        axis="#91a8bd",
        grid="#dce4ec",
        blue="#226fba",
        red="#ce3642",
        green="#27825e",
        band="#eff5fb",
        omitted="#f0f3f6",
        overflow="#ffe7e5",
        extra_colors=("#7949ac", "#008797", "#d66512", "#ba438a"),
    ),
    PlotTheme(
        suffix="-dark",
        background="#131416",
        text="#edf2f7",
        muted="#b5c3d3",
        axis="#72869a",
        grid="#35404d",
        blue="#68b7ff",
        red="#ff7983",
        green="#50c996",
        band="#182c40",
        omitted="#2b3037",
        overflow="#402329",
        extra_colors=("#c39bff", "#49dbe2", "#ff9f50", "#ff94ce"),
    ),
)
