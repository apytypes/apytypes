Comparison
==========

The tables compare APyTypes with other `fixed-point`_ and `floating-point`_
libraries. “Complex values” means the library represents or quantizes both
the real and imaginary parts in the format being compared.

The benchmarks run on every documentation build. Timings can vary between runs.
Relative times divide each library's time by the APyTypes time for the same
operation and format. Values below 1 indicate faster execution.

.. _comparison-matrix:

Fixed-point
-----------

.. list-table:: Fixed-point libraries
    :header-rows: 1
    :stub-columns: 1

    * - Library
      - APyTypes
      - `en_cl_fix <https://github.com/enclustra/en_cl_fix/>`_
      - `fixedpoint <https://github.com/Schweitzer-Engineering-Laboratories/fixedpoint>`_
      - `fpbinary <https://github.com/smlgit/fpbinary>`_
      - `fxpmath <https://github.com/francof2a/fxpmath>`_
      - `numfi <https://github.com/ZZZZzzzzac/numfi>`_
      - `pychop <https://github.com/inEXASCALE/pychop>`_
      - `pyfixp <https://github.com/chipmuenk/pyfixp>`_
      - `pyfxp <https://github.com/ericsmacedo/pyfxp>`_
      - `spfpm <https://github.com/rwpenney/spfpm>`_
      - `VeriFloat <https://github.com/yeoshuyi/VeriFloat>`_
    * - Custom fixed-point formats
      - Yes
      - Yes
      - Yes
      - Yes
      - Yes
      - Yes [#numfifootnote]_
      - Yes
      - Yes
      - Yes
      - Yes
      - Yes
    * - Custom floating-point formats
      - Yes
      - No
      - No
      - No
      - No
      - No
      - Yes
      - No
      - No
      - No
      - Yes
    * - Complex values
      - Yes
      - No
      - No
      - Yes
      - Yes
      - Yes [#numfifootnote]_
      - No
      - No
      - Yes [#pyfxpfootnote]_
      - No
      - No
    * - Maximum word length [#wlfootnote]_
      - None
      - 53/None [#enclfixfootnote]_
      - None
      - None
      - None
      - 64 [#numfifootnote]_
      - Depends on array dtype [#pychopfootnote]_
      - 54 signed (binary64 storage) [#pyfixpfootnote]_
      - 64 [#pyfxpfootnote]_
      - None
      - None
    * - Resizing of fixed-point results
      - Yes
      - Yes
      - Yes
      - Yes
      - Yes
      - Yes [#numfifootnote]_
      - Yes [#pychopfootnote]_
      - Yes [#pyfixpfootnote]_
      - Yes [#pyfxpfootnote]_
      - No
      - Yes
    * - Arrays
      - Yes
      - Yes
      - No
      - No [#fpbinaryfootnote]_
      - Yes
      - Yes
      - Yes [#pychopfootnote]_
      - Yes [#pyfixpfootnote]_
      - Yes [#pyfxpfootnote]_
      - No
      - No
    * - Matrix multiplication (``@``)
      - Yes
      - No
      - N/A
      - N/A
      - No
      - No
      - Yes [#pychopfootnote]_
      - Yes [#pyfixpfootnote]_
      - Yes [#pyfxpfootnote]_
      - N/A
      - N/A
    * - Written in
      - C++/Python
      - Python
      - Python
      - C/Python
      - Python
      - Python
      - Python [#pychopfootnote]_
      - Python [#pyfixpfootnote]_
      - Python [#pyfxpfootnote]_
      - Python
      - C++/Python

.. rubric:: Footnotes

.. [#enclfixfootnote] ``en_cl_fix`` has two different fixed-point classes, one handles up to 53 bits, the other has no limitation. However, an operation involving the shorter format cannot produce the longer etc. In the comparison, the longer format was used for all tests.
.. [#numfifootnote] ``numfi`` is limited to 64 total bits (including results of e.g. multiplication).
.. [#pychopfootnote] ``pychop`` is essentially a package to simply quantize floating-point NumPy, PyTorch, and JAX-arrays to a corresponding fixed-point or floating-point representation. Computation still happens at the precision of the underlying array.
.. [#pyfixpfootnote] ``pyfixp`` is essentially a package to simply quantize floating-point NumPy-arrays with doubles to a corresponding fixed-point representation. Computation still happens at the precision of the underlying array.
.. [#pyfxpfootnote] ``pyfxp`` supports formats up to 64 bits. Its binary64 results have 53 significant bits. For wider stored integers, use ``to_int`` or ``to_hex`` rather than a floating-point result.
.. [#fpbinaryfootnote] ``fpbinary`` provides a helper function to convert an array to a list with fixed-point numbers.
.. [#wlfootnote] Word length counts all integer bits (including the sign bit) plus all fractional bits. The precision limit applies to intermediate results as well. A binary64 product is exact for two signed 27-bit operands, but can lose a bit for two signed 28-bit operands; see `The issue with using double for storing fixed-point numbers`_.

The issue with using double for storing fixed-point numbers
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Binary64 has **53 significant bits**, but it can store every value of a
**54-bit signed** fixed-point format. The sign is separate, and the largest
possible magnitude in units of the fixed-point LSB is :math:`2^{53}`, which
is exactly representable. This assumes no floating-point overflow or underflow.

Exact inputs do not guarantee a correctly rounded result. Rounding first to
binary64 and then to fixed-point (**double rounding**) can give a different
answer from rounding the exact result once, even if both steps use
round-to-nearest, ties-to-even.

* **Multiplication:** The product is exact through **55 combined signed
  operand bits**. For widths :math:`m` and :math:`n`, its magnitude in product
  LSBs is at most :math:`2^{m+n-2}`. At **28 bits each**, two products on
  opposite sides of a fixed-point midpoint can round to that same double.
* **Division:** Assume an in-range quotient and the same signed format for
  both inputs and the output, with one integer bit (the sign bit). Through
  **27 bits each**, nearest rounding is correct even if the quotient is
  inexact. At **28 bits**, binary64 can turn a non-tie into a **false tie**:
  the exact quotient lies just above or below a midpoint, but the double
  lands on it. Ties-to-even can then choose the wrong neighbor. At **29 bits**,
  quotients on *opposite* sides can reach the *same* midpoint. This
  **ambiguous tie** defeats every rule that sees only the double.

The nearest-rounding guarantee does not apply to weighted stochastic rounding.
Even :math:`1/3` is inexact in binary64, and the rounding probabilities depend
on the exact distance to the neighboring fixed-point values. At 28 bits,
distinct quotients can already give the same double but require different
probabilities.

.. list-table:: Signed fixed-point limits (bits) by floating-point format
    :header-rows: 1

    * - Arithmetic format
      - Significand precision
      - Exact storage
      - Exact product, combined
      - Exact product, each
      - Division: first false / ambiguous tie
    * - Double (binary64)
      - 53
      - 54
      - 55
      - 27
      - 28 / 29
    * - Single (binary32)
      - 24
      - 25
      - 26
      - 13
      - 14 / 14
    * - Half (binary16)
      - 11
      - 12
      - 13
      - 6
      - 7 / 8
    * - bfloat16
      - 8
      - 9
      - 10
      - 5
      - 6 / 6

The storage and product columns give the **largest guaranteed exact widths**.
For products, "combined" counts both operands' bits and "each" assumes equal
widths. The division column gives the **first widths where each tie can occur**
in the signed fractional format above. With :math:`f` fractional bits and
:math:`P` significant bits in the intermediate format, :math:`P \ge 2f`
suffices for correct nearest rounding. All word lengths include the sign bit.

See :doc:`examples/binary64_fixed_point` for the worked examples, rounding
modes, and a comparison of APyTypes with PyChop on NumPy binary64 results.

For an inner product of signed 8-bit inputs with seven fractional bits,
**1,024 terms** are guaranteed exact with single-precision accumulation;
**1,025 terms** can already lose a product LSB. See
:doc:`examples/single_precision_inner_product` for the bound and a comparison
with PyChop using binary32 storage and accumulation.

.. _performance-comparison:

Fixed-point performance
~~~~~~~~~~~~~~~~~~~~~~~

The benchmarks use **32-bit** and **320-bit** inputs. Each format divides
the word equally between integer and fractional bits (16 + 16 or 160 + 160).
The left panel shows 32-bit results and the right panel shows 320-bit results.

Each matrix shows which benchmarks completed for each library. The timing
plots use a logarithmic scale and leave missing results blank. In the relative
plots, the horizontal line marks the APyTypes baseline. The 320-bit benchmarks
exclude numfi because it is limited to 64 bits.

.. _feature-comparison:

.. rubric:: Scalars

The scalar inputs are ``0.37`` and ``-1.54``. Conversion to and from Python
``float`` is timed separately from arithmetic. The right shift is 5 bits for
32-bit inputs and 50 bits for 320-bit inputs.

.. themed-plot:: comparison_matrix
    :alt: Fixed-point scalar benchmarks completed at 32 and 320 bits.

.. themed-plot:: comparison
    :alt: Time per fixed-point scalar operation at 32 and 320 bits.

.. themed-plot:: comparison_relative
    :alt: Fixed-point scalar operation times relative to APyTypes at 32 and 320 bits.

.. rubric:: Arrays

The array benchmarks time whole operations on 200 × 200 matrices and on
vectors of 20 or 200 elements. All libraries and both formats use the same
random inputs. Matrix–scalar operations use ``-0.37854``. Only the conversion
benchmark includes the time to create a fixed-point array from a NumPy array.

.. themed-plot:: comparison_array_matrix
    :alt: Fixed-point array benchmarks completed at 32 and 320 bits.

.. themed-plot:: comparison_array
    :alt: Time per fixed-point array operation at 32 and 320 bits.

.. themed-plot:: comparison_array_relative
    :alt: Fixed-point array operation times relative to APyTypes at 32 and 320 bits.

Floating-point
--------------

.. list-table:: Floating-point libraries
    :header-rows: 1
    :stub-columns: 1

    * - Library
      - APyTypes
      - `arpfloat <https://github.com/nadavrot/arpfloat>`_
      - `bigfloat <https://github.com/mdickinson/bigfloat>`_ [#bigfloatfootnote]_
      - `gfloat <https://github.com/graphcore-research/gfloat>`_
      - `gmpy2 <https://github.com/aleaxit/gmpy>`_ [#gmpy2footnote]_
      - `mpmath <https://github.com/mpmath/mpmath>`_
      - `PyChop <https://github.com/inEXASCALE/pychop>`_
      - `PyMPF <https://github.com/florianschanda/PyMPF>`_
      - `VeriFloat <https://github.com/yeoshuyi/VeriFloat>`_
    * - Custom fixed-point formats
      - Yes
      - No
      - No
      - No
      - No
      - No
      - Yes [#pychopfootnotefp]_
      - No
      - Yes
    * - Custom floating-point formats
      - Yes
      - Yes
      - Yes
      - Yes [#gfloatfootnote]_
      - Yes
      - Yes
      - Yes [#pychopfootnotefp]_
      - Yes
      - Yes
    * - Complex values
      - Yes
      - No
      - No
      - No
      - Yes
      - Yes
      - No
      - No
      - No
    * - Binary representation of number [#binaryfootnote]_
      - Yes
      - Yes [#arpfloatfootnote]_
      - No
      - Yes
      - No
      - No
      - No
      - Yes
      - Yes
    * - Maximum wordlength
      - 30 bits for exponent, 61 bits for mantissa
      - 64-bit signed internal exponent, arbitrary-precision mantissa
      - None
      - Yes [#gfloatfootnote]_
      - None
      - None
      - Yes [#pychopfootnotefp]_
      - 18 bits for exponent, none for mantissa
      - 60 bits for exponent, :math:`2^{24}` for mantissa
    * - Stochastic rounding
      - Yes
      - No
      - No
      - Yes [#gfloatfootnote]_
      - No
      - No
      - Yes
      - No
      - Yes
    * - Arrays
      - Yes
      - No
      - No
      - Yes [#gfloatfootnote]_
      - No
      - Yes
      - Yes [#pychopfootnotefp]_
      - No
      - Yes, up to 64 bits per element
    * - Matrix multiplication (``@``)
      - Yes
      - N/A
      - N/A
      - Yes [#gfloatfootnote]_
      - N/A
      - Yes
      - Yes [#pychopfootnotefp]_
      - N/A
      - Via ``verifloat.matmul``
    * - Written in
      - C++/Python
      - Rust/Python
      - C/Python
      - Python [#gfloatfootnote]_
      - C/Python
      - Python [#mpmathfootnote]_
      - Python [#pychopfootnotefp]_
      - Python
      - C++/Python

.. rubric:: Footnotes

.. [#arpfloatfootnote] ``arpfloat`` exposes the sign, unbiased exponent and significand separately. The Python method ``get_mantissa()`` returns only the low 64 bits of the significand, which includes the implicit leading bit for normal numbers.
.. [#bigfloatfootnote] ``bigfloat`` is a Python wrapper around the `GNU MPFR <https://www.mpfr.org/>`_ library.
.. [#gfloatfootnote] ``gfloat`` is a package for encoding/decoding floating-point numbers. Floating-point NumPy, PyTorch, and JAX-arrays are quantized to a given floating-point representation, and computation still happens at the precision of the underlying array.
.. [#gmpy2footnote] ``gmpy2`` is a Python wrapper around the `GNU MPFR <https://www.mpfr.org/>`_ and `GNU MPC <https://www.multiprecision.org/>`_ libraries.
.. [#mpmathfootnote] ``mpmath`` can use ``gmpy`` as a backend to do faster arithmetic, but uses Python integers by default.
.. [#pychopfootnotefp] ``pychop`` is essentially a package to simply quantize floating-point NumPy, PyTorch, and JAX-arrays to a given fixed-point or floating-point representation. Computation still happens at the precision of the underlying array.
.. [#binaryfootnote] This means that it is possible to get a binary representation for comparison with, e.g., a hardware implementation.

Floating-point performance
~~~~~~~~~~~~~~~~~~~~~~~~~~

The benchmarks use three floating-point formats: **10-bit** (E4M5),
**44-bit** (E10M33), and **70-bit** (E13M56). Each has one sign bit.
E denotes the number of exponent bits and M the number of stored mantissa
bits. All four libraries round to nearest, ties to even.

The charts show the median time per operation over three timed runs after
``timeit`` selects the loop count. The time axis is logarithmic. In the
relative charts, the horizontal line marks the APyTypes baseline.
Unsupported operations are recorded as ``NaN`` and leave an empty bar position.

.. rubric:: Scalars

The scalar benchmarks compare APyTypes, arpfloat, PyMPF and VeriFloat.
The inputs are the Python floats ``0.37`` and ``-1.54``. Arithmetic uses
operands already rounded to the target format. Conversion to and from Python
``float`` is timed separately, excluding format setup. For arpfloat, converting
from a Python float includes creating a binary64 value and casting it to the
target format. For PyMPF, it includes converting the Python float to an
exact integer ratio and rounding the resulting rational to the target format.

.. themed-plot:: comparison_float
    :alt: Time per floating-point scalar operation for E4M5, E10M33, and E13M56.

.. themed-plot:: comparison_float_relative
    :alt: Floating-point scalar operation times relative to APyTypes for E4M5, E10M33, and E13M56.

.. rubric:: Arrays

The array benchmarks use the same randomly generated inputs for each library
and format. They time whole operations on 200 × 200 matrices or 200-element
vectors, not individual elements. Matrix–scalar operations use ``-0.375``.
Only the conversion benchmarks include conversion to or from NumPy.

For dot products and matrix multiplication, APyTypes uses ``@`` and VeriFloat
uses ``verifloat.matmul`` with a sequential accumulator. Both round each
product and each running sum to the input format in index order.

Only APyTypes supports all three array formats. VeriFloat arrays are limited to
64 bits per element, and neither arpfloat nor PyMPF has a native array type.
The E13M56 panel of the relative chart therefore shows only the APyTypes baseline.

.. themed-plot:: comparison_float_array
    :alt: Array operation times for APyTypes and VeriFloat in E4M5 and E10M33, and APyTypes alone in E13M56.

.. themed-plot:: comparison_float_array_relative
    :alt: Array operation times relative to APyTypes for E4M5, E10M33, and E13M56, with unsupported results left blank.
