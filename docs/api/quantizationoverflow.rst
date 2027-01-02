Quantization and overflow handling
==================================

Quantization modes
------------------

Compare the same modes for :ref:`fixed-point quantization <fixed-quantization>`
and :ref:`floating-point quantization <float-quantization>`.

.. _fixed-quantization:

Fixed-point
~~~~~~~~~~~

The following figure illustrates the effect of the different quantization modes
on quantizing a fixed-point number with three fractional bits to none.
Red dots mark integers, yellow dots mark midpoints between integers (ties),
and blue dots mark the remaining inputs. Each histogram shows the signed error
:math:`x - Q(x)`, with a red line marking its mean. For uniformly spaced
inputs like these, the mean error approaches half a unit for
:attr:`~apytypes.QuantizationMode.TRN` and minus half a unit for
:attr:`~apytypes.QuantizationMode.TRN_INF` as more fractional bits are discarded.

For :ref:`stochastic-rounding`, each non-integer input has two possible
outputs. The area of each dot is proportional to its probability. The
histograms weight both outcomes by their probabilities rather than showing
a single random trial.

.. themed-plot:: quantization
   :alt: Fixed-point quantization and error distributions for all 15 modes.

.. autoclass:: apytypes.QuantizationMode

   .. autoattribute:: RND

      Round to nearest, ties toward positive infinity.

   .. themed-plot:: RND
      :alt: Illustration of round to nearest, ties toward positive infinity

   .. autoattribute:: RND_CONV

      Round to nearest, ties to even.

   .. themed-plot:: RND_CONV
      :alt: Illustration of round to nearest, ties to even

   .. autoattribute:: RND_CONV_ODD

      Round to nearest, ties to odd.

   .. themed-plot:: RND_CONV_ODD
      :alt: Illustration of round to nearest, ties to odd

   .. autoattribute:: RND_INF

      Round to nearest, ties away from zero.

   .. themed-plot:: RND_INF
      :alt: Illustration of round to nearest, ties away from zero

   .. autoattribute:: RND_MIN_INF

      Round to nearest, ties toward negative infinity.

   .. themed-plot:: RND_MIN_INF
      :alt: Illustration of round to nearest, ties toward negative infinity

   .. autoattribute:: RND_ZERO

      Round to nearest, ties towards zero.

   .. themed-plot:: RND_ZERO
      :alt: Illustration of round to nearest, ties toward zero

   .. autoattribute:: TRN

      Round towards negative infinity (truncation).

      Implementation: remove additional bits.

   .. themed-plot:: TRN
      :alt: Illustration of rounding towards negative infinity (truncation)

   .. autoattribute:: TRN_INF

      Round towards positive infinity.

   .. themed-plot:: TRN_INF
      :alt: Illustration of rounding towards positive infinity

   .. autoattribute:: TRN_ZERO

      Round towards zero (unbiased magnitude truncation).

   .. themed-plot:: TRN_ZERO
      :alt: Illustration of round towards zero (unbiased magnitude truncation)

   .. autoattribute:: TRN_AWAY

      Round away from zero.

   .. themed-plot:: TRN_AWAY
      :alt: Illustration of round away from zero

   .. autoattribute:: TRN_MAG

      Fixed-point magnitude truncation (add sign-bit).

   .. themed-plot:: TRN_MAG
      :alt: Illustration of magnitude truncation

   .. autoattribute:: JAM

      Jamming/von Neumann rounding.

   .. themed-plot:: JAM
      :alt: Illustration of jamming/von Neumann rounding

   .. autoattribute:: JAM_UNBIASED

      Unbiased jamming/von Neumann rounding.

   .. themed-plot:: JAM_UNBIASED
      :alt: Illustration of unbiased jamming/von Neumann rounding

   .. autoattribute:: STOCH_WEIGHTED

      Round to either adjacent representable value, favouring the closer one.
      Exact values are unchanged. When rounding to integers, :math:`1.25` rounds
      to :math:`1` with probability :math:`3/4` and to :math:`2` with probability
      :math:`1/4`.
      See :ref:`stochastic-rounding` for details.

   .. themed-plot:: STOCH_WEIGHTED
      :alt: Larger dots mark the closer integer. The error distribution peaks at zero.

   .. autoattribute:: STOCH_EQUAL

      Round to either adjacent representable value with equal probability.
      Exact values are unchanged. When rounding to integers, :math:`1.25`
      rounds to :math:`1` or :math:`2` with probability :math:`1/2` each.
      See :ref:`stochastic-rounding` for details.

   .. themed-plot:: STOCH_EQUAL
      :alt: Equal-sized dots show the two equally likely outcomes for each non-integer input.

   Aliases
   -------

   .. autoattribute:: TO_NEG

      Fixed-point truncation. Round towards negative infinity. Alias for :attr:`TRN`.

   .. autoattribute:: TO_POS

      Round towards positive infinity. Alias for :attr:`TRN_INF`.

   .. autoattribute:: TO_ZERO

      Unbiased magnitude truncation. Round towards zero. Alias for :attr:`TRN_ZERO`.

   .. autoattribute:: TO_AWAY

      Round away from zero. Alias for :attr:`TRN_AWAY`.

   .. autoattribute:: TIES_POS

      Fixed-point rounding. Round to nearest, ties toward positive infinity. Alias for :attr:`RND`.

   .. autoattribute:: TIES_EVEN

      Unbiased fixed-point rounding. Round to nearest, ties to even. Alias for :attr:`RND_CONV`.

   .. autoattribute:: TIES_ODD

      Alternate unbiased fixed-point rounding. Round to nearest, ties to odd. Alias for :attr:`RND_CONV_ODD`.

   .. autoattribute:: TIES_AWAY

      Round to nearest, ties away from zero. Alias for :attr:`RND_INF`.

   .. autoattribute:: TIES_NEG

      Round to nearest, ties toward negative infinity. Alias for :attr:`RND_MIN_INF`.

   .. autoattribute:: TIES_ZERO

      Round to nearest, ties toward zero. Alias for :attr:`RND_ZERO`.

   .. _stochastic-rounding:

   Stochastic rounding
   ~~~~~~~~~~~~~~~~~~~

   In stochastic rounding, a value between two adjacent
   representable numbers is rounded up or down according to

   .. math::

      \operatorname{round}(x) =
      \begin{cases}
         \lceil x \rceil, & \text{with probability } q(x),\\
         \lfloor x \rfloor, & \text{with probability } 1 - q(x).
      \end{cases}

   Here, :math:`\lceil x \rceil` is the smallest representable number greater than
   :math:`x`, and :math:`\lfloor x \rfloor` is the greatest representable number
   smaller than :math:`x`. With :attr:`QuantizationMode.STOCH_EQUAL`, the two
   outcomes have equal probability:

   .. math::

      q(x) = 1 - q(x) = 0.5.

   With :attr:`QuantizationMode.STOCH_WEIGHTED`, the probability is weighted by the
   relative distance to the two representable numbers:

   .. math::

      q(x) =
      \frac{x - \lfloor x \rfloor}
         {\lceil x \rceil - \lfloor x \rfloor}.

   The seed used in stochastic rounding can be set with
   :func:`apytypes.set_fixed_quantization_seed` or
   :func:`apytypes.set_float_quantization_seed`, for reproducibility.
   The seed is otherwise initialized randomly.
   APyTypes currently uses the Mersenne Twister generator ``std::mt19937_64``
   from the C++ standard library.

.. _float-quantization:

Floating-point
~~~~~~~~~~~~~~

The overview shows how each :class:`~apytypes.QuantizationMode` rounds
floating-point numbers from three mantissa bits to one, keeping three
exponent bits. It includes every source value with :math:`0.5 \leq |x| < 4`.
The grey strip marks the omitted range around zero.

The green line shows :math:`Q(x) = x`. Red dots mark inputs that are exactly
representable in the target format, yellow dots mark midpoints, and blue
dots mark the remaining inputs. For :ref:`stochastic-rounding`, both possible
outputs are shown for each inexact input. The area of each dot is proportional
to its probability.

Unlike fixed-point numbers, floating-point numbers are not evenly spaced.
To compare errors across exponents, the histograms show :math:`x - Q(x)` in
units in the last place (ULPs) of the target format at :math:`x`. Each input
has equal weight. The dashed red line marks the mean signed error.

.. themed-plot:: float_quantization
   :alt: Floating-point quantization and error distributions for all 15 modes.

The individual plots reduce the mantissa from five bits to two. The top row
shows positive inputs and the bottom row shows negative inputs. One ULP is
:math:`0.25` for :math:`1 \leq |x| < 2` and :math:`0.5` for
:math:`2 \leq |x| < 4` (shaded blue). The upper-right plot in each row shows
the signed error before scaling by the local ULP.

RND
^^^

Round to nearest, breaking ties toward positive infinity.

.. themed-plot:: float_RND
   :alt: Floating-point quantization and signed errors for nearest, ties toward +∞.

RND_CONV
^^^^^^^^

Round to nearest, breaking ties toward the even mantissa.

.. themed-plot:: float_RND_CONV
   :alt: Floating-point quantization and signed errors for nearest, ties to even.

RND_CONV_ODD
^^^^^^^^^^^^

Round to nearest, breaking ties toward the odd mantissa.

.. themed-plot:: float_RND_CONV_ODD
   :alt: Floating-point quantization and signed errors for nearest, ties to odd.

RND_INF
^^^^^^^

Round to nearest, breaking ties away from zero.

.. themed-plot:: float_RND_INF
   :alt: Floating-point quantization and signed errors for nearest, ties away from zero.

RND_MIN_INF
^^^^^^^^^^^

Round to nearest, breaking ties toward negative infinity.

.. themed-plot:: float_RND_MIN_INF
   :alt: Floating-point quantization and signed errors for nearest, ties toward −∞.

RND_ZERO
^^^^^^^^

Round to nearest, breaking ties toward zero.

.. themed-plot:: float_RND_ZERO
   :alt: Floating-point quantization and signed errors for nearest, ties toward zero.

TRN
^^^

Round toward negative infinity. The signed error is nonnegative for both signs.

.. themed-plot:: float_TRN
   :alt: Rounding toward negative infinity gives nonnegative errors for both signs.

TRN_INF
^^^^^^^

Round toward positive infinity. The signed error is nonpositive for both signs.

.. themed-plot:: float_TRN_INF
   :alt: Rounding toward positive infinity gives nonpositive errors for both signs.

TRN_ZERO
^^^^^^^^

Round toward zero by dropping the low mantissa bits.

.. themed-plot:: float_TRN_ZERO
   :alt: Rounding toward zero gives positive errors for positive inexact inputs and negative errors for negative ones.

TRN_AWAY
^^^^^^^^

Round away from zero, leaving exactly representable inputs unchanged.

.. themed-plot:: float_TRN_AWAY
   :alt: Rounding away from zero gives negative errors for positive inexact inputs and positive errors for negative ones.

TRN_MAG
^^^^^^^

This fixed-point rule adds the sign bit to the truncated mantissa. For negative
inputs, it increases the magnitude by one local ULP after truncation, even for
exactly representable inputs. With zero fraction bits this increment carries
into the exponent, so a negative normal result doubles in magnitude unless it
overflows. Use :attr:`~apytypes.QuantizationMode.TRN_ZERO`
to round toward zero.

.. themed-plot:: float_TRN_MAG
   :alt: Floating-point quantization and signed errors for magnitude truncation.

JAM
^^^

Set the least significant retained mantissa bit to one, even for exactly
representable inputs. With zero fraction bits, the implicit leading one of a
normal result already satisfies this rule. Exact cancellation produces the
smallest positive representable value, which is the first normal number when
there are no fraction bits.

.. themed-plot:: float_JAM
   :alt: Floating-point quantization and signed errors for jamming.

JAM_UNBIASED
^^^^^^^^^^^^

Set the least significant retained mantissa bit to one only if a nonzero bit is
discarded. Exact cancellation therefore gives zero. With zero fraction bits,
a nonzero magnitude below the first normal rounds to the first normal with
the same sign.

.. themed-plot:: float_JAM_UNBIASED
   :alt: Floating-point quantization and signed errors for unbiased jamming.

STOCH_WEIGHTED
^^^^^^^^^^^^^^

Choose between adjacent values with probabilities proportional to the distance
to the opposite value. The expected signed error is zero for each input.

.. themed-plot:: float_STOCH_WEIGHTED
   :alt: Floating-point quantization and signed errors for weighted stochastic rounding.

STOCH_EQUAL
^^^^^^^^^^^

Choose either adjacent value with equal probability for inexact inputs. Unlike
weighted rounding, the expected error at a particular input need not be zero.

.. themed-plot:: float_STOCH_EQUAL
   :alt: Floating-point quantization and signed errors for equal-probability stochastic rounding.

Utility functions
-----------------

.. autofunction:: apytypes.get_float_quantization_mode

.. autofunction:: apytypes.set_float_quantization_mode

.. autofunction:: apytypes.get_float_quantization_seed

.. autofunction:: apytypes.set_float_quantization_seed

.. autofunction:: apytypes.get_fixed_quantization_mode

.. autofunction:: apytypes.get_fixed_quantization_seed

.. autofunction:: apytypes.set_fixed_quantization_seed

Sign of zero for floating-point
-------------------------------

For multiplication and division the sign is always the XOR of the operands' signs, but for
addition and subtraction the sign depends on the quantization mode.
Below is a table showing what the sign of zero will be in different cases.
Using this table one can derive the sign for subtraction as well.

.. list-table:: Sign of zero in floating-point addition
   :widths: 30 25 40
   :header-rows: 1

   * - :math:`x + y`
     - TO_NEG
     - Other modes
   * - :math:`(+0) + (+0)`
     - :math:`+0`
     - :math:`+0`
   * - :math:`(+0) + (-0)`
     - :math:`-0`
     - :math:`+0`
   * - :math:`(-0) + (+0)`
     - :math:`-0`
     - :math:`+0`
   * - :math:`(-0) + (-0)`
     - :math:`-0`
     - :math:`-0`
   * - :math:`x + y, x = -y`
     - :math:`-0`
     - :math:`+0`

Overflow modes
--------------

.. autoclass:: apytypes.OverflowMode

   .. autoattribute:: WRAP

      Two's complement wrapping.

   .. themed-plot:: WRAP
      :alt: Illustration of two's complement wrapping

   .. autoattribute:: SAT

      Two's complement saturation.

   .. themed-plot:: SAT
      :alt: Illustration of two's complement saturation

   .. autoattribute:: NUMERIC_STD

      Keep sign bit and remove intermediate bits.

      As ``resize`` for ``signed`` in ``ieee.numeric_std``.

   .. themed-plot:: NUMERIC_STD
      :alt: Illustration of numeric_std overflowing

   .. autoattribute:: ERROR

      Raise :exc:`OverflowError` if a fixed-point value does not fit after
      quantization. Discarding fractional bits alone is not an overflow.
      For arrays and complex values, any element or component can trigger
      the exception.

      Use ``overflow_mode=OverflowMode.ERROR`` in a numeric constructor or
      :class:`~apytypes.APyFixedConversionContext` to check conversions.
      Use ``overflow=OverflowMode.ERROR`` in a cast or in
      :class:`~apytypes.APyFixedCastContext` to check casts. In
      :class:`~apytypes.APyFixedAccumulatorContext`, the check applies to
      each quantized product and each partial sum, even if later terms
      would bring the result back into range.

      The plot shows individual casts to one integer bit and three fractional
      bits. The representable range is :math:`-1` through :math:`0.875`.
      Shading starts one LSB (:math:`0.125`) beyond each endpoint, at the
      first inputs that raise :exc:`OverflowError`: :math:`-1.125` and :math:`1`.

   .. themed-plot:: ERROR
      :alt: On this grid, inputs at or below -1.125 or at or above 1 raise OverflowError.

.. autofunction:: apytypes.get_fixed_overflow_mode
