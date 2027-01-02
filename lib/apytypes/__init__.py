from __future__ import annotations

import numbers

from apytypes._apytypes import (
    AccumulatorDistribution,
    AccumulatorReduction,
    APyCFixed,
    APyCFixedArray,
    APyCFloat,
    APyCFloatArray,
    APyCFloatDivisionContext,
    APyFixed,
    APyFixedAccumulatorContext,
    APyFixedArray,
    APyFixedCastContext,
    APyFixedConversionContext,
    APyFloat,
    APyFloatAccumulatorContext,
    APyFloatArray,
    APyFloatQuantizationContext,
    ComplexDivisionMode,
    ConvolutionMode,
    DotSize,
    OverflowMode,
    QuantizationMode,
    ThirdPartyArrayLibrary,
    _get_simd_version_str,
    get_array_library,
    get_complex_division_mode,
    get_fixed_conversion_overflow_mode,
    get_fixed_overflow_mode,
    get_fixed_quantization_mode,
    get_fixed_quantization_seed,
    get_float_quantization_mode,
    get_float_quantization_seed,
    n_threads,
    reset_thread_pool,
    set_array_library,
    set_complex_division_mode,
    set_fixed_conversion_overflow_mode,
    set_fixed_quantization_seed,
    set_float_quantization_mode,
    set_float_quantization_seed,
)
from apytypes._array_functions import (
    _array_ufunc,
    arange,
    convolve,
    empty,
    expand_dims,
    export_csv,
    eye,
    flatten,
    full,
    full_like,
    fullrange,
    identity,
    import_csv,
    meshgrid,
    moveaxis,
    nextafter,
    ones,
    ones_like,
    outer,
    ravel,
    reshape,
    shape,
    squeeze,
    swapaxes,
    transpose,
    zeros,
    zeros_like,
)
from apytypes._utils import fn, fp, from_bits, fx
from apytypes._version import version as __version__

__all__ = [
    "APyCFixed",
    "APyCFixedArray",
    "APyCFloat",
    "APyCFloatArray",
    "APyCFloatDivisionContext",
    "APyFixed",
    "APyFixedAccumulatorContext",
    "APyFixedArray",
    "APyFixedCastContext",
    "APyFixedConversionContext",
    "APyFloat",
    "APyFloatAccumulatorContext",
    "APyFloatArray",
    "APyFloatQuantizationContext",
    "AccumulatorDistribution",
    "AccumulatorReduction",
    "ComplexDivisionMode",
    "ConvolutionMode",
    "DotSize",
    "OverflowMode",
    "QuantizationMode",
    "ThirdPartyArrayLibrary",
    "__version__",
    "_get_simd_version_str",
    "arange",
    "convolve",
    "empty",
    "expand_dims",
    "export_csv",
    "eye",
    "flatten",
    "fn",
    "fp",
    "from_bits",
    "full",
    "full_like",
    "fullrange",
    "fx",
    "get_array_library",
    "get_complex_division_mode",
    "get_fixed_conversion_overflow_mode",
    "get_fixed_overflow_mode",
    "get_fixed_quantization_mode",
    "get_fixed_quantization_seed",
    "get_float_quantization_mode",
    "get_float_quantization_seed",
    "identity",
    "import_csv",
    "meshgrid",
    "moveaxis",
    "n_threads",
    "nextafter",
    "ones",
    "ones_like",
    "outer",
    "ravel",
    "reset_thread_pool",
    "reshape",
    "set_array_library",
    "set_complex_division_mode",
    "set_fixed_conversion_overflow_mode",
    "set_fixed_quantization_seed",
    "set_float_quantization_mode",
    "set_float_quantization_seed",
    "shape",
    "squeeze",
    "swapaxes",
    "transpose",
    "zeros",
    "zeros_like",
]

APyFloat.__doc__ = r"""
Floating-point scalar with configurable format.

The implementation is a generalization of the IEEE 754 standard, meaning that features
like subnormals, infinities, and NaN, are still supported. The format is defined by the
number of exponent bits (at least one), mantissa bits (possibly zero), and a
non-negative bias. These fields are named
:attr:`exp_bits`, :attr:`man_bits`, and :attr:`bias` respectively. Similar to the
hardware representation of a floating-point number, the value is stored using three
fields; a sign bit :attr:`sign`, a biased exponent :attr:`exp`, and an integral mantissa
with a hidden one :attr:`man`. The value of a *normal* number would thus be

.. math::

    (-1)^{\texttt{sign}} \times 2^{\texttt{exp} - \texttt{bias}} \times (1 +
    \texttt{man} \times 2^{\texttt{-man\_bits}}).

In general, if the bias is not explicitly given for a format :class:`APyFloat` will
default to an IEEE-like bias using the formula

.. math::

    \texttt{bias} = 2^{\texttt{exp\_bits - 1}} - 1.

Arithmetic can be performed similarly to the operations of the built-in type
:class:`float` in Python. The resulting word length from operations will be the same as
the input operands' by quantizing to nearest number with ties to even
(:class:`QuantizationMode.TIES_EVEN`). If the operands do not share the same format, the
resulting bit widths of the exponent and mantissa field will be the maximum of its
inputs.

Examples
--------

>>> from apytypes import APyFloat
>>> a = APyFloat.from_float(1.25, exp_bits=5, man_bits=2)
>>> b = APyFloat.from_float(1.75, exp_bits=5, man_bits=2)

Operands with same format, result will have exp_bits=5, man_bits=2

>>> a + b
APyFloat(sign=0, exp=16, man=2, exp_bits=5, man_bits=2)

>>> d = APyFloat.from_float(1.75, exp_bits=4, man_bits=4)

Operands with different formats, result will have exp_bits=5, man_bits=4

>>> a + d
APyFloat(sign=0, exp=16, man=8, exp_bits=5, man_bits=4)

If the operands of an arithmetic operation have IEEE-like biases, then the result will
also have an IEEE-like bias -- based on the resulting number of exponent bits. To
support operations with biases deviating from the standard, the bias of the resulting
format is calculated as the "average" of the inputs' biases as

.. math::

    \texttt{bias}_3 = \frac{\left ( \left (\texttt{bias}_1 + 1 \right ) /
    2^{\texttt{exp\_bits}_1} + \left (\texttt{bias}_2 + 1 \right ) /
    2^{\texttt{exp\_bits}_2} \right ) \times 2^{\texttt{exp\_bits}_3}}{2} - 1,

where :math:`\texttt{exp\_bits}_1` and :math:`\texttt{exp\_bits}_2` are the bit widths
of the operands, :math:`\texttt{bias}_1` and :math:`\texttt{bias}_2` are the input
biases, and :math:`\texttt{exp\_bits}_3` is the target bit width. Note that this formula
still results in an IEEE-like bias when the inputs use IEEE-like biases.
"""

APyFloatArray.__doc__ = r"""
Class for multidimensional arrays with configurable floating-point formats.

:class:`APyFloatArray` is a class for multidimensional arrays with configurable
floating-point formats. The interface is much like the one of NumPy, and direct plotting
is supported by most functions in Matplotlib. :class:`APyFloatArray` should always be
preferred, if possible, when working with arrays as it allows for better performance,
and integration with other features of APyTypes.

For information about the workings of floating-point numbers, see its scalar
equivalent :class:`APyFloat`.
"""

APyFloatQuantizationContext.__doc__ = r"""
Context for changing the quantization mode used for floating-point operations.

If not specified explicitly, floating-point operations will use the quantization mode
that is set globally, which is :class:`QuantizationMode.TIES_EVEN` by default. The mode
however can be changed using the static method
:func:`apytypes.set_float_quantization_mode`, or, preferably, by using a so-called
quantization context. With a quantization context one can change the quantization mode
used by all operations within a specific section in the code.

Examples
--------

>>> from apytypes import APyFloat, QuantizationMode
>>> from apytypes import APyFloatQuantizationContext

Addition using the default round to nearest, ties even

>>> a = APyFloat.from_float(0.123, exp_bits=5, man_bits=10)
>>> b = APyFloat.from_float(3.21, exp_bits=5, man_bits=10)
>>> a + b
APyFloat(sign=0, exp=16, man=683, exp_bits=5, man_bits=10)

Addition using round towards zero

>>> m = QuantizationMode.TO_ZERO
>>> with APyFloatQuantizationContext(quantization=m):
...     a + b
APyFloat(sign=0, exp=16, man=682, exp_bits=5, man_bits=10)

Stochastic rounding with an optional seed

>>> m = QuantizationMode.STOCH_WEIGHTED
>>> s = 0x1234
>>> with APyFloatQuantizationContext(quantization=m, seed=s):
...     a + b
APyFloat(sign=0, exp=16, man=683, exp_bits=5, man_bits=10)

The quantization mode is reverted automatically upon exiting the context.
Nesting the contexts is also possible.
"""

DotSize.__doc__ = """
Select one fused multiply-add per update (FMA) or fuse the whole dot product (FULL).

.. versionadded:: 0.6
"""

AccumulatorDistribution.__doc__ = """
Assign updates to partial sums cyclically (INTERLEAVED) or in contiguous blocks (BLOCKED).

.. versionadded:: 0.6
"""

AccumulatorReduction.__doc__ = """
Combine partial sums from left to right (SEQUENTIAL) or in pairs (TREE).

.. versionadded:: 0.6
"""

APyFloatAccumulatorContext.__doc__ = r"""
Context for floating-point inner products, matrix multiplication and convolution.

Inner products and matrix multiplications will by default perform the summation in the
resulting format of the operands, but with :class:`APyFloatAccumulatorContext` a custom
accumulator can be simulated as seen in the example below.

.. versionadded:: 0.6
    The optional ``seed`` parameter sets the random seed for stochastic rounding
    within the context.

For real and complex floating-point arrays the keyword-only settings below
control each dot product or convolution overlap independently. They are
read-only properties.

* ``dot_size``: ``None`` (separate operations), a positive integer width, or
  ``"full"``. ``"fma"`` and ``DotSize.FMA`` normalize to 1; ``DotSize.FULL``
  normalizes to ``"full"``. Each fused group adds its exact products to the
  incoming sum and rounds once. ``"full"`` fuses the entire overlap.
  For complex arrays the width counts complex pairs. Each component rounds
  once per group, including both real products for each pair.
* ``accumulators``: positive number of independent sums (default 1). Only
  sums assigned at least one update participate in reduction.
* ``distribution``: ``"interleaved"`` (default), ``"blocked"`` or the corresponding
  ``AccumulatorDistribution`` member. Assign whole updates cyclically or
  split them into balanced contiguous blocks, respectively.
* ``reduction``: ``"sequential"`` (default), ``"tree"`` or the corresponding
  ``AccumulatorReduction`` member. Combine sums from left to right or in
  adjacent pairs at each level, respectively.
* ``subnormals``: set to ``False`` to flush tiny results to signed zero before
  rounding. By default, the accumulator supports subnormals if either operand does.

.. versionadded:: 0.6
    The ``dot_size``, ``accumulators``, ``distribution``, ``reduction``, and
    ``subnormals`` settings.

Examples
--------

>>> import numpy as np
>>> from apytypes import APyFloatArray, QuantizationMode
>>> from apytypes import APyFloatAccumulatorContext

>>> An = np.random.normal(1, 2, size=(100, 100))
>>> A = APyFloatArray.from_float(An, exp_bits=5, man_bits=10)

>>> bn = np.random.uniform(0, 1, size=100),
>>> b = APyFloatArray.from_float(bn, exp_bits=5, man_bits=10)

Normal matrix multiplication

>>> c = A @ b.T

Matrix multiplication using stochastic quantization and a wider accumulator

>>> m = QuantizationMode.STOCH_WEIGHTED
>>> with APyFloatAccumulatorContext(exp_bits=6, man_bits=15, quantization=m):
...     d = A @ b.T


If no quantization mode is specified to the accumulator context it will fallback to the
mode set globally, see :class:`APyFloatQuantizationContext`.
"""

APyFixed.__doc__ = r"""
Class for configurable scalar fixed-point formats.

:class:`APyFixed` is an arbitrary precision two's complement fixed-point scalar type. In
many ways it behaves like the built-in Python types :class:`int` and :class:`float`, in
that it can be used within ordinary arithmetic expressions. Every fixed-point instance
has an associated word length, determined by its :attr:`bits`, :attr:`int_bits`, and
:attr:`frac_bits` bit specifiers. These specifiers determine the location of the binary
fix-point and the total word length. Only two of three bit specifiers need to be set to
uniquely determine the complete fixed-point format.

.. versionadded:: 0.6
    Arithmetic with Python :class:`complex` numbers returns an :class:`APyCFixed`.

In general, the fixed-point representation is described by

.. math::

    \underbrace{
        \underbrace{
            x_{n-1} \; x_{n-2} \; \ldots \; x_{k+1} \; x_{k}
        }_{\texttt{int\_bits}}
        \; . \;
        \underbrace{
            x_{k-1} \; x_{k-2} \; \ldots \; x_{1} \; x_{0}
        }_{\texttt{frac\_bits}}
    }_{\texttt{bits}}

The following is an example of a fixed-point number with :code:`bits=8`,
:code:`int_bits=5`, and :code:`frac_bits=3`, that has a stored value of -6.625

.. math::

    \begin{align*}
        1 \, 1 \, 0 \, 0 \, 1 \,.\, 0 \, 1 \, 1_{2} = \frac{-53_{10}}{2^3} = -6.625_{10}
    \end{align*}

APyFixed uses static word-length inference to determine word lengths of results to
arithmetic operations. This ensures that overflow or quantization **never** occurs
unless explicitly instructed to by a user through the :func:`cast` method. The following
table shows word lengths of elementary arithmetic operations.


.. note::
    For real-valued fixed-point array formats, see :class:`APyFixedArray`. For \
    complex-valued fixed-point formats, see :class:`APyCFixed` and
    :class:`APyCFixedArray`.

.. list-table:: Word-length of fixed-point arithmetic operations using
                :class:`APyFixed`
   :widths: 12 44 44
   :header-rows: 1

   * - Operation
     - Result :attr:`int_bits`
     - Result :attr:`frac_bits`
   * - :code:`a + b`
     - :code:`max(a.int_bits, b.int_bits) + 1`
     - :code:`max(a.frac_bits, b.frac_bits)`
   * - :code:`a - b`
     - :code:`max(a.int_bits, b.int_bits) + 1`
     - :code:`max(a.frac_bits, b.frac_bits)`
   * - :code:`a * b`
     - :code:`a.int_bits + b.int_bits`
     - :code:`a.frac_bits + b.frac_bits`
   * - :code:`a / b`
     - :code:`a.int_bits + b.frac_bits + 1`
     - :code:`a.frac_bits + b.int_bits`
   * - :code:`-a`
     - :code:`a.int_bits + 1`
     - :code:`a.frac_bits`
"""

APyFixedArray.__doc__ = r"""
Multidimensional array with a configurable fixed-point format.

.. versionadded:: 0.6
    Arithmetic with Python :class:`complex` numbers returns an :class:`APyCFixedArray`.
"""

APyCFixed.__doc__ = r"""
Class for configurable complex-valued scalar fixed-point formats.

.. versionadded:: 0.3

:class:`APyCFixed` is an arbitrary precision complex-valued two's complement fixed-point
scalar type. In many ways it behaves like the built-in Python type :class:`complex` in
that it can be used within ordinary arithmetic expressions that allows complex numbers.
Every fixed-point instance has an associated word length, determined by its
:attr:`bits`, :attr:`int_bits`, and :attr:`frac_bits` bit specifiers. These specifiers
determine the location of the binary fix-point and the total word length. Both the real
and imaginary part share bit specifiers, and the total number of bits in an
:class:`APyCFixed` is :code:`2 * bits`. Only two of three bit specifiers need to be set
to uniquely determine the complete fixed-point format.

.. versionadded:: 0.6
    Specialized multiplication and division with real fixed-point operands.
    Multiplication by a real operand needs no extra integer bit, unlike
    multiplication by a complex operand.


.. note::
    For complex-valued fixed-point arrays, see :class:`APyCFixedArray`. For real-valued
    fixed-point formats, see :class:`APyFixed` and :class:`APyFixedArray`.

.. list-table:: Word-length of fixed-point arithmetic operations using
                :class:`APyCFixed`
   :widths: 12 44 44
   :header-rows: 1

   * - Operation
     - Result :attr:`int_bits`
     - Result :attr:`frac_bits`
   * - :code:`a + b`
     - :code:`max(a.int_bits, b.int_bits) + 1`
     - :code:`max(a.frac_bits, b.frac_bits)`
   * - :code:`a - b`
     - :code:`max(a.int_bits, b.int_bits) + 1`
     - :code:`max(a.frac_bits, b.frac_bits)`
   * - :code:`a * b`
     - :code:`a.int_bits + b.int_bits + 1`
     - :code:`a.frac_bits + b.frac_bits`
   * - :code:`a / b`
     - :code:`a.int_bits + b.frac_bits + 1`
     - :code:`a.frac_bits + b.int_bits`
   * - :code:`-a`
     - :code:`a.int_bits + 1`
     - :code:`a.frac_bits`
"""


APyCFixedArray.__doc__ = r"""
Class for configurable complex-valued array fixed-point formats.

.. versionadded:: 0.3

.. versionadded:: 0.6
    Specialized multiplication and division with real fixed-point operands,
    and matrix multiplication with :class:`APyFixedArray` in either order.

.. note::
    For real-valued fixed-point formats, see :class:`APyFixed` and
    :class:`APyFixedArray`.
"""

APyCFloat.__doc__ = r"""
Class for configurable complex-valued scalar floating-point formats.

.. versionadded:: 0.4

.. note::
    For real-valued floating-point formats, see :class:`APyFloat` and
    :class:`APyFloatArray`.

"""


APyCFloatArray.__doc__ = r"""
Class for configurable complex-valued array floating-point formats.

.. versionadded:: 0.4

.. note::
    For real-valued floating-point formats, see :class:`APyFloat` and
    :class:`APyFloatArray`.

"""

numbers.Complex.register(APyCFixed)
numbers.Complex.register(APyCFloat)
numbers.Real.register(APyFixed)
numbers.Real.register(APyFloat)

# NumPy would otherwise convert APyTypes operands before trying reflected operators.
for _cls in (
    APyFixed,
    APyCFixed,
    APyFloat,
    APyCFloat,
    APyFixedArray,
    APyCFixedArray,
    APyFloatArray,
    APyCFloatArray,
):
    _cls.__array_ufunc__ = _array_ufunc
