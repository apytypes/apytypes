"""
IIR limit cycles
================

Can a stable filter keep oscillating with no input? Give a first-order
infinite impulse response (IIR) filter a unit impulse, then feed it zeros.
We will change only the rounding rule used to store its state.
"""

import matplotlib.pyplot as plt
import numpy as np

import apytypes as apy

# %%
# A pole at -3/4
# --------------
# The filter starts at rest and obeys
# :math:`y[n] = x[n] - (3/4)y[n-1]`. The impulse sets :math:`y[0]=1`.
# From then on, the exact response alternates in sign and loses a quarter
# of its magnitude at each step. The coefficient is exactly representable
# with two fractional bits, so there is no coefficient error.
n = np.arange(24)
pole = apy.fx(-0.75, int_bits=1, frac_bits=2)
reference = (-0.75) ** n

# %%
# Rounding inside the feedback loop
# ---------------------------------
# APyTypes keeps the full product by default. To model a state register,
# cast the product back to the register format **before** using it in the
# next iteration. Casting the output only for plotting would leave the
# feedback path unquantized.


def impulse_response(frac_bits, mode):
    state = apy.fx(1, int_bits=2, frac_bits=frac_bits)
    samples = apy.zeros(n.shape, spec=state)
    samples[0] = state
    for i in range(1, len(n)):
        state = (pole * state).cast(spec=state, quantization=mode)
        samples[i] = state
    return samples.to_numpy()


frac_bits = 4
lsb = 2.0**-frac_bits
nearest = impulse_response(frac_bits, apy.QuantizationMode.TIES_EVEN)
toward_zero = impulse_response(frac_bits, apy.QuantizationMode.TO_ZERO)

fig, (response, tail) = plt.subplots(1, 2, figsize=(8, 3.5), layout="constrained")
for ax, scale in ((response, 1), (tail, lsb)):
    ax.axhline(0, color="0.8")
    ax.plot(n, reference / scale, "--", color="0.3", label="Exact")
    ax.plot(n, nearest / scale, "o-", ms=4, label="Nearest, ties to even")
    ax.plot(n, toward_zero / scale, "s-", ms=3, label="Toward zero")
    ax.set_xlabel("Sample index")

response.set(title="Impulse response", ylabel="Output")
response.legend(frameon=False, fontsize="small")
tail.set(
    title="After the transient",
    xlim=(9.5, 23.5),
    ylim=(-2.5, 2.5),
    ylabel="Output (LSBs)",
)
plt.show()

# %%
# Why exactly two LSBs?
# ---------------------
# One least significant bit (LSB) is :math:`2^{-4}`. In LSBs, the state
# eventually reaches +2. Multiplying by -3/4 gives -1.5, which rounds to
# -2 because it is even. The next product is +1.5, which rounds back to
# +2. This repeating pair is a **zero-input limit cycle**. Rounding toward
# zero instead strictly decreases every nonzero magnitude in this filter.
print("Nearest, ties to even (LSBs):", nearest[-6:] / lsb)
print("Toward zero (LSBs):          ", toward_zero[-6:] / lsb)

# %%
# Does a wider register eliminate the cycle?
# ------------------------------------------
# Give each response enough time to settle. The oscillation still spans
# two LSBs on either side of zero, but each extra fractional bit halves its
# amplitude in the original units.
for bits in (4, 6, 8):
    result = impulse_response(bits, apy.QuantizationMode.TIES_EVEN)
    amplitude = abs(result[-1])
    print(f"{bits} fractional bits: {amplitude} ({amplitude * 2**bits:g} LSBs)")
