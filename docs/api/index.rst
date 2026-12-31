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
