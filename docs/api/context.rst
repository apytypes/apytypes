Context handling
================

Contexts save the current thread's settings on entry and restore them on
exit, even if an exception is raised. You can create a context in advance,
reuse it, or nest the same instance. Each entry saves its own state.

For :class:`~apytypes.APyFixedCastContext`, an omitted quantization or
overflow mode inherits the mode active on entry. Similarly, an
:class:`~apytypes.APyFloatAccumulatorContext` without an explicit quantization
mode uses the floating-point quantization mode active on entry.

.. autoclass:: apytypes.APyFixedCastContext

   .. automethod:: __init__

.. autoclass:: apytypes.APyFloatQuantizationContext

   .. automethod:: __init__

.. autoclass:: apytypes.APyFixedAccumulatorContext

   .. automethod:: __init__

.. autoclass:: apytypes.APyFloatAccumulatorContext

   .. automethod:: __init__

Fixed-point conversion overflow
-------------------------------

.. versionadded:: 0.6

Numeric constructors such as :meth:`~apytypes.APyFixed.from_float`,
:meth:`~apytypes.APyCFixedArray.from_complex` and :func:`~apytypes.fx` round
to nearest with ties away from zero, then apply the overflow mode to each
component. The default is :attr:`~apytypes.OverflowMode.WRAP`. Use
:attr:`~apytypes.OverflowMode.SAT` to clamp out-of-range values, or
:attr:`~apytypes.OverflowMode.ERROR` to raise :exc:`OverflowError`.

>>> import apytypes as ap
>>> with ap.APyFixedConversionContext(ap.OverflowMode.ERROR):
...     x = ap.fx([1.5, 1.875, -3], 2, 2, overflow_mode=ap.OverflowMode.SAT)
...     print(x.to_numpy().tolist())
[1.5, 1.75, -2.0]
>>> with ap.APyFixedConversionContext(ap.OverflowMode.ERROR):
...     ap.fx(1.875, 2, 2)  # Rounds to 2, outside [-2, 1.75].
Traceback (most recent call last):
    ...
OverflowError: ...

An explicit ``overflow_mode`` overrides the current thread's setting for
one call. Omitting it or passing ``None`` uses the active setting. This
setting is independent of :class:`~apytypes.APyFixedCastContext` and
does not apply to raw bit patterns.

.. autofunction:: apytypes.get_fixed_conversion_overflow_mode

.. autofunction:: apytypes.set_fixed_conversion_overflow_mode

.. autoclass:: apytypes.APyFixedConversionContext

   .. automethod:: __init__

Complex floating-point division
-------------------------------

.. versionadded:: 0.6

.. autoclass:: apytypes.ComplexDivisionMode

   See :ref:`apycfloat-division` for the formulas and an example of rounding
   only the final components.

.. autofunction:: apytypes.get_complex_division_mode

.. autofunction:: apytypes.set_complex_division_mode

.. autoclass:: apytypes.APyCFloatDivisionContext

   Entering the context saves the current thread's mode and applies
   ``mode``. Exiting restores the previous mode, even after an exception.
   This context can be nested with :class:`~apytypes.APyFloatQuantizationContext`
   to control the algorithm and rounding independently.

   >>> import apytypes as ap
   >>> ap.set_complex_division_mode(ap.ComplexDivisionMode.GCC)
   >>> with ap.APyCFloatDivisionContext(ap.ComplexDivisionMode.EXACT):
   ...     print(ap.get_complex_division_mode().name)
   EXACT
   >>> print(ap.get_complex_division_mode().name)
   GCC
   >>> ap.set_complex_division_mode(ap.ComplexDivisionMode.SMITH)
