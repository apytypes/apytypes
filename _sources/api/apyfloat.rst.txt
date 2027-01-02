``APyFloat``
============

.. autoclass:: apytypes.APyFloat

   Constructor
   -----------

   .. automethod:: __init__

   Creation from other types
   -------------------------

   .. automethod:: from_float

   .. automethod:: from_number

   .. automethod:: from_bits

   Change word length
   ------------------

   .. automethod:: cast

   Get bit representation
   ----------------------

   .. automethod:: to_bits

   Comparison
   ----------

   .. automethod:: is_identical

   Other
   -----

   .. automethod:: as_integer_ratio

   .. automethod:: to_fraction

   .. automethod:: copy

   Convenience methods
   -------------------

   Creation
   ^^^^^^^^

   .. automethod:: zero

   .. automethod:: inf

   .. automethod:: nan

   Casting
   ^^^^^^^

   .. automethod:: cast_to_bfloat16

   .. automethod:: cast_to_double

   .. automethod:: cast_to_half

   .. automethod:: cast_to_single

   Calculations
   ^^^^^^^^^^^^

   .. automethod:: next_up

   .. automethod:: next_down

   Properties
   ----------

   Word length
   ^^^^^^^^^^^

   .. autoproperty:: bits

   .. autoproperty:: exp_bits

   .. autoproperty:: man_bits

   .. autoproperty:: bias

   .. autoproperty:: subnormals

   Values
   ^^^^^^
   .. autoproperty:: sign

   .. autoproperty:: exp

   .. autoproperty:: man

   .. autoproperty:: true_sign

   .. autoproperty:: true_exp

   .. autoproperty:: true_man

   Bit pattern information
   ^^^^^^^^^^^^^^^^^^^^^^^

   .. autoproperty:: is_finite

   .. autoproperty:: is_inf

   .. autoproperty:: is_nan

   .. autoproperty:: is_normal

   .. autoproperty:: is_subnormal

   .. autoproperty:: is_zero

   Real and imaginary part
   ^^^^^^^^^^^^^^^^^^^^^^^

   .. autoproperty:: real

   .. autoproperty:: imag
