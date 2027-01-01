"""
Stochastic rounding in repeated accumulation
============================================

Start at 1 and add a quarter of the distance to the next binary16
number. Repeat 1,024 times. The exact sum is 1.25, yet rounding to
nearest leaves the accumulator at 1. Can random rounding recover the
missing increments?
"""

import matplotlib.pyplot as plt
import numpy as np

import apytypes as apy

# %%
# Why the accumulator stalls
# --------------------------
# Binary16 has ten stored mantissa bits. Between 1 and 2, one unit in
# the last place (ULP) is :math:`2^{-10}`. Our increment :math:`2^{-12}`
# is exactly representable on its own. It disappears when we round the
# **sum**, not when we create the increment.
one = apy.fp(1, exp_bits=5, man_bits=10)
ulp = 2**-10
increment = apy.fp(ulp / 4, spec=one)
with apy.APyFloatQuantizationContext(apy.QuantizationMode.TIES_EVEN):
    print("Increment:", float(increment))
    print("Rounded sum:", float(one + increment))

# %%
# Three ways to round the same sum
# ---------------------------------
# Each addition either leaves the accumulator unchanged or advances it
# by one ULP. Even if every addition rounds up, the accumulator cannot
# reach 2 before the last step, so the spacing stays constant.
#
# * **Nearest** always chooses the lower neighbor.
# * **Weighted stochastic** chooses the upper neighbor with probability
#   1/4. The expected increment is therefore exactly one quarter ULP.
# * **Equal stochastic** chooses each neighbor with probability 1/2.
#   Here the expected increment is twice as large as it should be.
#
# Each row is a separate trial. APyTypes rounds each running sum in
# binary16. Seed the context once per experiment, not once per addition.
# Convert to NumPy only after accumulating, for statistics and plotting.
n_steps = 1024
n_trials = 1024
terms = apy.full((n_trials, n_steps + 1), increment)
terms[:, 0] = one

with apy.APyFloatQuantizationContext(apy.QuantizationMode.TIES_EVEN):
    nearest = terms[0].cumsum().to_numpy()
with apy.APyFloatQuantizationContext(apy.QuantizationMode.STOCH_WEIGHTED, seed=42):
    weighted = terms.cumsum(axis=1).to_numpy()
with apy.APyFloatQuantizationContext(apy.QuantizationMode.STOCH_EQUAL, seed=42):
    equal = terms.cumsum(axis=1).to_numpy()

steps = np.arange(n_steps + 1)
exact = 1 + steps * float(increment)
print("Exact final sum:       ", exact[-1])
print("Nearest:               ", nearest[-1])
print("Weighted trial mean:   ", weighted[:, -1].mean())
print("Equal trial mean:      ", equal[:, -1].mean())

# %%
# An unbiased mean is not an exact result
# ---------------------------------------
# Under independent weighted rounding, the number of upward steps is
# binomial with :math:`n=1024` and :math:`p=1/4`. Its standard deviation
# is :math:`\sqrt{np(1-p)}` ULPs. Compare this prediction with the spread
# of the individual trials, rather than the error of their mean.
p = float(increment) / ulp
sigma = np.sqrt(n_steps * p * (1 - p))
errors = (weighted[:, -1] - exact[-1]) / ulp
print(f"Predicted standard deviation: {sigma:.2f} ULPs")
print(f"Observed standard deviation:  {errors.std():.2f} ULPs")

fig, (paths, spread) = plt.subplots(1, 2, figsize=(10, 4), layout="constrained")
paths.plot(steps, weighted[:5].T, color="C0", alpha=0.25, lw=1)
paths.plot(steps, weighted.mean(axis=0), color="C0", lw=3, label="Weighted mean")
paths.plot(steps, exact, "k--", label="Exact")
paths.plot(steps, equal.mean(axis=0), color="C1", label="Equal mean")
paths.plot(steps, nearest, color="C2", label="Nearest")
paths.set(title="Binary16 accumulation", xlabel="Additions", ylabel="Running sum")
paths.legend(frameon=False)

bins = np.arange(errors.min() - 0.5, errors.max() + 1.5)
spread.hist(errors, bins=bins, color="C0", alpha=0.75)
spread.axvline(0, color="black", ls="--", label="Exact sum")
spread.set(
    title="Weighted stochastic rounding", xlabel="Final error (ULPs)", ylabel="Trials"
)
spread.legend(frameon=False)
plt.show()

# %%
# The faint lines show individual weighted trials. Averaging more trials
# reduces the uncertainty of the mean, but it does not narrow the
# distribution of a single run. Randomness alone is not enough: the
# probabilities must reflect the distances to the two neighbors.
