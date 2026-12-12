"""
Rounding fixed-point results after binary64 arithmetic
======================================================

Can we multiply or divide in double precision, then round back to fixed-point?
The following pairs of operations have exactly representable inputs, but the
two results become *the same double*. PyChop quantizes that double correctly;
the information loss happens before it sees the value.

We compare APyTypes fixed-point arithmetic with the NumPy backend of
`PyChop <https://pychop.readthedocs.io/en/stable/fix_point.html>`_. All inputs
and outputs in this example have one integer bit (the sign bit), so 27
fractional bits give a 28-bit word. Results are printed in output LSBs so
that a one-LSB difference is visible. The exact reference uses Python fractions.
"""

from fractions import Fraction

import numpy as np
import pychop

from apytypes import APyFixedArray, QuantizationMode

pychop.backend("numpy")


def compare(fixed, doubles, exact_lsbs, frac_bits):
    """Show the same four operations rounded to nearest and toward zero."""
    scale = 1 << frac_bits
    for mode, apy_mode, round_exact in [
        ("nearest", QuantizationMode.RND_CONV, round),
        ("towards_zero", QuantizationMode.TRN_ZERO, int),
    ]:
        quantizer = pychop.Chopf(ibits=1, fbits=frac_bits, rmode=mode)
        chopped = (quantizer(doubles) * scale).astype(np.int64)
        rounded = fixed.cast(int_bits=1, frac_bits=frac_bits, quantization=apy_mode)
        print(f"\n{mode} (output LSBs)")
        print("    binary64     exact - binary64    correct    APyTypes     PyChop")
        for value, exact, apy_bits, chop_bits in zip(
            doubles * scale, exact_lsbs, rounded.to_bits(), chopped, strict=True
        ):
            offset = exact - Fraction(value)
            correct = round_exact(exact)
            assert apy_bits == correct
            print(
                f"{value:12.1f}   {offset!s:>18}"
                f"  {correct:9}  {apy_bits:9}  {chop_bits:9}"
            )


# %%
# Multiplication: losing the last product bit
# -------------------------------------------
# A signed :math:`m`-bit stored integer has magnitude at most
# :math:`2^{m-1}`. With :math:`m+n\le55`, the product magnitude is at most
# :math:`2^{53}` and binary64 represents it exactly. At 28 bits each, a
# product can need 54 significant bits. Multiplying in APyTypes keeps the
# full product until the final cast.
frac_bits = 27
scale = 1 << frac_bits
a = [97329151, 97315201, 102760447, 102746113]
b = [97329153, 97343105, 102760449, 102774785]
x = APyFixedArray(a, int_bits=1, frac_bits=frac_bits)
y = APyFixedArray(b, int_bits=1, frac_bits=frac_bits)

products = x.to_numpy() * y.to_numpy()
exact_lsbs = [Fraction(i * j, scale) for i, j in zip(a, b, strict=True)]
print("28-bit multiplication")
compare(x * y, products, exact_lsbs, frac_bits)

# %%
# The first two products lie on opposite sides of 70579080.5 LSBs. Both
# become exactly that midpoint in binary64. Truncation still works, but
# **every nearest tie rule** (even, odd, toward either infinity, toward or
# away from zero) fails on one row: neither exact result was a tie.
# The last two products instead straddle the even grid point 78675968.
# Nearest works there, but **directed rounding** cannot tell which side to
# choose. Both jamming modes (``JAM`` and ``JAM_UNBIASED``) need different
# odd neighbors on either side, too.
#
# For **equal-probability stochastic rounding**, the first pair has the same
# two neighbors but the last pair does not. **Weighted stochastic rounding**
# needs the exact fractional distance: even the first pair needs different
# probabilities, one just below one half and the other just above.
#
# Division: a false tie versus an ambiguous tie
# ---------------------------------------------
# Even :math:`1/3` is inexact in binary64. What matters for nearest rounding
# is whether two quotients can reach the same midpoint from *opposite* sides.
# With 29-bit operands and output, they can.
frac_bits = 28
scale = 1 << frac_bits
a = [178956969, 178956970, 223696208, 178956967]
b = [178956970, 178956971, 223696213, 178956971]
x = APyFixedArray(a, int_bits=1, frac_bits=frac_bits)
y = APyFixedArray(b, int_bits=1, frac_bits=frac_bits)

# APyTypes division also has a finite result width. Extend the numerator
# exactly before dividing: the extra fractional bits resolve distances as
# small as 1/(2*b) output LSBs from a midpoint.
wide_x = x.cast(int_bits=1, frac_bits=2 * frac_bits + 1)
quotients = x.to_numpy() / y.to_numpy()
exact_lsbs = [Fraction(scale * i, j) for i, j in zip(a, b, strict=True)]
print("29-bit division")
compare(wide_x / y, quotients, exact_lsbs, frac_bits)

# %%
# The first two quotients must round to 268435454 and 268435455; PyChop
# receives the same midpoint both times. The last two must truncate to
# 268435449 and 268435450; PyChop receives the same integer both times.
#
# Why does this nearest-rounding ambiguity require 29 bits?
# With 28 bits, let :math:`S=2^{27}` and consider magnitudes
# :math:`a/b\le1`, with :math:`0<b\le S`. The binary64 error is at most
# :math:`1/S^2`. For :math:`b=S` the quotient is already an exact grid point.
# Otherwise, a quotient distinct from a grid point :math:`k/S` is at least
# :math:`1/(Sb)>1/S^2` away, too far to round there.
#
# To round to a midpoint :math:`h/(2S)` with odd :math:`h`, the integer
# :math:`2Sa-hb` must have magnitude at most :math:`2b/S<2`. It cannot
# be zero (that would require :math:`2S` to divide :math:`b`). If two
# quotients got there from opposite sides, their residuals would be +1 and
# -1. Adding them shows that :math:`2S` divides :math:`h(b_1+b_2)`, which
# is impossible: :math:`h` is odd and :math:`0<b_1+b_2<2S`. So a false tie
# is possible at 28 bits, but not from both sides of the same midpoint.
# Coarser formats of the same kind have their midpoints on this 28-bit grid.
#
# Weighted stochastic rounding need not wait for a midpoint collision:
# already at 28 bits, the distinct quotients 134217726/134217727 and
# 134217725/134217726 give the same double but need different probabilities.
