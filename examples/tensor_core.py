"""
Modeling a tensor core
======================

How can three matrix multipliers with binary16 inputs and binary32
accumulators produce three different answers? We will model the arithmetic
of a tensor core computing a small tile of :math:`D = AB + C` with
:math:`C = 0`. These are illustrative designs, not a bit-exact model of
any particular processor.
"""

import matplotlib.pyplot as plt
import numpy as np

import apytypes as apy

# %%
# A tile with a known answer
# --------------------------
# Multiply a 4 by 16 tile by a 16 by 4 tile. Each row of the first tile
# starts with 4096, repeats a small number 14 times and ends with -4096.
# The columns of the second tile are similar, but both ends are positive.
# All inputs are exactly representable in binary16.
small = np.arange(1, 5)
rows = np.repeat(small[:, None], 16, axis=1)
rows[:, 0] = 4096
rows[:, -1] = -4096
columns = rows.T.copy()
columns[-1, :] = 4096

a = apy.fp(rows, exp_bits=5, man_bits=10)
b = apy.fp(columns, exp_bits=5, man_bits=10)

# %%
# The first and last products are :math:`2^{24}` and :math:`-2^{24}`.
# They cancel exactly on paper, leaving 14 copies of the smaller product.
# This gives us an integer reference independent of any floating-point
# matrix multiplication library.
exact = 14 * np.outer(small, small)
print("Exact tile:")
print(exact)
print("Default binary16 result:")
print((a @ b).to_numpy())

# %%
# Both large products overflow in binary16. Adding the resulting opposite
# infinities gives NaN. Widening the accumulator to binary32 also widens
# the products, so neither overflows. But rounding still matters.
#
# Three ways to accumulate
# ------------------------
# Each context below changes how ``@`` computes **each output element**.
# We keep the default round-to-nearest, ties-to-even rule.
#
# * **One FMA chain:** each fused multiply-add (FMA) rounds only after
#   adding the exact product to the running sum.
# * **Four FMA chains:** distribute the 16 products round-robin among
#   four sums. Add adjacent pairs of sums, then add the two results.
# * **Groups of four:** fuse four consecutive products with the running
#   sum, rounding just once per group. There is only one running sum.
with apy.APyFloatAccumulatorContext(exp_bits=8, man_bits=23, dot_size="fma"):
    serial = a @ b

with apy.APyFloatAccumulatorContext(
    exp_bits=8,
    man_bits=23,
    dot_size="fma",
    accumulators=4,
    distribution="interleaved",
    reduction="tree",
):
    parallel = a @ b

with apy.APyFloatAccumulatorContext(exp_bits=8, man_bits=23, dot_size=4):
    grouped = a @ b

# %%
# Follow the top-left entry
# -------------------------
# The exact sum is :math:`2^{24} + 14 - 2^{24} = 14`. Just above
# :math:`2^{24}`, binary32 numbers are two units apart.
print("One FMA chain: ", float(serial[0, 0]))
print("Four FMA chains:", float(parallel[0, 0]))
print("Groups of four:", float(grouped[0, 0]))

# %%
# * In one chain, adding 1 to :math:`2^{24}` always rounds back to
#   :math:`2^{24}`. The final subtraction leaves **0**.
# * With four chains, only the three ones in the first chain disappear.
#   The partial sums are :math:`2^{24}, 4, 4, -2^{24}+3`. The tree gives
#   **11**.
# * The first fused group rounds :math:`2^{24}+3` up to :math:`2^{24}+4`.
#   The next two groups each add 4 exactly. The last adds three ones and
#   cancels the large term before rounding, leaving **15**.
#
# Compare the signed error across the tile. When the small product is
# even, it is a multiple of the spacing and all three models agree.
fig, axes = plt.subplots(1, 3, figsize=(8, 3.2), layout="constrained")
for ax, title, result in zip(
    axes,
    ("One FMA chain", "Four FMA chains", "Groups of four"),
    (serial, parallel, grouped),
    strict=True,
):
    error = result.to_numpy() - exact
    ax.imshow(error, cmap="RdBu_r", vmin=-14, vmax=14)
    ax.set(title=title, xticks=range(4), yticks=range(4), xlabel="Column")
    for (i, j), value in np.ndenumerate(error):
        ax.text(
            j,
            i,
            f"{value:g}",
            ha="center",
            va="center",
            color="white" if abs(value) == 14 else "black",
        )

axes[0].set_ylabel("Row")
fig.suptitle("Computed tile minus exact tile")
plt.show()

# %%
# As a check, fuse the entire dot product. This rounds only once per
# entry. Here every exact result fits in binary32, so the error vanishes.
# In general, a fully fused result can still require rounding. See
# :doc:`/floating_dot_products` for the precise scheduling rules.
with apy.APyFloatAccumulatorContext(exp_bits=8, man_bits=23, dot_size="full"):
    fused = a @ b
np.testing.assert_array_equal(fused.to_numpy(), exact)
