Comparison
==========

Comparison matrix
-----------------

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
    * - Maximum word length [#wlfootnote]_
      - None
      - 53/None [#enclfixfootnote]_
      - None
      - None
      - None
      - 64 [#numfifootnote]_
      - 53 [#pychopfootnote]_
      - 53 [#pyfixpfootnote]_
      - 53 [#pyfxpfootnote]_ (64 claimed)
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
.. [#pyfxpfootnote] ``pyfxp`` is essentially a package to simply quantize floating-point NumPy-arrays with doubles to a corresponding fixed-point representation. Computation still happens at the precision of the underlying array.
.. [#fpbinaryfootnote] ``fpbinary`` provides a helper function to convert an array to a list with fixed-point numbers.
.. [#wlfootnote] Word length counts all integer bits (including the sign bit) plus all fractional bits. The precision limit applies to intermediate results as well. A binary64 product is exact for two signed 27-bit operands, but can lose a bit for two signed 28-bit operands; see `The issue with using double for storing fixed-point numbers`_.

.. list-table:: Floating-point libraries
    :header-rows: 1
    :stub-columns: 1

    * - Library
      - APyTypes
      - `bigfloat <https://github.com/mdickinson/bigfloat>`_ [#bigfloatfootnote]_
      - `gmpy2 <https://github.com/aleaxit/gmpy>`_ [#gmpy2footnote]_
      - `mpmath <https://github.com/mpmath/mpmath>`_
      - `PyChop <https://github.com/inEXASCALE/pychop>`_
      - `PyMPF <https://github.com/florianschanda/PyMPF>`_
      - `gfloat <https://github.com/graphcore-research/gfloat>`_
      - `VeriFloat <https://github.com/yeoshuyi/VeriFloat>`_
    * - Custom fixed-point formats
      - Yes
      - No
      - No
      - No
      - Yes [#pychopfootnotefp]_
      - No
      - No
      - Yes
    * - Custom floating-point formats
      - Yes
      - Yes
      - Yes
      - Yes
      - Yes [#pychopfootnotefp]_
      - Yes
      - Yes [#gfloatfootnote]_
      - Yes
    * - Binary representation of number [#binaryfootnote]_
      - Yes
      - No
      - No
      - No
      - No
      - Yes
      - Yes
      - Yes
    * - Maximum wordlength
      - 32 bits for exponent, 64 bits for mantissa [#apytypesfootnote]_
      - None
      - None
      - None
      - Yes [#pychopfootnotefp]_
      - 18 bits for exponent, none for mantissa
      - Yes [#gfloatfootnote]_
      - 60 bits for exponent, :math:`2^{24}` for mantissa
    * - Stochastic rounding
      - Yes
      - No
      - No
      - No
      - Yes
      - No
      - Yes [#gfloatfootnote]_
      - Yes
    * - Arrays
      - Yes
      - No
      - No
      - Yes
      - Yes [#pychopfootnotefp]_
      - No
      - Yes [#gfloatfootnote]_
      - Yes
    * - Matrix multiplication (``@``)
      - Yes
      - N/A
      - N/A
      - Yes
      - Yes [#pychopfootnotefp]_
      - N/A
      - Yes [#gfloatfootnote]_
      - Yes
    * - Written in
      - C++/Python
      - C/Python
      - C/Python
      - Python [#mpmathfootnote]_
      - Python [#pychopfootnotefp]_
      - Python
      - Python [#gfloatfootnote]_
      - C++/Python

.. rubric:: Footnotes

.. [#bigfloatfootnote] ``bigfloat`` is a Python wrapper around the `GNU MPFR <https://www.mpfr.org/>`_ library.
.. [#gmpy2footnote] ``gmpy2`` is a Python wrapper around the `GNU MPFR <https://www.mpfr.org/>`_ and `GNU MPC <https://www.multiprecision.org/>`_ libraries.
.. [#pychopfootnotefp] ``pychop`` is essentially a package to simply quantize floating-point NumPy, PyTorch, and JAX-arrays to a given fixed-point or floating-point representation. Computation still happens at the precision of the underlying array.
.. [#gfloatfootnote] ``gfloat`` is a package for encoding/decoding floating-point numbers. Floating-point NumPy, PyTorch, and JAX-arrays are quantized to a given floating-point representation, and computation still happens at the precision of the underlying array.
.. [#binaryfootnote] This means that it is possible to get a binary representation for comparison with, e.g., a hardware implementation.
.. [#apytypesfootnote] This is a design choice since ``apytypes``  is aimed at simulating shorter custom formats. However, there is unlimited word length support for fixed-point values which can, if deemed suitable at a later time, be used for floating-point as well.
.. [#mpmathfootnote] ``mpmath`` can use ``gmpy`` as a backend to do faster arithmetic, but uses Python integers by default.

The issue with using double for storing fixed-point numbers
-----------------------------------------------------------

Binary64 has 53 bits of precision. Even when both operands are stored exactly,
two different arithmetic results can round to the same double but need different
fixed-point answers. Fixed-point **word length** is the number of integer bits
(including the sign bit) plus the number of fractional bits. Assuming no floating-point overflow or underflow:

* **Multiplication:** Up to **55 combined signed operand bits** is safe;
  **56 bits** (**28 bits each** for equal widths) is the first possible failure.
  Count both operand widths, not the result word: a single **55-bit signed
  word** can already hold integers that binary64 cannot represent.
* **Division:** Even small fixed-point operands can have an inexact quotient.
  For in-range division with one integer bit (the sign bit) and the same fractional
  width for both operands and the output, **28 bits each** can produce a false tie or
  lose the probability needed for weighted stochastic rounding. **29 bits
  each** is the first width where quotients on *opposite* sides of an output
  midpoint can become the same double, making correct round-to-nearest
  impossible from that double alone.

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

The storage and product columns give the **largest guaranteed exact widths**: for products,
"combined" counts both operands' bits and "each" assumes equal widths.
The division column gives the **first widths where each tie can occur** in the
signed fractional format described above. Division rounds to nearest, ties to
even, in the listed floating-point format. A false tie puts a non-tie on an
output midpoint; an ambiguous tie puts quotients from *both* sides there.

See :doc:`examples/binary64_fixed_point` for the worked examples, rounding
modes, and a comparison of APyTypes with PyChop on NumPy binary64 results.

For an inner product of signed 8-bit inputs with seven fractional bits,
**1,024 terms** are guaranteed exact with single-precision accumulation;
**1,025 terms** can already lose a product LSB. See
:doc:`examples/single_precision_inner_product` for the bound and a comparison
with PyChop using binary32 storage and accumulation.

Performance comparison
----------------------

This benchmark compares relevant fixed-point libraries from the list above.
It is updated every documentation build and may vary over time as the code is further optimized.

.. image:: _static/comparison.png
    :alt: Benchmark numbers for different fixed-point libraries.

.. image:: _static/comparison_relative.png
    :alt: Benchmark relative to APyTypes for different fixed-point libraries.

Feature comparison
------------------

.. image:: _static/comparison_matrix.png
    :alt: Feature matrix for different fixed-point libraries.
