"""
Fixed-point FFT: data or twiddle bits?
======================================

If we can afford two more bits, should we widen the data path or the
twiddle factors? We will vary the two word lengths independently in a
256-point fast Fourier transform (FFT) and measure the signal-to-noise
and distortion ratio (SNDR). We will also compare decimation in time
and decimation in frequency.
"""

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.colors import PowerNorm

import apytypes as apy

# %%
# Two formats, one butterfly
# --------------------------
# Both word lengths count bits **per real or imaginary component**:
#
# * ``data_bits`` includes one sign bit. The input and the output of every
#   stage use this format, with range :math:`[-1, 1)`.
# * ``twiddle_bits`` initially includes two integer bits (one for the sign) so the
#   rotation coefficients :math:`W_N^k = e^{-2\pi j k/N}` can represent
#   both +1 and -1 exactly.
#
# A radix-2 **decimation-in-time** (DIT) butterfly combines :math:`u` and
# :math:`v` into :math:`(u + Wv)/2` and :math:`(u - Wv)/2`. The upper half of each
# block, :math:`u`, goes straight to the adder and subtractor. We never
# multiply it by a table of ones. Only the lower half, :math:`v`, needs
# rotations.
#
# APyTypes keeps the full product and sum. The right shift moves the
# binary point; only the cast back to the data format rounds the
# butterfly output. Dividing by two at each of the :math:`\log_2 N` stages
# gives an overall factor of :math:`1/N`.


def twiddle_table(size, bits, int_bits):
    """Round at the requested precision, then saturate to the target range."""
    roots = np.exp(-2j * np.pi * np.arange(size // 2) / size)
    frac_bits = bits - int_bits
    # Keep room for +1 until the saturating cast, so it cannot wrap to -1.
    table = apy.fx(roots, int_bits=2, frac_bits=frac_bits)
    return table.cast(
        int_bits=int_bits, frac_bits=frac_bits, overflow=apy.OverflowMode.SAT
    )


# %%
# Rotations without multipliers
# -----------------------------
# The width-2 stage needs only +1. Width 4 needs +1 and :math:`-j`.
# Neither stage needs a twiddle table: pass +1 through unchanged and
# implement :math:`-j(a+jb)=b-ja` by swapping components and negating
# the original real part. Negation adds a bit so that even -1 can become
# +1. Sign-extend the other component to match before pairing their bits.


def rotate_minus_j(column):
    neg_real = -column.real
    imag = column.imag.cast(spec=neg_real)
    pairs = list(zip(imag.to_bits(), neg_real.to_bits(), strict=True))
    return apy.APyCFixedArray.from_bits(pairs, spec=neg_real)


def rotate(v, weights, bypass_trivial):
    """Rotate the lower half of each block, indexed by twiddle position."""
    half = v.shape[1]
    if half == 1:
        return v
    if half > 2 and not bypass_trivial:
        return v * weights

    # k=0 passes through; k=width/4 is a clockwise quarter-turn.
    quarter = half // 2
    turned = rotate_minus_j(v[:, quarter])
    if half == 2:
        rotated = v.cast(spec=turned)
    else:
        # Multiply only the two ranges between and after the trivial roots.
        first = v[:, 1:quarter] * weights[1:quarter]
        rotated = v.cast(spec=first)
        rotated[:, 1:quarter] = first
        rotated[:, quarter + 1 :] = v[:, quarter + 1 :] * weights[quarter + 1 :]
    rotated[:, quarter] = turned.cast(spec=rotated)
    return rotated


# %%
# Reversing the stage order
# -------------------------
# DIT starts with bit-reversed inputs and doubles the block width at each
# stage. **Decimation in frequency** (DIF) starts with natural-order inputs
# and halves the width from :math:`N` down to 2. Its butterfly forms the
# sum and difference **before** rotating the difference:
#
# .. math::
#
#    \mathrm{DIT}:\quad \left(\frac{u+Wv}{2},\frac{u-Wv}{2}\right)
#    \qquad
#    \mathrm{DIF}:\quad \left(\frac{u+v}{2},\frac{W(u-v)}{2}\right).
#
# Both compute the forward transform. In DIF the **last two stages** need
# no multipliers, and bit reversal restores natural bin order at the output.
# By default we round only after completing the butterfly. For the matrix
# comparison below, ``quantize_data=False`` lets the word length grow instead.


def bit_reverse(data, stages):
    """Reverse the index bits within each frame, keeping frames in order."""
    if stages == 1:
        return data
    frames = data.reshape((-1,) + (2,) * stages)
    return frames.transpose((0, *range(stages, 0, -1)))


def fixed_fft(
    samples,
    twiddle_bits,
    *,
    twiddle_int_bits=2,
    bypass_trivial=False,
    decimation="time",
    quantize_data=True,
):
    """Transform the last axis of an APyCFixedArray, returning the FFT divided by N."""
    size = samples.shape[-1]
    stages = size.bit_length() - 1
    if size < 2 or 2**stages != size:
        raise ValueError("The FFT length must be a power of two greater than one")

    if decimation == "time":
        data = bit_reverse(samples, stages)
        stage_order = range(1, stages + 1)
    elif decimation == "frequency":
        data = samples
        stage_order = range(stages, 0, -1)
    else:
        raise ValueError("decimation must be 'time' or 'frequency'")
    twiddles = twiddle_table(size, twiddle_bits, twiddle_int_bits)

    with apy.APyFixedCastContext(
        quantization=apy.QuantizationMode.TIES_EVEN, overflow=apy.OverflowMode.ERROR
    ):
        for stage in stage_order:
            width = 2**stage
            half = width // 2
            # Every N/width-th entry in the table is a root for this stage.
            weights = twiddles[:: size // width]
            # Each row holds one subtransform. Broadcast the weights over rows.
            blocks = data.reshape((-1, width))
            u = blocks[:, :half]
            v = blocks[:, half:]
            if decimation == "time":
                rotated = rotate(v, weights, bypass_trivial)
                upper, lower = u + rotated, u - rotated
            else:
                upper = u + v
                lower = rotate(u - v, weights, bypass_trivial)
            upper, lower = upper >> 1, lower >> 1
            if not quantize_data:
                # Retain every bit of both branches, including the scaling bit.
                blocks = apy.empty(
                    blocks.shape,
                    int_bits=max(upper.int_bits, lower.int_bits),
                    frac_bits=max(upper.frac_bits, lower.frac_bits),
                    force_complex=True,
                )
            blocks[:, :half] = upper.cast(spec=blocks)
            blocks[:, half:] = lower.cast(spec=blocks)
            data = blocks

    if decimation == "frequency":
        data = bit_reverse(data, stages)
    return data.reshape(samples.shape)


# %%
# Measuring SNDR
# --------------
# Reuse the same complex broadband samples for every comparison. The
# fixed seed makes the experiment repeatable. Change ``n_frames`` to see
# how averaging over more frames affects the SNDR estimates.
#
# Draw amplitude and phase independently from uniform distributions. Leave
# one LSB of the narrowest data format below unit amplitude so rounding
# both components still keeps the samples inside the unit circle.
data_widths = range(10, 23)
twiddle_widths = range(6, 21)
coefficient_bits = 12
rng = np.random.default_rng(42)
n_frames = 32
shape = (n_frames, 256)
max_amplitude = 1 - 2 ** (1 - min(data_widths))
amplitude = rng.uniform(0, max_amplitude, shape)
phase = rng.uniform(0, 2 * np.pi, shape)
samples = amplitude * np.exp(1j * phase)

# %%
# Quantize the input once and give all transforms the same samples. This excludes
# input quantization error from SNDR. First check scaling and bin order at
# high precision.
wide_input = apy.fx(samples, int_bits=1, bits=32)
reference = np.fft.fft(wide_input.to_numpy(), norm="forward")
for decimation in ("time", "frequency"):
    wide = fixed_fft(wide_input, twiddle_bits=32, decimation=decimation)
    np.testing.assert_allclose(wide.to_numpy(), reference, rtol=0, atol=1e-8)

# %%
# For this broadband signal, use the ideal output energy as the signal
# and the total squared error as noise and distortion. Average over all bins
# and frames **before** taking the logarithm. Recompute the reference for
# each data width and input level so the error measures only butterfly
# rounding and twiddle-factor quantization.
#
# .. math::
#
#    \mathrm{SNDR} = 10\log_{10}
#    \frac{\sum |X_{\mathrm{ref}}|^2}
#         {\sum |X_{\mathrm{fixed}}-X_{\mathrm{ref}}|^2}.


def output_powers(data_bits, twiddle_bits, level=1, **fft_options):
    inputs = apy.fx(level * samples, int_bits=1, bits=data_bits)
    ideal = np.fft.fft(inputs.to_numpy(), norm="forward")
    result = fixed_fft(inputs, twiddle_bits, **fft_options)
    error = result.to_numpy() - ideal
    return np.mean(abs(ideal) ** 2), np.mean(abs(error) ** 2)


def sndr(data_bits, twiddle_bits, level=1, **fft_options):
    signal, noise = output_powers(data_bits, twiddle_bits, level, **fft_options)
    return 10 * np.log10(signal / noise)


# %%
# Which word length limits the result?
# ------------------------------------
# Start with DIT. On the left only the data word length
# changes along a curve. On the right only the twiddle word length changes.
fig, (left, right) = plt.subplots(
    1, 2, figsize=(9, 4), sharey=True, layout="constrained"
)
fig.suptitle("SNDR of a 256-point fixed-point DIT FFT")

for t in (8, coefficient_bits, 16):
    left.plot(
        data_widths, [sndr(d, t) for d in data_widths], "o-", label=f"{t}-bit twiddles"
    )
for d in (12, 16, 20):
    right.plot(
        twiddle_widths,
        [sndr(d, t) for t in twiddle_widths],
        "o-",
        label=f"{d}-bit data",
    )

left.set(xlabel="Data word length (bits)", ylabel="SNDR (dB)", xticks=data_widths[::2])
right.set(xlabel="Twiddle word length (bits)", xticks=twiddle_widths[::2])
for ax in (left, right):
    ax.grid(alpha=0.25)
    ax.legend(loc="upper left", frameon=False)
plt.show()

# %%
# The curves flatten for different reasons. On the left, widening the
# data path reduces butterfly rounding error until twiddle quantization
# dominates. On the right, more precise twiddles cannot remove the
# rounding error introduced when storing each butterfly output.
#
# Where should the next two bits go?
# ----------------------------------
# Start with 16-bit data and 10-bit twiddles. Repeat the experiment with
# the input divided by eight, keeping the binary points and scaling fixed.
print("Data  Twiddles    Original    1/8 amplitude")
for d, t in ((16, 10), (18, 10), (16, 12)):
    print(f"{d:4}  {t:8}  {sndr(d, t):7.1f} dB      {sndr(d, t, 1 / 8):5.1f} dB")

# %%
# Compare each column with its first row. At the original level, widening
# the twiddles helps more. At the lower level, widening the data path
# helps more. The data rounding step is fixed in absolute units, so a
# smaller signal uses fewer steps. In contrast, the error from a
# quantized twiddle, :math:`(\hat W-W)v`, shrinks with the signal itself.
# These crossover points depend on the FFT length and scaling schedule.

# %%
# Can we use just one integer bit for twiddles?
# ---------------------------------------------
# At the same total width :math:`B`, using only the sign bit to the left
# of the binary point gives one more fractional bit. The price is that
# -1 still fits but +1 does not. Saturation replaces +1 with
# :math:`1-2^{-(B-1)}`. This also handles components just below +1 that
# round up to it. For example, with eight bits the largest positive
# coefficient is 127/128, not 1.
table = twiddle_table(256, bits=8, int_bits=1)
print("Stored W[0]:", table.to_numpy()[0])

# %%
# All three designs skip the multipliers at widths 2 and 4. At larger
# widths, the first two designs use the table for the entire lower half.
# The third bypasses +1 and implements :math:`-j` by swapping and negating
# in **every** stage. We identify these rotations by index, not by their
# rounded values: a nearby rotation can also have a saturated real part.
formats = (
    ("2 integer bits, exact +1", 2, False),
    ("1 integer bit, saturated +1", 1, False),
    ("1 integer bit, bypass +1", 1, True),
)

# %%
# Does reversing the stages change SNDR?
# --------------------------------------
# For this 256-point FFT, DIT skips the multipliers in stages 1 and 2,
# while DIF skips them in stages 7 and 8. The scaling and rounding rules
# are the same. Sweep the data width with 12-bit twiddles, then sweep
# the twiddle width with 20-bit data.
#
# Each color represents one twiddle format. Filled circles show DIT and
# open squares show DIF. Where the markers overlap, read the difference
# below: positive values favor DIT and negative values favor DIF.


def plot_sweep(axes, widths, bit_pairs):
    top, bottom = axes
    results = {}
    for i, (label, int_bits, bypass) in enumerate(formats):
        color = f"C{i}"
        for method in ("time", "frequency"):
            results[label, method] = np.array(
                [
                    sndr(
                        d,
                        t,
                        decimation=method,
                        twiddle_int_bits=int_bits,
                        bypass_trivial=bypass,
                    )
                    for d, t in bit_pairs
                ]
            )
        dit = results[label, "time"]
        dif = results[label, "frequency"]
        top.plot(widths, dit, "o-", color=color, ms=4, label=f"DIT: {label}")
        top.plot(
            widths, dif, "s--", color=color, ms=7, mfc="none", label=f"DIF: {label}"
        )
        bottom.plot(widths, dit - dif, color=color)

    bottom.axhline(0, color="0.4", lw=1, zorder=0)
    bottom.set_xticks(widths[::2])
    for ax in axes:
        ax.grid(alpha=0.25)
    return results


fig, axes = plt.subplots(
    2,
    2,
    figsize=(10, 6.5),
    sharex="col",
    sharey="row",
    height_ratios=(3, 1),
    layout="constrained",
)
data_sweep = plot_sweep(
    axes[:, 0], data_widths, [(d, coefficient_bits) for d in data_widths]
)
twiddle_sweep = plot_sweep(
    axes[:, 1], twiddle_widths, [(20, t) for t in twiddle_widths]
)
axes[0, 0].set(title=f"{coefficient_bits}-bit twiddles", ylabel="SNDR (dB)")
axes[0, 1].set_title("20-bit data")
axes[1, 0].set(xlabel="Data word length (bits)", ylabel="DIT $-$ DIF (dB)")
axes[1, 1].set_xlabel("Twiddle word length (bits)")
fig.legend(
    *axes[0, 0].get_legend_handles_labels(),
    loc="outside lower center",
    ncols=3,
    frameon=False,
)
plt.show()

# %%
# At short data widths the three formats give nearly the same SNDR.
# As the data path widens, twiddle errors become visible. The table
# compares the two orders at the intersection of the sweeps and again
# at the widest twiddle setting, keeping the data width at 20 bits.
print("Twiddle format                   Bits    DIT (dB)    DIF (dB)")
for t in (coefficient_bits, 20):
    index = twiddle_widths.index(t)
    for label, _, _ in formats:
        dit = twiddle_sweep[label, "time"][index]
        dif = twiddle_sweep[label, "frequency"][index]
        print(f"{label:32} {t:4}  {dit:10.2f}  {dif:10.2f}")

# %%
# Compare the two one-integer-bit designs within each column. Any
# difference comes from the treatment of +1: :math:`-j` is already
# exactly representable in both formats.
#
# The gap between DIT and DIF is most visible when butterfly rounding
# dominates. With ideal twiddles the two algorithms agree in exact
# arithmetic, but in a fixed-width implementation they round
# different intermediate values. DIF ends by rounding sums and differences
# of already quantized samples, whereas DIT rotates before the final addition.

# %%
# Isolating coefficient quantization
# ----------------------------------
# How much error comes from the twiddle table alone? Remove data rounding
# and the FFT is a linear map again. Its matrix :math:`\widehat F` can be
# compared directly with the ideal DFT matrix, including the same scaling:
#
# .. math::
#
#    F_{k,n} = \frac{1}{N} e^{-2\pi jkn/N}, \qquad E = \widehat F - F.
#
# Column :math:`n` is the response to a unit impulse at input :math:`n`.
# Use two integer bits so that +1 is exact. Each **row** of the identity
# is one frame, so transpose the batch of outputs to put the responses
# in columns. No random input or choice of data word length is needed.
size = samples.shape[-1]
basis = apy.identity(size, int_bits=2, frac_bits=0, force_complex=True)


def fft_matrix(decimation, int_bits, bypass):
    return fixed_fft(
        basis,
        coefficient_bits,
        twiddle_int_bits=int_bits,
        bypass_trivial=bypass,
        decimation=decimation,
        quantize_data=False,
    ).T


# %%
# Once stored, each twiddle component is an integer times a power of two.
# APyTypes keeps full products and sums, and division by two moves the
# binary point. Widening the stage buffers therefore gives the **exact
# matrix for the stored coefficients**, even when a component needs more
# than 64 bits. Convert the matrix to floating point only when comparing
# it with the numerical reference.
#
# The DIF butterfly transposes the DIT butterfly, and the stages occur in
# reverse order. With the same twiddles, the complete matrices must also
# be transposes, not conjugate transposes. Check this in fixed point.
# Since the ideal DFT matrix is symmetric, transposition just exchanges
# the axes of the error map and preserves the Frobenius norm.
#
# Measure the relative error over **all** entries, not just the largest:
#
# .. math::
#
#    \epsilon_F = \frac{\lVert E\rVert_F}{\lVert F\rVert_F},
#    \qquad \lVert E\rVert_F^2 = \sum_{k,n} |E_{k,n}|^2.
#
# Here :math:`\lVert F\rVert_F=1` because all :math:`N^2` entries have
# magnitude :math:`1/N`. For uncorrelated, zero-mean input samples of equal
# variance, :math:`\epsilon_F^2` is the ratio of expected error energy to
# expected ideal output energy. Thus :math:`-20\log_{10}\epsilon_F` predicts
# the coefficient-only SNDR without averaging over random frames.
ideal = np.fft.fft(np.eye(size), axis=0, norm="forward")
ideal_norm = np.linalg.norm(ideal, "fro")  # codespell:ignore fro
errors = {}
relative_errors = {}
print(f"{coefficient_bits}-bit twiddles, no data rounding")
print("Twiddle format                Relative Frobenius error    SNDR (dB)")
for label, int_bits, bypass in formats:
    dit = fft_matrix("time", int_bits, bypass)
    dif = fft_matrix("frequency", int_bits, bypass)
    assert dit.is_identical(dif.T)
    error = dit.to_numpy() - ideal
    relative = np.linalg.norm(error, "fro") / ideal_norm  # codespell:ignore fro
    print(f"{label:27} {relative:25.3e} {-20 * np.log10(relative):12.2f}")
    errors[label] = abs(error)
    relative_errors[label] = relative

# %%
# Each cell shows the magnitude of the complex error for one input
# sample and output bin, as a percentage of the ideal magnitude :math:`1/N`.
# A shared square-root color scale makes smaller errors easier to see.
# The plots below the maps isolate the first row, the DC bin.
fig, axes = plt.subplots(
    2,
    3,
    figsize=(11, 5.4),
    sharex=True,
    sharey="row",
    height_ratios=(3, 1),
    layout="constrained",
)
limit = 100 * size * max(values.max() for values in errors.values())
norm = PowerNorm(gamma=0.5, vmin=0, vmax=limit)
edges = np.arange(size + 1) - 0.5
for i, (label, values) in enumerate(errors.items()):
    top, bottom = axes[:, i]
    percent = 100 * size * values
    mesh = top.pcolormesh(
        edges, edges, percent, cmap="viridis", norm=norm, rasterized=True
    )
    top.set(title=label, aspect="equal")
    bottom.plot(percent[0], color=f"C{i}", lw=1)
    bottom.set(xlabel="Input sample $n$", xticks=range(0, size, size // 4))
    bottom.grid(alpha=0.25)
axes[0, 0].invert_yaxis()
axes[0, 0].set_ylabel("Output bin $k$")
axes[1, 0].set_ylabel("DC error (%)")
fig.suptitle(f"DIT matrix error with {coefficient_bits}-bit twiddles")
fig.colorbar(mesh, ax=axes[0], label="Entrywise error (%)")
plt.show()

# %%
# Ideally every input contributes :math:`1/N` to the DC bin.
# In the middle panel, some paths encounter the saturated
# approximation to +1 repeatedly, so their contributions are too small.
# Bypassing +1 restores the entire DC row. The Frobenius norm accounts
# for these errors together with the errors in all other bins.

# %%
# Where do the data width sweeps level off?
# ------------------------------------------
# The first row of the Frobenius table predicts the plateau of the
# 12-bit twiddle curve in the first DIT plot. In the later DIT/DIF
# comparison, each row predicts the plateau of **both** curves of its
# color. Widening the data path reduces rounding error but leaves the
# twiddle table unchanged.
#
# Zoom in on the wide end of that same sweep. The dashed horizontal
# lines are the table predictions, not fits to the measured points.
# Circles show DIT and open squares show DIF. With finitely many frames,
# the measured plateaus can lie slightly above or below the predictions.
fig, ax = plt.subplots(figsize=(8, 4.5), layout="constrained")
zoom = slice(-7, None)
for i, (label, relative) in enumerate(relative_errors.items()):
    color = f"C{i}"
    limit_db = -20 * np.log10(relative)
    ax.axhline(limit_db, color=color, ls="--", lw=1)
    ax.text(
        1.01,
        limit_db,
        f"{limit_db:.2f} dB",
        transform=ax.get_yaxis_transform(),
        color=color,
        va="center",
    )
    ax.plot(
        data_widths[zoom],
        data_sweep[label, "time"][zoom],
        "o-",
        color=color,
        ms=4,
        label=label,
    )
    ax.plot(
        data_widths[zoom],
        data_sweep[label, "frequency"][zoom],
        "s:",
        color=color,
        mfc="none",
        ms=7,
    )

ax.set(
    title=f"Measured SNDR and Frobenius limits with {coefficient_bits}-bit twiddles",
    xlabel="Data word length (bits)",
    ylabel="SNDR (dB)",
    xticks=data_widths[zoom],
)
ax.grid(alpha=0.25)
ax.legend(loc="lower right", frameon=False)
plt.show()

# %%
# Combining data rounding and coefficient error
# ---------------------------------------------
# Why does widening the data path help more at low signal levels? Let
# :math:`S` be the RMS amplitude per **ideal output bin**, so the signal
# power is :math:`S^2`. For the same quantized input :math:`x` as before,
# split the output error into two terms:
#
# .. math::
#
#    y_{\mathrm{fixed}} - Fx =
#    \underbrace{(\widehat F-F)x}_{c\,\text{ (coefficient error)}} +
#    \underbrace{(y_{\mathrm{fixed}}-\widehat F x)}_{q\,\text{ (data rounding)}}.
#
# Write :math:`Q=\mathbb E|q|^2`, averaging over bins and input frames.
# The total error power is :math:`\mathbb E|c|^2 + Q +
# 2\operatorname{Re}\mathbb E[c\,q^*]`. For the white input model above,
# :math:`\mathbb E|c|^2=\epsilon_F^2 S^2`. If the cross term is negligible,
# the **linear** signal-to-noise and distortion ratio is therefore
#
# .. math::
#
#    \mathrm{SNDR}_{\mathrm{lin}} \approx
#    \frac{S^2}{Q + \epsilon_F^2 S^2}
#    = \frac{1}{Q/S^2 + \epsilon_F^2}.
#
# The two error powers are equal at :math:`S=\sqrt{Q}/\epsilon_F`.
# Below this level, increasing the signal makes the fixed rounding step
# less significant. Above it, coefficient error grows with the signal,
# so SNDR approaches :math:`-20\log_{10}\epsilon_F` dB.
#
# Estimating the rounding power for DIT
# ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
# For :math:`B` data bits the step is :math:`\Delta=2^{1-B}`. Model each
# real and imaginary rounding error as independent and uniform between
# :math:`-\Delta/2` and :math:`\Delta/2`. Each stage then adds
# :math:`2\Delta^2/12` of noise power per complex output. A later scaled
# butterfly combines two independent errors with weights of magnitude
# approximately 1/2, halving their power. Summing over the stages gives
#
# .. math::
#
#    Q \approx \frac{\Delta^2}{6}
#    \sum_{r=0}^{\log_2 N - 1} 2^{-r}
#    = \frac{\Delta^2}{3}\left(1-\frac{1}{N}\right).
#
# Compare this estimate with DIT using the first twiddle format (two
# integer bits). The model uses the measured ideal signal power, but
# neither error term is fitted to the measured SNDR.
epsilon_f = relative_errors[formats[0][0]]
levels_db = np.arange(-48, 1, 3)
fig, ax = plt.subplots(figsize=(8, 4.5), layout="constrained")
for i, bits in enumerate((18, 20)):
    delta = 2 ** (1 - bits)
    rounding_power = delta**2 / 3 * (1 - 1 / size)
    signal, noise = np.array(
        [
            output_powers(bits, coefficient_bits, level=10 ** (db / 20))
            for db in levels_db
        ]
    ).T
    predicted = signal / (rounding_power + epsilon_f**2 * signal)
    ax.plot(
        levels_db, 10 * np.log10(predicted), color=f"C{i}", label=f"{bits}-bit model"
    )
    ax.plot(
        levels_db,
        10 * np.log10(signal / noise),
        "o",
        color=f"C{i}",
        mfc="none",
        label=f"{bits}-bit measured",
    )

ax.axhline(-20 * np.log10(epsilon_f), color="0.35", ls="--", label="Coefficient limit")
ax.set(
    title=f"DIT with {coefficient_bits}-bit twiddles and two integer bits",
    xlabel="Input level relative to the original signal (dB)",
    ylabel="SNDR (dB)",
)
ax.grid(alpha=0.25)
ax.legend(frameon=False)
plt.show()

# %%
# Each additional fractional bit halves the step and quarters the modeled
# rounding power, but leaves the coefficient limit unchanged. The model
# is less reliable for very small signals, correlated rounding errors or
# inputs such as a single tone. For a specific input, use the actual
# coefficient error :math:`Ex` rather than the white-input average.
