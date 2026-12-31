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
