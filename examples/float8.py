"""
Anatomy of an 8-bit floating-point format
=========================================

How many of the 256 bit patterns represent normal numbers? We will decode
each one and look at the distance between neighbors. Our format uses one
sign bit, four exponent bits and three mantissa bits. We use APyTypes'
IEEE-style special values, not a finite-only FP8 variant.
"""

from collections import Counter

import matplotlib.pyplot as plt
import numpy as np

import apytypes as apy

# %%
# Reading the fields
# ------------------
# :meth:`~apytypes.APyFloatArray.from_bits` interprets each integer as a bit
# pattern rather than rounding its numerical value to the nearest float.
# For example, the byte 58 has fields ``0 0111 010``.
values = apy.APyFloatArray.from_bits(range(256), exp_bits=4, man_bits=3)
x = values[58]
print(f"{x.sign:01b} {x.exp:04b} {x.man:03b}  ->  {float(x)}")
print("Exponent bias:", x.bias)

# %%
# For exponent fields :math:`1 \le e \le 14`, the value is
# :math:`(-1)^s (1 + m/8) 2^{e-7}`. The leading one is implicit, so our
# byte represents :math:`(1 + 2/8) 2^0 = 1.25`. Setting the sign bit gives
# the corresponding negative number.
print(float(values[58 | 0x80]))

# %%
# The two reserved exponents
# --------------------------
# When :math:`e=0`, the leading one disappears and the exponent stays at
# :math:`1-7=-6`. This gives signed zeros and subnormals. When :math:`e=15`,
# a zero mantissa denotes infinity and a nonzero mantissa denotes a NaN.


def classify(value):
    if value.is_zero:
        return "Zero"
    if value.is_subnormal:
        return "Subnormal"
    if value.is_normal:
        return "Normal"
    if value.is_inf:
        return "Infinity"
    return "NaN"


counts = Counter(classify(value) for value in values)
for kind, count in counts.items():
    print(f"{kind:10} {count:3} encodings")

# %%
# The counts include both signs. The two zeros compare equal, but their
# sign bits differ. Here are the boundaries on the positive side.
for code in (0x00, 0x01, 0x07, 0x08, 0x77, 0x78, 0x79):
    value = values[code]
    print(f"{code:08b}  {classify(value):10} {float(value)}")

# %%
# Where does the spacing change?
# ------------------------------
# With the sign bit clear, the finite values are already in increasing
# order. Zoom in first near zero, then around one. Each mark is one
# representable value.
finite = values[:0x78].to_numpy()
step = finite[1]
fig, axes = plt.subplots(2, 1, figsize=(7, 3.6), layout="constrained")
fig.suptitle("Spacing near zero and around one")
for ax in axes:
    ax.set_yticks([])
    ax.spines[:].set_visible(False)
    ax.axhline(0, color="0.8", zorder=0)
    ax.set_ylim(-1, 1)

near_zero = finite / step
axes[0].plot(near_zero[0], 0, "o", color="0.3", label="Zero")
axes[0].plot(near_zero[1:8], np.zeros(7), "o", color="C1", label="Subnormal")
axes[0].plot(near_zero[8:], np.zeros_like(near_zero[8:]), "|", ms=18, label="Normal")
axes[0].set(xlim=(-1, 33), xticks=range(0, 33, 4), xlabel=r"Value in units of $2^{-9}$")
axes[0].legend(loc="upper center", ncols=3, frameon=False)

axes[1].plot(finite, np.zeros_like(finite), "|", ms=18)
axes[1].set(xlim=(0.45, 2.55), xticks=[0.5, 1, 1.5, 2, 2.5], xlabel="Value")
plt.show()

# %%
# The smallest positive value is :math:`2^{-9}`. That spacing continues
# across the first normal number at :math:`8 \cdot 2^{-9}`; it first doubles
# at :math:`16 \cdot 2^{-9}`. Around one, the gap below is :math:`1/16` but
# the gap above is :math:`1/8`. A fixed number of mantissa bits gives us
# eight equal steps from each normal power of two to the next.
