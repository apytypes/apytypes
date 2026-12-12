"""
How long can an 8-bit inner product be in single precision?
===========================================================

**1,024 terms are guaranteed exact; 1,025 need not be.** The inputs here
have eight bits total: one sign bit and seven fractional bits. We compare
the full-precision APyTypes inner product with inputs quantized by PyChop,
stored as NumPy ``float32``, and multiplied and accumulated in binary32.
The accumulator starts at zero; we do not round intermediate sums back to
the 8-bit input format.
"""

import numpy as np
import pychop

from apytypes import APyFixedArray

# %%
# Why every sum of 1,024 products is exact
# ----------------------------------------
# Write each pair of inputs as :math:`a/128` and :math:`b/128`, where the
# stored integers range from -128 to 127. In units of one product LSB
# (:math:`2^{-14}`), each product is an integer of magnitude at most
# :math:`128^2 = 2^{14}`. The maximum is attained by :math:`(-1)(-1)=1`.
# Binary32 represents every integer through :math:`2^{24}` exactly. Thus
# every partial sum of at most :math:`2^{24}/2^{14} = 1024` products is
# exact, regardless of signs or summation order.
#
# To test the boundary, take the inner product of a vector with itself.
# The first 1,024 entries are -1; the last is the smallest positive input.
values = np.full(1025, -1, dtype=np.float32)
values[-1] = 1 / 128

fixed = APyFixedArray.from_float(values, int_bits=1, frac_bits=7)
pychop.backend("numpy")
quantize = pychop.Chopf(ibits=1, fbits=7)
stored = np.asarray(quantize(values), dtype=np.float32)
np.testing.assert_array_equal(stored, values)

# %%
# Accumulate left to right with an explicit dtype. Compare both prefixes
# with APyTypes, which keeps the full product and sum by default.
partial_sums = np.cumsum(stored * stored, dtype=np.float32)
print("Terms   APyTypes (exact)      PyChop / float32")
for length in (1024, 1025):
    prefix = fixed[:length]
    exact = prefix @ prefix
    print(f"{length:5}   {exact!s:<20}  {partial_sums[length - 1]!s}")

# %%
# The last product is exactly :math:`2^{-14}`, so the exact 1,025-term sum
# is 1024.00006103515625. The next binary32 value above 1024 is
# :math:`1024 + 2^{-13}`. The exact sum is halfway between them, so
# round-to-nearest, ties-to-even returns 1024. The inputs and products were
# all exact: it is the accumulator that loses the bit.
#
# This is a worst-case guarantee, not a limit on vector size. For example,
# 1,025 products all equal to one sum exactly to 1,025. For smaller inputs,
# even longer vectors are guaranteed exact if the sum of the absolute
# products, counted in product LSBs, does not exceed :math:`2^{24}`.
