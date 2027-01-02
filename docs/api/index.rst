``apytypes`` Python package
===========================

.. toctree::
   :maxdepth: 1
   :caption: Contents:

   apycfixed
   apycfixedarray
   apycfloat
   apycfloatarray
   apyfixed
   apyfixedarray
   apyfloat
   apyfloatarray
   arrayfunctions
   codegeneration
   context
   quantizationoverflow
   third-party
   threading
   utils

Floating-point formats without subnormals
------------------------------------------

.. versionadded:: 0.6
    The ``subnormals`` keyword argument.

By default, real and complex floating-point types support gradual underflow.
Pass ``subnormals=False`` to flush nonzero magnitudes below the smallest
normal number, :math:`2^{1-\mathrm{bias}}`, to zero with the same sign.
This happens **before rounding**, even if rounding would otherwise produce
the smallest normal number. The quantization mode still applies to normal
results. The real and imaginary parts are handled independently.

This models the subnormal behavior of AMD's
`Vitis HLS ap_float <https://docs.amd.com/r/en-US/ug1399-vitis-hls/Arbitrary-Precision-Floating-Point-Library-ap_float-int-W-int-E>`_.
The `Floating-Point Operator guide <https://docs.amd.com/r/en-US/pg060-floating-point/Exception-Flags>`_
specifies that underflow is detected before rounding.

.. doctest::

   >>> import apytypes as ap
   >>> x = ap.fp(2.0**-14, exp_bits=5, man_bits=10, subnormals=False)
   >>> (x * 0.5).is_zero
   True
   >>> (x.cast(subnormals=True) * 0.5).is_subnormal
   True
   >>> ap.fp(-2.0**-15, spec=x).to_bits() == 0x8000
   True

Raw field constructors, ``from_bits`` and bitwise operations also replace
subnormal encodings with signed zeros. Such bit patterns therefore do not
round-trip. The next positive value after zero is the smallest normal.

A cast preserves subnormal support unless you specify ``subnormals`` or
copy another format with ``spec``. Binary operations support subnormals if
either APyTypes operand does. Python numbers and NumPy arrays adopt the
APyTypes operand's format. You can override the result format for dot
products and convolution with :class:`apytypes.APyFloatAccumulatorContext`.

Arithmetic with Python complex numbers
--------------------------------------

All numeric types support ``+``, ``-``, ``*``, and ``/`` with a Python ``complex``
on either side. Both components of the Python number are first converted
to the APyTypes operand's format. The result is complex even when the
imaginary part is zero.

For example, if ``a`` is an :class:`~apytypes.APyFloatArray`, then ``1j / a``
returns an :class:`~apytypes.APyCFloatArray` with the same shape, exponent
width, mantissa width, and bias as ``a``. To use a different format for the
complex operand, pass an :class:`~apytypes.APyCFloat` instead.

Bitwise operators
-----------------

All numeric types support AND (``&``), OR (``|``), XOR (``^``), and NOT (``~``).
Use operands of the same numeric type, either scalars or arrays. Arrays
broadcast element-wise, and complex operands combine real and imaginary parts
separately. NOT preserves the operand's format.

Fixed-point operands align at the binary point. The result uses the larger
integer-bit count and the larger fractional-bit count, with no extra carry bit.
Missing high bits repeat the sign bit and missing low bits are zero. For
example, ``11.01`` and ``010.1`` extend to ``111.01`` and ``010.10``, so their
bitwise AND is ``010.00``.

Floating-point operands use the larger exponent and mantissa widths and the
same bias calculation as addition. The operator then combines the sign,
exponent, and mantissa bits independently.
