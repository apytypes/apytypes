Context handling
================

.. autoclass:: apytypes.APyFixedCastContext

   .. automethod:: __init__

.. autoclass:: apytypes.APyFloatQuantizationContext

   .. automethod:: __init__

.. autoclass:: apytypes.APyFixedAccumulatorContext

   .. automethod:: __init__

.. autoclass:: apytypes.APyFloatAccumulatorContext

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
