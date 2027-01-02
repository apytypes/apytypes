``APyCFloatArray``
==================

.. autoclass:: apytypes.APyCFloatArray

   Constructor
   -----------

   .. automethod:: __init__

   See :ref:`array-assignment` for assigning Python numbers to array elements.

   Conversion to other types
   -------------------------

   .. automethod:: to_numpy

   .. automethod:: to_bits

   Creation from other types
   -------------------------

   .. automethod:: from_array

   .. automethod:: from_float

   .. automethod:: from_complex

   .. automethod:: from_bits

   Other creation functions
   ------------------------

   .. automethod:: copy

   .. automethod:: empty

   .. automethod:: eye

   .. automethod:: full

   .. automethod:: identity

   .. automethod:: ones

   .. automethod:: zeros

   Change word length
   ------------------

   .. automethod:: cast

   Comparison
   ----------

   .. automethod:: is_identical

   Complex division
   ----------------

   The ``/`` operator applies :ref:`scalar complex division <apycfloat-division>`
   element by element, including when broadcasting. The selected
   :class:`~apytypes.ComplexDivisionMode` determines whether each discrete
   real operation rounds separately or only the two final components round.

   Convolution
   -----------

   .. automethod:: convolve

   Transposition
   -------------

   .. automethod:: transpose

   .. automethod:: hermitian_transpose

   Array shape manipulation
   ------------------------

   .. automethod:: flatten

   .. automethod:: ravel

   .. automethod:: reshape

   .. automethod:: squeeze

   .. automethod:: swapaxes

   Mathematical functions
   ----------------------

   .. automethod:: sum

   .. automethod:: prod

   .. automethod:: nansum

   .. automethod:: nanprod

   .. automethod:: cumsum

   .. automethod:: cumprod

   .. automethod:: nancumsum

   .. automethod:: nancumprod

   .. automethod:: max

   .. automethod:: min

   .. automethod:: nanmax

   .. automethod:: nanmin

   .. automethod:: conj

   .. automethod:: outer

   Broadcasting
   ------------

   .. automethod:: broadcast_to

   Convenience casting methods
   ---------------------------

   .. automethod:: cast_to_bfloat16

   .. automethod:: cast_to_double

   .. automethod:: cast_to_half

   .. automethod:: cast_to_single

   Properties
   ----------

   Word length
   ^^^^^^^^^^^

   .. autoproperty:: bits

   .. autoproperty:: exp_bits

   .. autoproperty:: man_bits

   .. autoproperty:: bias

   .. autoproperty:: subnormals

   Array properties
   ^^^^^^^^^^^^^^^^

   .. autoproperty:: ndim

   .. autoproperty:: shape

   Transposition
   ^^^^^^^^^^^^^

   .. autoproperty:: T

   .. autoproperty:: H

   Real and imaginary part
   ^^^^^^^^^^^^^^^^^^^^^^^

   .. autoproperty:: real

   .. autoproperty:: imag
