"""
Data quantization in a fixed-point CORDIC
=========================================

A CORDIC (coordinate rotation digital computer) can compute sine and
cosine using shifts and additions. What changes if we round the data
registers toward zero rather than toward negative infinity? We will
keep the rotation decisions identical and compare both with rounding
to nearest, ties to even.
"""

import matplotlib.pyplot as plt
import numpy as np

import apytypes as apy

# %%
# Decide which way to turn
# ------------------------
# Start on the positive real axis. At iteration :math:`i`, turn by
# :math:`\arctan(2^{-i})` toward the target angle. We restrict targets to
# :math:`[-\pi/2, \pi/2]` so no quadrant reduction is needed.
#
# Compute all directions in advance using NumPy. Each array holds one
# direction per target angle. This keeps angle-table and angle-register
# quantization out of the comparison.
iterations = 16
angles = np.linspace(-np.pi / 2, np.pi / 2, 513)
residual = angles.copy()
directions = []
gain = 1.0
for i in range(iterations):
    direction = np.where(residual >= 0, 1, -1)
    directions.append(apy.fx(direction, int_bits=2, frac_bits=0))
    residual -= direction * np.arctan(2.0**-i)
    gain *= np.hypot(1, 2.0**-i)

# %%
# Round the data registers
# ------------------------
# Given direction :math:`d_i \in \{-1, +1\}`, the unrounded update is
#
# .. math::
#
#    x_{i+1} = x_i - d_i 2^{-i} y_i, \qquad
#    y_{i+1} = y_i + d_i 2^{-i} x_i.
#
# This scales the vector by :math:`\sqrt{1+2^{-2i}}` as it rotates.
# Start at the reciprocal of the total gain to compensate. For a given
# width, all modes start with the same quantized initial value.
#
# Multiplication by a direction just selects addition or subtraction.
# In APyTypes, shifting moves the binary point without discarding bits.
# Cast **after** each addition to model the register write. Both updates
# must use the old coordinates, not the newly rounded value of :math:`x`.


def cordic(frac_bits, mode):
    x = apy.full(angles.shape, 1 / gain, int_bits=2, frac_bits=frac_bits)
    y = apy.zeros_like(x)
    with apy.APyFixedCastContext(quantization=mode, overflow=apy.OverflowMode.ERROR):
        for i, d in enumerate(directions):
            next_x = x - d * (y >> i)
            next_y = y + d * (x >> i)
            x = next_x.cast(spec=x)
            y = next_y.cast(spec=y)
    return x.to_numpy() + 1j * y.to_numpy()


# %%
# Bias and accuracy
# -----------------
# At a fixed width, plot the signed sine error in least significant
# bits (LSBs). Then vary the width and measure the root mean square
# (RMS) distance between the computed vector and the ideal point on
# the unit circle. This second measure includes both coordinates.
#
# Even with exact coordinates and perfect gain compensation, the final
# angle differs from the target by the residual after the last iteration.
# Use this angle error alone as a reference for the width sweep.
modes = (
    ("Toward negative infinity", apy.QuantizationMode.TO_NEG, "o"),
    ("Toward zero", apy.QuantizationMode.TO_ZERO, "."),
    ("Nearest, ties to even", apy.QuantizationMode.TIES_EVEN, "+"),
)
reference = np.exp(1j * angles)
angle_error = np.exp(1j * (angles - residual)) - reference
widths = range(8, 25)
frac_bits = 12


def rms(error):
    return np.sqrt(np.mean(abs(error) ** 2))


fig, (bias, accuracy) = plt.subplots(1, 2, figsize=(10, 4), layout="constrained")
bias.axhline(0, color="0.6", lw=1)
print("Rounding mode               Mean sine error (LSBs)")
for label, mode, marker in modes:
    errors = [cordic(bits, mode) - reference for bits in widths]
    sine_error = errors[widths.index(frac_bits)].imag * 2**frac_bits
    print(f"{label:27} {sine_error.mean():+10.3f}")
    bias.plot(np.degrees(angles), sine_error, marker, ms=3, mfc="none", mew=0.8)
    accuracy.semilogy(
        widths, [rms(error) for error in errors], marker=marker, mfc="none", label=label
    )

accuracy.axhline(rms(angle_error), color="0.3", ls="--", label="Angle error only")
bias.set(
    title=f"Sine with {frac_bits} fractional bits",
    xlabel="Target angle (degrees)",
    xticks=[-90, -45, 0, 45, 90],
    ylabel="Signed sine error (LSBs)",
)
accuracy.set(
    title=f"Sine and cosine after {iterations} iterations",
    xlabel="Fractional bits per coordinate",
    ylabel="RMS vector error",
    xticks=widths[::2],
)
accuracy.legend(frameon=False)
for ax in (bias, accuracy):
    ax.grid(alpha=0.25)
plt.show()

# %%
# Rounding toward negative infinity pushes the sine error downward for
# both signs. Rounding toward zero tends to make negative sines too
# positive and positive sines too negative. For positive register values,
# the two modes round the same way, so many points overlap. The opposite
# signs of the errors for rounding toward zero largely cancel in the mean,
# but not in the RMS error. Rounding to nearest reduces the error on both
# sides.
#
# Once the curves approach the dashed line, widening the registers alone
# buys little. Increasing the iteration count reduces the residual angle,
# provided the data registers can still resolve the smaller updates.
