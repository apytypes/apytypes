``APyCFloat``
=============

.. autoclass:: apytypes.APyCFloat

   Constructor
   -----------

   .. automethod:: __init__

   Creation from other types
   -------------------------

   .. automethod:: from_complex

   .. automethod:: from_float

   .. automethod:: from_number

   .. automethod:: from_bits

   Change word length
   ------------------

   .. automethod:: cast

   Get bit representation
   ----------------------

   .. automethod:: to_bits

   .. _apycfloat-division:

   Complex division
   ----------------

   The ``/`` operator uses Smith's method by default. Use
   :class:`~apytypes.APyCFloatDivisionContext` to select an algorithm for a
   block of code, or :func:`~apytypes.set_complex_division_mode` to set the
   default for the current thread. The same setting applies to
   :class:`~apytypes.APyCFloatArray`.

   >>> from apytypes import APyCFloat, APyCFloatDivisionContext, ComplexDivisionMode
   >>> z = APyCFloat.from_complex(1 + 2j, exp_bits=4, man_bits=3)
   >>> w = APyCFloat.from_complex(3 + 4j, exp_bits=4, man_bits=3)
   >>> complex(z / w)
   (0.46875+0.0859375j)
   >>> with APyCFloatDivisionContext(ComplexDivisionMode.EXACT):
   ...     complex(z / w)
   (0.4375+0.078125j)

   For finite operands :math:`z = a + bi` and :math:`w = c + di \ne 0`, multiplying
   the numerator and denominator by the complex conjugate of :math:`w` gives

   .. math::

      \frac{z}{w} = \frac{z\overline{w}}{w\overline{w}}
      = \frac{ac + bd}{c^2 + d^2} + i\,\frac{bc - ad}{c^2 + d^2}.

   Rather than forming :math:`c^2 + d^2` directly, Smith's method computes
   :math:`x + yi = z / w` using the larger divisor component in magnitude
   to form a ratio :math:`r`:

   .. math::

      \begin{aligned}
      |c| \ge |d|:\quad & r = d/c, & t &= c + dr, &
          x &= \frac{a + br}{t}, & y &= \frac{b - ar}{t}, \\
      |c| < |d|:\quad & r = c/d, & t &= cr + d, &
          x &= \frac{ar + b}{t}, & y &= \frac{br - a}{t}.
      \end{aligned}

   The available :class:`~apytypes.ComplexDivisionMode` values are:

   * ``SMITH`` uses the two branches above.
   * ``MSVC`` uses the same ratio method but takes the second branch on
     equal magnitudes. This can change the sign of a zero component.
   * ``GCC`` scales the operands by a common power of two for large or
     small magnitudes and rearranges products when the ratio is tiny.
   * ``LLVM`` scales the divisor by a power of two so its larger component
     has magnitude in :math:`[1, 2)`, evaluates the conjugate formula and
     scales the quotient back.
   * ``DIRECT`` evaluates the conjugate formula without scaling.
   * ``EXACT`` evaluates both rational components exactly and rounds each
     only once, directly to the result format.

   Except in ``EXACT``, each multiplication, addition, subtraction and division
   is a discrete real floating-point operation rounded according to the
   active quantization mode. For example, in :math:`c + dr`, the product
   :math:`dr` rounds before the addition. Intermediate results can overflow
   or underflow even if the exact quotient is representable.

   The compiler names describe algorithms adapted to APyTypes formats, not
   bit-for-bit emulation of a particular compiler or runtime. All modes use
   APyTypes' existing handling of zero divisors, infinities and NaNs.

   Comparison
   ----------

   .. automethod:: is_identical

   Other
   -----

   .. automethod:: conj

   .. automethod:: copy

   Convenience methods
   -------------------

   Casting
   ^^^^^^^

   .. automethod:: cast_to_bfloat16

   .. automethod:: cast_to_double

   .. automethod:: cast_to_half

   .. automethod:: cast_to_single

   Properties
   ----------

   .. autoproperty:: real

   .. autoproperty:: imag

   .. autoproperty:: is_zero

   Word length
   ^^^^^^^^^^^

   .. autoproperty:: bits

   .. autoproperty:: exp_bits

   .. autoproperty:: man_bits

   .. autoproperty:: bias

   .. autoproperty:: subnormals
