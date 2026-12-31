``APyFixedArray``
=================

.. autoclass:: apytypes.APyFixedArray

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

   Convolution
   -----------

   .. automethod:: convolve

   Transposition
   -------------

   .. automethod:: transpose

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

   .. automethod:: cumsum

   .. automethod:: cumprod

   .. automethod:: max

   .. automethod:: min

   .. automethod:: next_up

   .. automethod:: next_down

   .. automethod:: outer

   Broadcasting
   ------------

   .. automethod:: broadcast_to

   Properties
   ----------

   Word length
   ^^^^^^^^^^^

   .. autoproperty:: bits

   .. autoproperty:: int_bits

   .. autoproperty:: frac_bits

   Array properties
   ^^^^^^^^^^^^^^^^

   .. autoproperty:: ndim

   .. autoproperty:: shape

   Transposition
   ^^^^^^^^^^^^^

   .. autoproperty:: T

   Real and imaginary part
   ^^^^^^^^^^^^^^^^^^^^^^^

   .. autoproperty:: real

   .. autoproperty:: imag

   Bit pattern information
   ^^^^^^^^^^^^^^^^^^^^^^^

   .. autoproperty:: is_zero

   .. autoproperty:: leading_ones

   .. autoproperty:: leading_signs

   .. autoproperty:: leading_zeros

   .. autoproperty:: trailing_zeros
