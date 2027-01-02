import enum
import types
from collections.abc import Iterable, Sequence
from typing import Annotated, Any, Literal, overload

import numpy
from numpy.typing import NDArray

class ComplexDivisionMode(enum.Enum):
    """Algorithms for complex floating-point division."""

    SMITH = 0
    """Smith's ratio method (default)."""

    MSVC = 1
    """Smith's method with MSVC tie breaking."""

    GCC = 2
    """GCC-style scaled ratio method."""

    LLVM = 3
    """LLVM-style scaled conjugate method."""

    DIRECT = 4
    """Unscaled conjugate method."""

    EXACT = 5
    """Round only the final components."""

def get_complex_division_mode() -> ComplexDivisionMode:
    """Return the current thread's complex floating-point division mode."""

def set_complex_division_mode(mode: ComplexDivisionMode) -> None:
    """Set the complex floating-point division mode for the current thread."""

class QuantizationMode(enum.Enum):
    TO_NEG = 0
    """Alias. Round towards negative infinity."""

    TO_ZERO = 2
    """Alias. Round towards zero."""

    TO_POS = 1
    """Alias. Round towards positive infinity."""

    TO_AWAY = 3
    """Alias. Truncate away from zero."""

    TIES_ZERO = 6
    """Alias. Round to nearest, ties toward zero."""

    TIES_AWAY = 7
    """Alias. Round to nearest, ties away from zero."""

    TIES_EVEN = 9
    """Alias. Round to nearest, ties to even."""

    TIES_ODD = 10
    """Alias. Round to nearest, ties to odd."""

    TIES_NEG = 8
    """Alias. Round to nearest, ties towards negative infinity."""

    TIES_POS = 5
    """Alias. Round to nearest, ties towards positive infinity."""

    TRN = 0
    """Truncation (remove bits, round towards negative infinity"""

    TRN_ZERO = 2
    """Unbiased magnitude truncation (round towards zero)."""

    TRN_INF = 1
    """Round towards positive infinity."""

    TRN_AWAY = 3
    """Truncate away from zero."""

    TRN_MAG = 4
    """
    Magnitude truncation (round towards zero), fixed-point friendly variant (add
    sign-bit).
    """

    RND = 5
    """
    Round to nearest, ties towards positive infinity (standard 'round' for
    fixed-point).
    """

    RND_ZERO = 6
    """Round to nearest, ties toward zero."""

    RND_INF = 7
    """Round to nearest, ties away from zero."""

    RND_MIN_INF = 8
    """Round to nearest, ties toward negative infinity."""

    RND_CONV = 9
    """Round to nearest, ties to even."""

    RND_CONV_ODD = 10
    """Round to nearest, ties to odd."""

    JAM = 11
    """Jamming/von Neumann rounding. Set LSB to 1."""

    JAM_UNBIASED = 12
    """
    Unbiased jamming/von Neumann rounding. Set LSB to 1 unless the previous LSB
    and all the removed bits are 0.
    """

    STOCH_WEIGHTED = 13
    """Stochastic rounding. Probability depends on the bits to remove."""

    STOCH_EQUAL = 14
    """Stochastic rounding with equal probability."""

class OverflowMode(enum.Enum):
    WRAP = 0
    """Two's complement overflow. Remove MSBs."""

    SAT = 1
    """Saturate to the closest of most positive and most negative value."""

    NUMERIC_STD = 2
    """
    Remove MSBs, but keep the most significant bit. As ieee.numeric_std resize
    for signed.
    """

    ERROR = 3
    """
    Raise :exc:`OverflowError` if the quantized value does not fit.

    .. versionadded:: 0.6
    """

class ThirdPartyArrayLibrary(enum.Enum):
    NUMPY = 0
    """NumPy ndarray."""

    PYTORCH = 1
    """PyTorch tensor."""

    TENSORFLOW = 2
    """TensorFlow tensor."""

    JAX = 3
    """JAX array."""

    CUPY = 4
    """CuPy array."""

class ConvolutionMode(enum.Enum):
    FULL = 0
    """
    Full convolution for each point of overlap.

    The resulting single-dimensional shape will have length :code:`N + M - 1`.
    Boundary effects occurs for points where the sequences do not overlap
    completely.
    """

    SAME = 1
    """
    Convolution of length :code:`max(M, N)`.

    Boundary effects still occur around the edges of the result.
    """

    VALID = 2
    """
    Convolution for each point of full overlap.

    The resulting single-dimensional shape will have length :code:`max(M, N) -
    min(M, N) + 1`.
    """

def set_float_quantization_mode(mode: QuantizationMode) -> None:
    """
    Set current quantization context.

    Parameters
    ----------
    mode : :class:`QuantizationMode`
        The quantization mode to use.

    See Also
    --------
    get_float_quantization_mode
    """

def get_float_quantization_mode() -> QuantizationMode:
    """
    Get current quantization context.

    Returns
    -------
    :class:`QuantizationMode`

    See Also
    --------
    set_float_quantization_mode
    """

def set_float_quantization_seed(seed: int) -> None:
    """
    Reset the floating-point default stochastic quantization engine.

    Parameters
    ----------
    seed : :class:`int`
        The quantization seed passed to the default engine.
    """

def set_fixed_quantization_seed(seed: int) -> None:
    """
    Reset the fixed-point default stochastic quantization engine.

    Parameters
    ----------
    seed : :class:`int`
        The quantization seed passed to the default engine.
    """

def get_float_quantization_seed() -> int:
    """
    Return the currently used floating-point quantization seed.

    Returns
    -------
    :class:`int`
    """

def get_fixed_quantization_seed() -> int:
    """
    Return the currently used fixed-point quantization seed.

    Returns
    -------
    :class:`int`
    """

def get_fixed_quantization_mode() -> QuantizationMode:
    """
    Return the current thread's fixed-point quantization mode.

    This is the default when ``quantization`` is omitted from ``cast()``.
    Equivalent modes use the fixed-point name, e.g. ``TRN`` for ``TO_NEG``.

    .. versionadded:: 0.6

    Returns
    -------
    :class:`QuantizationMode`

    See Also
    --------
    APyFixedCastContext
    get_fixed_overflow_mode
    """

def get_fixed_overflow_mode() -> OverflowMode:
    """
    Return the current thread's fixed-point overflow mode.

    This is the default when ``overflow`` is omitted from ``cast()``.

    .. versionadded:: 0.6

    Returns
    -------
    :class:`OverflowMode`

    See Also
    --------
    APyFixedCastContext
    get_fixed_quantization_mode
    """

def get_fixed_conversion_overflow_mode() -> OverflowMode:
    """
    Return the current thread's overflow mode for fixed-point numeric constructors. The initial mode is :class:`OverflowMode.WRAP`.
    """

def set_fixed_conversion_overflow_mode(overflow_mode: OverflowMode) -> None:
    """
    Set the current thread's default overflow mode for fixed-point numeric constructors. This does not change casts or accumulator settings.
    """

@overload
def set_array_library(array_lib: ThirdPartyArrayLibrary) -> None: ...
@overload
def set_array_library(arg: str, /) -> None:
    """
    Set the preferred third-party array library returned when nothing else is
    specified.

    The preferred third-party array library is used only when APyTypes needs to
    return a non-APyTypes array, and when no third-party array library is
    specified explicitly. For example, when two APyTypes' arrays are compared
    against one another, the resulting array of `bool` will have the type
    specified by this function.

    The preferred third-party array library is a global state. When loading in
    the APyTypes module, it is set to :class:`ThirdPartyArrayLibrary.NUMPY`.

    Parameters
    ----------
    array_lib : { "numpy", "pytorch", "tensorflow", "jax", "cupy" } or :class:`ThirdPartyArrayLibrary`
        Preferred third-party array library to use.
    """

def get_array_library() -> ThirdPartyArrayLibrary:
    """
    Return the preferred third-party array library in use with APyTypes.

    See Also
    --------
    set_array_library

    Returns
    -------
    :class:`ThirdPartyArrayLibrary`
        The preferred third-party array library in use.
    """

def n_threads() -> int:
    """
    Return the number of threads active in the APyTypes thread pool.

    On startup, a suitable number of threads is automatically determined by
    APyTypes, unless the environment variable `APYTYPES_THREAD_COUNT` is set. In
    that case, the thread pool is initialized with `int(APYTYPES_THREAD_COUNT)`
    number of threads.

    .. versionadded:: 0.5

    Returns
    -------
    :class:`int`
        Number of threads in the APyTypes thread pool.
    """

def reset_thread_pool(n_threads: int) -> None:
    """
    Reset the APyTypes thread pool with a new thread count.

    If `n_threads == 0`, the thread pool will determine a suitable number of
    threads on its own.

    .. versionadded:: 0.5

    Parameters
    ----------
    n_threads : :class:`int`
        Number of threads in the new thread pool. Zero to let APyTypes decide.
    """

class APyCFixed:
    """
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

    @overload
    def __init__(
        self,
        bit_pattern: int,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> None:
        """
        Construct an :class:`APyCFixed` from a bit pattern.

        `spec` may be any real or complex fixed-point scalar or array. Only its
        bit-specifiers are used, and it cannot be combined with explicit
        bit-specifiers.

        .. versionadded:: 0.6
        """

    @overload
    def __init__(
        self,
        bit_pattern: tuple[int, int],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> None:
        """
        Construct an :class:`APyCFixed` from real and imaginary bit patterns.

        `spec` may be any real or complex fixed-point scalar or array. Only its
        bit-specifiers are used, and it cannot be combined with explicit
        bit-specifiers.

        .. versionadded:: 0.6
        """

    def copy(self) -> APyCFixed:
        """
        Create a copy of the object.

        .. versionadded:: 0.3
        """

    def __copy__(self) -> APyCFixed: ...
    def __deepcopy__(self, memo: dict[int, Any]) -> APyCFixed: ...
    def __getstate__(self) -> tuple[int, int, list[int]]: ...
    def __setstate__(self, arg: tuple[int, int, Sequence[int]], /) -> None: ...
    @overload
    def __eq__(self, arg: APyCFixed, /) -> bool: ...
    @overload
    def __eq__(self, arg: int, /) -> bool: ...
    @overload
    def __eq__(self, arg: float, /) -> bool: ...
    @overload
    def __eq__(self, arg: complex, /) -> bool: ...
    @overload
    def __eq__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __ne__(self, arg: APyCFixed, /) -> bool: ...
    @overload
    def __ne__(self, arg: int, /) -> bool: ...
    @overload
    def __ne__(self, arg: float, /) -> bool: ...
    @overload
    def __ne__(self, arg: complex, /) -> bool: ...
    @overload
    def __ne__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __add__(self, arg: APyCFixed, /) -> APyCFixed: ...
    @overload
    def __add__(self, arg: int, /) -> APyCFixed: ...
    @overload
    def __add__(self, arg: float, /) -> APyCFixed: ...
    @overload
    def __add__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __add__(self, arg: APyFixed, /) -> APyCFixed: ...
    @overload
    def __add__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: APyCFixed, /) -> APyCFixed: ...
    @overload
    def __sub__(self, arg: int, /) -> APyCFixed: ...
    @overload
    def __sub__(self, arg: float, /) -> APyCFixed: ...
    @overload
    def __sub__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __sub__(self, arg: APyFixed, /) -> APyCFixed: ...
    @overload
    def __sub__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: APyCFixed, /) -> APyCFixed: ...
    @overload
    def __mul__(self, arg: int, /) -> APyCFixed: ...
    @overload
    def __mul__(self, arg: float, /) -> APyCFixed: ...
    @overload
    def __mul__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __mul__(self, arg: APyFixed, /) -> APyCFixed: ...
    @overload
    def __mul__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: APyCFixed, /) -> APyCFixed: ...
    @overload
    def __truediv__(self, arg: int, /) -> APyCFixed: ...
    @overload
    def __truediv__(self, arg: float, /) -> APyCFixed: ...
    @overload
    def __truediv__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __truediv__(self, arg: APyFixed, /) -> APyCFixed: ...
    @overload
    def __truediv__(self, arg: NDArray, /) -> APyCFixedArray: ...
    def __neg__(self) -> APyCFixed: ...
    def __pos__(self) -> APyCFixed: ...
    def __ilshift__(self, arg: int, /) -> APyCFixed: ...
    def __irshift__(self, arg: int, /) -> APyCFixed: ...
    @overload
    def __radd__(self, arg: int, /) -> APyCFixed: ...
    @overload
    def __radd__(self, arg: float, /) -> APyCFixed: ...
    @overload
    def __radd__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __radd__(self, arg: APyFixed, /) -> APyCFixed: ...
    @overload
    def __radd__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: int, /) -> APyCFixed: ...
    @overload
    def __rsub__(self, arg: float, /) -> APyCFixed: ...
    @overload
    def __rsub__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __rsub__(self, arg: APyFixed, /) -> APyCFixed: ...
    @overload
    def __rsub__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: int, /) -> APyCFixed: ...
    @overload
    def __rmul__(self, arg: float, /) -> APyCFixed: ...
    @overload
    def __rmul__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __rmul__(self, arg: APyFixed, /) -> APyCFixed: ...
    @overload
    def __rmul__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: int, /) -> APyCFixed: ...
    @overload
    def __rtruediv__(self, arg: float, /) -> APyCFixed: ...
    @overload
    def __rtruediv__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __rtruediv__(self, arg: APyFixed, /) -> APyCFixed: ...
    @overload
    def __rtruediv__(self, arg: NDArray, /) -> APyCFixedArray: ...
    def __and__(self, arg: APyCFixed, /) -> APyCFixed:
        """
        Return the bitwise AND after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __or__(self, arg: APyCFixed, /) -> APyCFixed:
        """
        Return the bitwise OR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __xor__(self, arg: APyCFixed, /) -> APyCFixed:
        """
        Return the bitwise XOR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __invert__(self) -> APyCFixed: ...
    @property
    def real(self) -> APyFixed:
        """
        Real part.

        Returns
        -------
        :class:`APyFixed`
        """

    @property
    def imag(self) -> APyFixed:
        """
        Imaginary part.

        Returns
        -------
        :class:`APyFixed`
        """

    def to_bits(self) -> tuple[int, int]:
        """
        Return underlying bit-pattern in a :class:`tuple` of :class:`int`.

        Examples
        --------
        Create complex-valued fixed-point number `fx_a` of value -5.75 + 2j and
        show its bit pattern (real, imag)

        >>> import apytypes as apy
        >>> fx_a = apy.fx(-5.75 + 2j, int_bits=4, frac_bits=4)
        >>> fx_a.to_bits()
        (164, 32)

        Returns
        -------
        :class:`tuple` of :class:`int`
        """

    @property
    def bits(self) -> int:
        """
        Total number of bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def frac_bits(self) -> int:
        """
        Number of fractional bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def int_bits(self) -> int:
        """
        Number of integer bits.

        Returns
        -------
        :class:`int`
        """

    def is_identical(self, other: APyCFixed | APyCFixedArray) -> bool:
        """
        Test if two fixed-point objects are exactly identical.

        Two `APyCFixed` objects are considered exactly identical if, and only if,
        they represent the same fixed-point value, and have the exact same
        bit-specification (`bits`, `int_bits`, and `frac_bits`). This is a more
        restrictive test than ``==``,  that only tests equality of the numerical
        fixed-point value.

        Parameters
        ----------
        other : :class:`APyCFixed`
            The fixed-point number to test identicality against

        Examples
        --------
        Complex-valued fixed-point `fx_a` and `fx_b`. They are equal, as they store
        the same value, but they are *not* identical as the differ in the `int_bits`
        specifier.

        >>> import apytypes as apy
        >>> fx_a = apy.fx(2.0 + 3.0j, int_bits=3, frac_bits=3)
        >>> fx_b = apy.fx(2.0 + 3.0j, int_bits=4, frac_bits=3)
        >>> fx_a == fx_b
        True
        >>> fx_a.is_identical(fx_b)
        False

        Returns
        -------
        :class:`bool`
        """

    @property
    def leading_ones(self) -> int:
        """
        Number of leading ones.

        Minimum of real and imaginary parts.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`int`
        """

    @property
    def leading_zeros(self) -> int:
        """
        Number of leading zeros.

        Minimum of real and imaginary parts.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`int`
        """

    @property
    def leading_signs(self) -> int:
        """
        Number of leading sign-bits.

        That is, the number of bits that is identical to the most significant bit.

        Minimum of real and imaginary parts.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`int`
        """

    @property
    def trailing_zeros(self) -> int:
        """
        Number of trailing zeros.

        Minimum of real and imaginary parts.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`int`
        """

    @property
    def is_zero(self) -> bool:
        """True if the value equals zero, false otherwise."""

    def cast(
        self,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        quantization: QuantizationMode | None = None,
        overflow: OverflowMode | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyCFixed:
        """
        Change format of the complex-valued fixed-point number.

        This is the primary method for performing quantization and
        overflowing/saturation when dealing with APyTypes fixed-point numbers.
        The specified quantization and overflow are applied piecewise to the real and
        imaginary part.

        Specify only `int_bits` to keep the current `frac_bits`, or only
        `frac_bits` to keep the current `int_bits`. You can also specify any
        two of `bits`, `int_bits`, and `frac_bits`. `bits` alone is not enough.

        Parameters
        ----------
        int_bits : :class:`int`, optional
            Number of integer bits in the result.
        frac_bits : :class:`int`, optional
            Number of fractional bits in the result.
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use in this cast.
        overflow : :class:`OverflowMode`, optional
            Overflowing mode to use in this cast.
        bits : :class:`int`, optional
            Total number of bits in the result.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the result format. Real and complex types are
            both accepted; only bit-specifiers are used. Cannot be combined with
            explicit bit-specifiers.

            .. versionadded:: 0.6

        Examples
        --------
        >>> import apytypes as apy
        >>> fx = apy.fx(2.125 + 1.625j, int_bits=3, frac_bits=3)

        Truncation: 2.0 + 1.5j

        >>> fx.cast(frac_bits=2, quantization=apy.QuantizationMode.TRN)
        APyCFixed((8, 6), int_bits=3, frac_bits=2)

        Fixed-point rounding: 2.25 + 1.75j

        >>> fx.cast(frac_bits=2, quantization=apy.QuantizationMode.RND)
        APyCFixed((9, 7), int_bits=3, frac_bits=2)

        Two's complement overflowing: -1.875 + 1.625j

        >>> fx.cast(int_bits=2, overflow=apy.OverflowMode.WRAP)
        APyCFixed((17, 13), int_bits=2, frac_bits=3)

        Returns
        -------
        :class:`APyCFixed`
        """

    def conj(self) -> APyCFixed:
        """
        Return complex conjugate.

        The complex conjugate has one additional integer bit so that the result
        never overflows.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyCFixed`
        """

    def __repr__(self) -> str: ...
    def __str__(self, base: int = 10) -> str: ...
    def __bool__(self) -> bool:
        """
        Return whether the value is nonzero.

        .. versionadded:: 0.6
        """

    def __complex__(self) -> complex: ...
    def __lshift__(self, shift_amnt: int) -> APyCFixed: ...
    def __rshift__(self, shift_amnt: int) -> APyCFixed: ...
    @staticmethod
    def from_complex(
        value: object,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
        overflow_mode: OverflowMode | None = None,
    ) -> APyCFixed:
        """
        Create an :class:`APyCFixed` object from an :class:`int`, :class:`float`,
        :class:`complex`, :class:`APyFixed`, :class:`APyFloat`, or :class:`APyCFixed`.

        .. attention::
            It is in all cases better to use :func:`~apytypes.APyCFixed.cast` to
            create an :class:`APyCFixed` from an :class:`APyCFixed`.

        The input is rounded to nearest, ties away from zero
        (:class:`QuantizationMode.RND_INF`), before handling overflow.
        Specify two of `bits`, `int_bits`, `frac_bits`, or supply `spec`.

        Parameters
        ----------
        value : :class:`int`, :class:`float`, :class:`complex`
            Value to initialize from
        int_bits : :class:`int`, optional
            Number of integer bits in the created fixed-point object
        frac_bits : :class:`int`, optional
            Number of fractional bits in the created fixed-point object
        bits : :class:`int`, optional
            Total number of bits in the created fixed-point object
        overflow_mode : :class:`OverflowMode`, optional
            Override the current fixed-point conversion overflow mode
            (initially :class:`OverflowMode.WRAP`). Use :class:`OverflowMode.SAT`
            to saturate or :class:`OverflowMode.ERROR` to raise :exc:`OverflowError`.

            .. versionadded:: 0.6
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the output format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Examples
        --------
        Complex-valued fixed-point `fx_a`, initialized from the complex number 1.234
        + 0.4j, rounded to 1.25 + 0.5j as it is the closest representable number.

        >>> import apytypes as apy
        >>> fx_a = apy.APyCFixed.from_complex(1.234 + 0.4j, int_bits=2, frac_bits=2)
        >>> fx_a
        APyCFixed((5, 2), int_bits=2, frac_bits=2)
        >>> print(fx_a)
        (1.25+0.5j)

        Returns
        -------
        :class:`APyCFixed`
        """

    @staticmethod
    def from_float(
        value: object,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
        overflow_mode: OverflowMode | None = None,
    ) -> APyCFixed:
        """
        Alias for :func:`~apytypes.APyCFixed.from_complex`.

        `spec` accepts a real or complex fixed-point scalar or array and copies
        only its bit-specifiers.

        .. versionadded:: 0.6
        """

    @staticmethod
    def from_number(
        value: object,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
        overflow_mode: OverflowMode | None = None,
    ) -> APyCFixed:
        """
        Alias for :func:`~apytypes.APyCFixed.from_complex`.

        `spec` accepts a real or complex fixed-point scalar or array and copies
        only its bit-specifiers.

        .. versionadded:: 0.6
        """

class APyCFixedArray:
    """
    Class for configurable complex-valued array fixed-point formats.

    .. versionadded:: 0.3

    .. versionadded:: 0.6
        Specialized multiplication and division with real fixed-point operands,
        and matrix multiplication with :class:`APyFixedArray` in either order.

    .. note::
        For real-valued fixed-point formats, see :class:`APyFixed` and
        :class:`APyFixedArray`.
    """

    def __init__(
        self,
        bit_pattern_sequence: Iterable[Any],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> None:
        """
        Construct an :class:`APyCFixedArray` from bit patterns.

        `spec` may be any real or complex fixed-point scalar or array. Only its
        bit-specifiers are used, and it cannot be combined with explicit
        bit-specifiers.

        .. versionadded:: 0.6
        """

    def copy(self) -> APyCFixedArray:
        """
        Create a copy of the object.

        .. versionadded:: 0.3
        """

    def __copy__(self) -> APyCFixedArray: ...
    def __deepcopy__(self, memo: dict[int, Any]) -> APyCFixedArray: ...
    def __getstate__(self) -> tuple[int, int, list[int], list[int]]: ...
    def __setstate__(
        self, arg: tuple[int, int, Sequence[int], Sequence[int]], /
    ) -> None: ...
    @overload
    def __add__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __add__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __add__(self, arg: APyFixed, /) -> APyCFixedArray: ...
    @overload
    def __add__(self, arg: APyFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __add__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __add__(self, arg: float, /) -> APyCFixedArray: ...
    @overload
    def __add__(self, arg: int, /) -> APyCFixedArray: ...
    @overload
    def __add__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: APyFixed, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: APyFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: float, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: int, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: APyFixed, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: APyFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: float, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: int, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: APyFixed, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: APyFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: float, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: int, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: NDArray, /) -> APyCFixedArray: ...
    def __neg__(self) -> APyCFixedArray: ...
    def __pos__(self) -> APyCFixedArray: ...
    def __ilshift__(self, arg: int, /) -> APyCFixedArray: ...
    def __irshift__(self, arg: int, /) -> APyCFixedArray: ...
    def __lshift__(self, arg: int, /) -> APyCFixedArray: ...
    def __rshift__(self, arg: int, /) -> APyCFixedArray: ...
    @overload
    def __eq__(self, arg: APyCFixedArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: APyCFixed, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: APyFixed, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: APyFixedArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: complex, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyCFixedArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyCFixed, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyFixed, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyFixedArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: complex, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __radd__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __radd__(self, arg: APyFixed, /) -> APyCFixedArray: ...
    @overload
    def __radd__(self, arg: APyFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __radd__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __radd__(self, arg: float, /) -> APyCFixedArray: ...
    @overload
    def __radd__(self, arg: int, /) -> APyCFixedArray: ...
    @overload
    def __radd__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: APyFixed, /) -> APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: APyFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: float, /) -> APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: int, /) -> APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: APyFixed, /) -> APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: APyFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: float, /) -> APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: int, /) -> APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: NDArray, /) -> APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: APyFixed, /) -> APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: APyFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: float, /) -> APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: int, /) -> APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: NDArray, /) -> APyCFixedArray: ...
    def __invert__(self) -> APyCFixedArray: ...
    @property
    def real(self) -> APyFixedArray:
        """
        Real part.

        Returns
        -------
        :class:`APyFixedArray`
        """

    @property
    def imag(self) -> APyFixedArray:
        """
        Imaginary part.

        Returns
        -------
        :class:`APyFixedArray`
        """

    @property
    def bits(self) -> int:
        """
        Total number of bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def int_bits(self) -> int:
        """
        Number of integer bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def frac_bits(self) -> int:
        """
        Number of fractional bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def shape(self) -> tuple[int, ...]:
        """
        The shape of the array.

        Returns
        -------
        :class:`tuple` of :class:`int`
        """

    @property
    def ndim(self) -> int:
        """
        Number of dimensions in the array.

        Returns
        -------
        :class:`int`
        """

    @property
    def T(self) -> APyCFixedArray:
        """
        The transposition of the array.

                   Equivalent to calling :func:`APyCFixedArray.transpose`.

                   Returns
                   -------
                   :class:`APyCFixedArray`
        """

    @property
    def H(self) -> APyCFixedArray:
        """
        The Hermitian transpose of the array.

        Equivalent to calling :func:`transpose` followed by :func:`conj`. The
        Hermitian transpose has one additional integer bit so that the result never
        overflows.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyCFixedArray`
        """

    def to_numpy(
        self, dtype: object | None = None, copy: bool | None = None
    ) -> NDArray[numpy.complex128]:
        """
        Return array as a :class:`numpy.ndarray` of :class:`numpy.complex128`.

        The returned array has the same `shape` and values as `self`. This
        method rounds away from infinity on ties.

        Parameters
        ----------
        dtype : :py:class:`numpy.dtype`
            The desired data type of the output array. This parameter is currently ignored.
        copy : :class:`bool`
            Whether to copy the data or not. Must be :code:`True` or :code:`None`.

        Returns
        -------
        :class:`numpy.ndarray`
        """

    def to_bits(
        self, numpy: bool = False
    ) -> (
        list
        | NDArray[numpy.uint64]
        | NDArray[numpy.uint32]
        | NDArray[numpy.uint16]
        | NDArray[numpy.uint8]
    ):
        """
        Return the underlying bit representations.

        Parameters
        ----------
        numpy : :class:`bool`, default: :code:`False`
            If :code:`True`, the bit representations are returned in a :class:`numpy.ndarray`,
            where the innermost dimension is of size 2, representing the real and imaginary parts.
            If :code:`False`, a :class:`list` of tuples is returned.

        Raises
        ------
        :class:`ValueError`
            If *numpy* is :code:`True` and the total number of bits is more than 64.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray.from_complex(
        ...     [2 + 1j, 3 - 1j, 4 + 2j, 5 - 3j], int_bits=5, frac_bits=0
        ... )
        >>> a.to_bits()
        [(2, 1), (3, 31), (4, 2), (5, 29)]
        >>> a.to_bits(numpy=True)
        array([[ 2,  1],
               [ 3, 31],
               [ 4,  2],
               [ 5, 29]], dtype=uint8)

        Returns
        -------
        :class:`list` of :class:`tuple` of :class:`int` or :class:`numpy.ndarray`
        """

    def reshape(self, new_shape: int | tuple[int, ...]) -> APyCFixedArray:
        """
        Reshape the APyCFixedArray to the specified shape without changing its data.

        Parameters
        ----------
        new_shape : :class:`tuple` of :class:`int`
            The new shape should be compatible with the original shape. If a
            dimension is -1, its value will be inferred from the length of the
            array and remaining dimensions. Only one dimension can be -1.

        Raises
        ------
        :class:`ValueError`
            If negative dimensions less than -1 are provided, if the total size
            of the new array is not unchanged and divisible by the known
            dimensions, or if the total number of elements does not match the
            original array.

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray.from_complex(
        ...     [2 + 1j, 3 - 1j, 4 + 2j, 5 - 3j], int_bits=5, frac_bits=0
        ... )
        >>> print(a)
        [2+1j, 3-1j, 4+2j, 5-3j]
        >>> print(a.reshape((2, 2)))
        [[2+1j, 3-1j],
         [4+2j, 5-3j]]
        >>> print(a.reshape((4, 1)))
        [[2+1j],
         [3-1j],
         [4+2j],
         [5-3j]]
        >>> print(a.reshape((2, -1)))
        [[2+1j, 3-1j],
         [4+2j, 5-3j]]

        Returns
        -------
        :class:`APyCFixedArray`
        """

    def flatten(self) -> APyCFixedArray:
        """
        Return a copy of the array collapsed into one dimension.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray.from_complex(
        ...     [[2 + 1j, 3 - 1j], [4 + 2j, 5 - 3j]], int_bits=7, frac_bits=0
        ... )
        >>> a
        APyCFixedArray([[  (2, 1), (3, 127)],
                        [  (4, 2), (5, 125)]], int_bits=7, frac_bits=0)
        >>> a.flatten()
        APyCFixedArray([  (2, 1), (3, 127),   (4, 2), (5, 125)], int_bits=7, frac_bits=0)

        Returns
        -------
        :class:`APyCFixedArray`
        """

    def ravel(self) -> APyCFixedArray:
        """
        Return a copy of the array collapsed into one dimension. Same as flatten
        with current memory-copy model.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray.from_complex(
        ...     [[2 + 1j, 3 - 1j], [4 + 2j, 5 - 3j]], int_bits=7, frac_bits=0
        ... )
        >>> a
        APyCFixedArray([[  (2, 1), (3, 127)],
                        [  (4, 2), (5, 125)]], int_bits=7, frac_bits=0)
        >>> a.ravel()
        APyCFixedArray([  (2, 1), (3, 127),   (4, 2), (5, 125)], int_bits=7, frac_bits=0)

        Returns
        -------
        :class:`APyCFixedArray`
        """

    def is_identical(self, other: object) -> bool:
        """
        Test if two :class:`APyCFixedArray` objects are identical.

        Two :class:`APyCFixedArray` objects are considered identical if, and only
        if

        - They represent exactly the same tensor shape
        - They store the exact same fixed-point values in all tensor elements
        - They have the exact same bit specification (`bits`, `int_bits`, and
          `frac_bits`) are all equal)

        Returns
        -------
        :class:`bool`
        """

    def swapaxes(self, axis1: int, axis2: int) -> APyCFixedArray:
        """
        Interchange two axes of an array.

        Parameters
        ----------
        axis1 : :class:`int`
            First axis.
        axis2 : :class:`int`
            Second axis.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray.from_complex(
        ...     [[1 - 1j, 2 + 1j, 3 - 1j]], int_bits=5, frac_bits=0
        ... )
        >>> print(a)
        [[1-1j, 2+1j, 3-1j]]
        >>> print(a.swapaxes(0, 1))
        [[1-1j],
         [2+1j],
         [3-1j]]

        >>> b = apy.APyCFixedArray.from_complex(
        ...     [
        ...         [[0 + 1j, 1 + 2j], [2 - 1j, 3 + 1j]],
        ...         [[4 + 2j, 5 - 2j], [6 + 2j, 7 + 0j]],
        ...     ],
        ...     int_bits=5,
        ...     frac_bits=0,
        ... )
        >>> print(b)
        [[[0+1j, 1+2j],
          [2-1j, 3+1j]],
        <BLANKLINE>
         [[4+2j, 5-2j],
          [6+2j, 7+0j]]]
        >>> print(b.swapaxes(0, 2))
        [[[0+1j, 4+2j],
          [2-1j, 6+2j]],
        <BLANKLINE>
         [[1+2j, 5-2j],
          [3+1j, 7+0j]]]

        Returns
        -------
        a_swapped : :class:`APyCFixedArray`
            Copy of `a` with axes swapped
        """

    def transpose(self, axes: tuple[int, ...] | None = None) -> APyCFixedArray:
        """
        Return copy of array with axes transposed.

        For a 1-D array, this return the same array.
        For a 2-D array, this is the standard matrix transpose.
        For an n-D array, if axes are given, their order indicates how the
        axes are permuted (see Examples). If axes are not provided, then
        ``a.transpose(a).shape == a.shape[::-1]``.

        Parameters
        ----------
        axes : :class:`tuple` of :class:`int`, optional
            If specified, it must be a tuple or list which contains a
            permutation of [0,1,...,N-1] where N is the number of axes of
            `a`. The `i`'th axis of the returned array will correspond to the
            axis numbered ``axes[i]`` of the input. If not specified,
            defaults to ``range(a.ndim)[::-1]``, which reverses the order of
            the axes.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray.from_complex(
        ...     [
        ...         [1.0 - 1.0j, 2.0 + 1.0j, 3.0 - 1.0j],
        ...         [-4.0 + 0.0j, -5.0 + 0.0j, -6.0 + 0.0j],
        ...     ],
        ...     int_bits=5,
        ...     frac_bits=0,
        ... )
        >>> print(a)
        [[ 1-1j,  2+1j,  3-1j],
         [-4+0j, -5+0j, -6+0j]]
        >>> print(a.transpose())
        [[ 1-1j, -4+0j],
         [ 2+1j, -5+0j],
         [ 3-1j, -6+0j]]

        >>> b = apy.APyCFixedArray.from_complex(
        ...     [1.0 - 1.0j] * 6, int_bits=5, frac_bits=0
        ... ).reshape((1, 2, 3))
        >>> b.transpose((1, 0, 2)).shape
        (2, 1, 3)
        >>> b.transpose((-2, -3, -1)).shape
        (2, 1, 3)

        Returns
        -------
        :class:`APyCFixedArray`
            `a` with its axes permuted.
        """

    def cast(
        self,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        quantization: QuantizationMode | None = None,
        overflow: OverflowMode | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyCFixedArray:
        """
        Change format of the fixed-point array.

        This is the primary method for performing quantization and
        overflowing/saturation when dealing with APyTypes fixed-point arrays.

        Specify only `int_bits` to keep the current `frac_bits`, or only
        `frac_bits` to keep the current `int_bits`. You can also specify any
        two of `bits`, `int_bits`, and `frac_bits`. `bits` alone is not enough.

        Parameters
        ----------
        int_bits : :class:`int`, optional
            Number of integer bits in the result.
        frac_bits : :class:`int`, optional
            Number of fractional bits in the result.
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use in this cast.
        overflow : :class:`OverflowMode`, optional
            Overflowing mode to use in this cast.
        bits : :class:`int`, optional
            Total number of bits in the result.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the result format. Real and complex types are
            both accepted; only bit-specifiers are used. Cannot be combined with
            explicit bit-specifiers.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFixedArray`
        """

    def broadcast_to(self, shape: int | tuple[int, ...]) -> APyCFixedArray:
        """
        Broadcast array to new shape.

        Parameters
        ----------
        shape : :class:`tuple` of :class:`int` or :class:`int`
            The shape to broadcast to. A single integer ``i`` is interpreted as
            ``(i,)``.

        Returns
        -------
        :class:`APyCFixedArray`
        """

    @overload
    def convolve(
        self, other: APyCFixedArray, mode: ConvolutionMode = ConvolutionMode.FULL
    ) -> APyCFixedArray:
        """
        Return the discrete linear convolution with another one-dimensional array.

        Requires that ``ndim = 1`` for both `self` and `other`.

        Parameters
        ----------
        other : :class:`APyCFixedArray`
            The one-dimensional array of length :code:`N` to convolve with.

        mode : :class:`ConvolutionMode` or {'full', 'same', 'valid'}, default: :class:`~ConvolutionMode.FULL`
            :class:`~ConvolutionMode.FULL`, 'full':
                Return the full convolution for each point of overlap. The
                resulting single-dimensional shape will have length :code:`N + M -
                1`. Boundary effects occurs for points where the `a` and `v` do not
                overlap completely.
            :class:`~ConvolutionMode.SAME`, 'same':
                Return a convolution of length :code:`max(M, N)`. Boundary effects
                still occur around the edges of the result.
            :class:`~ConvolutionMode.VALID`, 'valid':
                Return the convolution for each point of full overlap. The
                resulting single-dimensional shape will have length :code:`max(M, N)
                - min(M, N) + 1`

        Returns
        -------
        convolved : :class:`APyCFixedArray`
            The convolved array.
        """

    @overload
    def convolve(
        self, other: APyCFixedArray, mode: Literal["full", "same", "valid"] = "full"
    ) -> APyCFixedArray: ...
    def squeeze(self, axis: int | tuple[int, ...] | None = None) -> APyCFixedArray:
        """
        Remove axes of size one at the specified axis/axes.

        If no axis is given, remove all dimensions with size one.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axes to squeeze, a given axis with a size other than one will
            result in an error. No given axes  will be remove all dimensions
            of size one.

        Returns
        -------
        :class:`APyCFixedArray`

        Raises
        ------
        :class:`ValueError`
            If given an axis of a size other than one a ValueError will be
            thrown.
        :class:`IndexError`
            If a specified axis is outside of the existing number of
            dimensions for the array.
        """

    def sum(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyCFixedArray | APyCFixed:
        """
        Return the sum of the elements along specified axis/axes.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis/axes to summate across. Will summate the whole array if
            no int or tuple is specified.

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray([1, 2, 3, 4, 5, 6], int_bits=10, frac_bits=0)
        >>> a.sum()
        APyCFixed((21, 0), int_bits=13, frac_bits=0)

        Returns
        -------
        :class:`APyCFixedArray` or :class:`APyCFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of
            dimensions for the array.
        """

    def cumsum(self, axis: int | None = None) -> APyCFixedArray:
        """
        Return the cumulative sum of the elements along a given axes.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axes to summate across. If not given an axis it will return the
            cumulative sum of the flattened array.

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray.from_complex(
        ...     [[1 + 1j, 2 + 3j, 3 - 2j], [4 - 1j, 5 + 2j, 6 + 0j]],
        ...     int_bits=10,
        ...     frac_bits=0,
        ... )
        >>> print(a)
        [[1+1j, 2+3j, 3-2j],
         [4-1j, 5+2j, 6+0j]]

        >>> print(a.cumsum())
        [ 1+1j,  3+4j,  6+2j, 10+1j, 15+3j, 21+3j]

        >>> print(a.cumsum(0))
        [[1+1j, 2+3j, 3-2j],
         [5+0j, 7+5j, 9-2j]]

        >>> print(a.cumsum(1))
        [[ 1+1j,  3+4j,  6+2j],
         [ 4-1j,  9+1j, 15+1j]]

        Returns
        -------
        :class:`APyCFixedArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nansum(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyCFixedArray | APyCFixed:
        """
        Return the sum of the elements along specified axis/axes treating NaN as 0.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis/axes to summate across. Will summate the whole array if
            no int or tuple is specified.

        Returns
        -------
        :class:`APyCFixedArray` or :class:`APyCFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of
            dimensions for the array.
        """

    def nancumsum(self, axis: int | None = None) -> APyCFixedArray:
        """
        Return the cumulative sum of the elements along a given axis treating NaN as 0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to summate across. If not given an axis it will return the
            cumulative sum of the flattened array.

        Returns
        -------
        :class:`APyCFixedArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def prod(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyCFixedArray | APyCFixed:
        """
        Return the product of the elements along specified axis/axes.

        The number of integer bits of the product is :math:`\\texttt{int\\_bits}_{\\texttt{result}} = N \\times (\\texttt{int\\_bits} - 1) + 2 + \\left\\lceil \\frac{N}{2} \\right\\rceil`,
        where :math:`N` is the number of elements in the product.


        Parameters
        ----------
        axis : :class:`tuple`, int, optional
            The axis/axes to calculate the product across. If not given an axis it
            will return the product of the flattened array.

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray.from_complex(
        ...     [1, 2 + 1j, 3 + 3j, -4 + 1j, 5 - 2j, 6 - 3j], int_bits=10, frac_bits=0
        ... )
        >>> a.prod()
        APyCFixed((576460752303422093, 576460752303423263), int_bits=59, frac_bits=0)
        >>> print(a.prod())
        (-1395-225j)

        Returns
        -------
        :class:`APyCFixedArray` or :class:`APyCFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def cumprod(self, axis: int | None = None) -> APyCFixedArray:
        """
        Return the cumulative product of the elements along a given axes.

        For the cumulative product, the number of integer bits is :math:`\\texttt{int\\_bits}_{\\texttt{result}} = N \\times (\\texttt{int\\_bits} - 1) + 2 + \\left\\lceil \\frac{N}{2} \\right\\rceil` and
        the number of fractional bits is :math:`\\texttt{frac\\_bits}_{\\texttt{result}} = \\max\\{N \\times \\texttt{frac\\_bits}, \\texttt{frac\\_bits}\\}`,
        where :math:`N` is the number of elements in the product.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axes to calculate the product across. If not given an axis it will
            return the cumulative product of the flattened array.

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray.from_complex(
        ...     [[1 + 1j, 2 + 1j, 3 + 2j], [4 - 2j, 5 + 2j, 6 + 1j]],
        ...     int_bits=10,
        ...     frac_bits=0,
        ... )
        >>> print(a)
        [[1+1j, 2+1j, 3+2j],
         [4-2j, 5+2j, 6+1j]]
        >>> print(a.cumprod())
        [      1+1j,       1+3j,     -3+11j,     10+50j,   -50+270j, -570+1570j]

        >>> print(a.cumprod(0))
        [[  1+1j,   2+1j,   3+2j],
         [  6+2j,   8+9j, 16+15j]]

        >>> print(a.cumprod(1))
        [[   1+1j,    1+3j,  -3+11j],
         [   4-2j,   24-2j, 146+12j]]

        Returns
        -------
        :class:`APyCFixedArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nanprod(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyCFixedArray | APyCFixed:
        """
        Return the product of the elements along a given axis treating NaN as 0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to calculate the product across. If not given an axis it
            will return the product of the flattened array.

        Returns
        -------
        :class:`APyCFixedArray` or :class:`APyCFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions
            for the array.
        """

    def nancumprod(self, axis: int | None = None) -> APyCFixedArray:
        """
        Return the cumulative product of the elements along a given axis
        treating NaN as 0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to calculate the product across. If not given an axis it
            will return the cumulative product of the flattened array.

        Returns
        -------
        :class:`APyCFixedArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions
            for the array.
        """

    def outer(self, rhs: APyCFixedArray) -> APyCFixedArray:
        """
        Compute the outer product between `self` and `rhs`.

        The outer product of 1-D arrays `a` and `b` of length :code:`M` and
        :code:`N`, respectively, is:

        .. code-block:: python

            [[   a_0*b_0,     a_0*b_1,   ...     a_0*b_{N-1}   ],
             [   a_1*b_0,        .                    .        ],
             [      .                     .           .        ],
             [ a_{M-1}*b_0,     ...      ...   a_{M-1}*b_{N-1} ]]

        .. versionadded:: 0.5

        Parameters
        ----------
        rhs : :class:`APyCFixedArray`
            Second 1-D input vector to outer product.

        Returns
        -------
        :class:`APyCFixedArray`
        """

    @staticmethod
    def from_complex(
        complex_sequence: Iterable[Any],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
        overflow_mode: OverflowMode | None = None,
    ) -> APyCFixedArray:
        """
        Create an :class:`APyCFixedArray` from iterable sequence of numbers.

        The input is rounded to nearest, ties away from zero
        (:class:`QuantizationMode.RND_INF`), before handling overflow.
        Specify two of `bits`, `int_bits`, `frac_bits`, or supply `spec`.

        Using NumPy arrays as input is in general faster than using e.g. lists.

        Parameters
        ----------
        complex_sequence : :class:`~collections.abc.Iterable` of numbers
            Values to initialize from. The tensor shape will be taken from the
            sequence shape.
        int_bits : :class:`int`, optional
            Number of integer bits in the created fixed-point tensor.
        frac_bits : :class:`int`, optional
            Number of fractional bits in the created fixed-point tensor.
        bits : :class:`int`, optional
            Total number of bits in the created fixed-point tensor.
        overflow_mode : :class:`OverflowMode`, optional
            Override the current fixed-point conversion overflow mode
            (initially :class:`OverflowMode.WRAP`). Use :class:`OverflowMode.SAT`
            to saturate or :class:`OverflowMode.ERROR` to raise :exc:`OverflowError`.

            .. versionadded:: 0.6
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the output format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray.from_complex(
        ...     [1.0, 1.25j, 1.49 - 0.5j], int_bits=2, frac_bits=2
        ... )
        >>> print(a)
        [    1+0j,  0+1.25j, 1.5-0.5j]

        >>> b = apy.APyCFixedArray.from_complex(
        ...     [
        ...         [1.0 + 1.0j, 2.0 - 3.0j, 3.0 - 1.0j],
        ...         [4.0 - 2.0j, 5.0 + 2.0j, 6.0 + 1j],
        ...     ],
        ...     int_bits=5,
        ...     frac_bits=0,
        ... )
        >>> print(b)
        [[1+1j, 2-3j, 3-1j],
         [4-2j, 5+2j, 6+1j]]

        Returns
        -------
        :class:`APyCFixedArray`
        """

    @staticmethod
    def from_float(
        number_seq: Iterable[Any],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
        overflow_mode: OverflowMode | None = None,
    ) -> APyCFixedArray:
        """
        Create an :class:`APyCFixedArray` from iterable sequence of numbers.

        This is an alias for :func:`~apytypes.APyCFixedArray.from_complex`, look
        there for more documentation.

        Parameters
        ----------
        number_seq : :class:`~collections.abc.Iterable` of numbers
            Values to initialize from. The tensor shape will be taken from the
            sequence shape.
        int_bits : :class:`int`, optional
            Number of integer bits in the created fixed-point tensor.
        frac_bits : :class:`int`, optional
            Number of fractional bits in the created fixed-point tensor.
        bits : :class:`int`, optional
            Total number of bits in the created fixed-point tensor.
        overflow_mode : :class:`OverflowMode`, optional
            Override the current fixed-point conversion overflow mode
            (initially :class:`OverflowMode.WRAP`). Use :class:`OverflowMode.SAT`
            to saturate or :class:`OverflowMode.ERROR` to raise :exc:`OverflowError`.

            .. versionadded:: 0.6
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the output format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFixedArray`
        """

    @staticmethod
    def from_array(
        ndarray: Annotated[NDArray, dict(order="C")],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
        overflow_mode: OverflowMode | None = None,
    ) -> APyCFixedArray:
        """
        Create an :class:`APyCFixedArray` object from an ndarray.

        NumPy inputs include :class:`numpy.float16` and arrays with the
        :code:`ml_dtypes.bfloat16` dtype.

        The initialized fixed-point values are the one closest to the
        input floating-point value, rounded away from zero on ties. Exactly
        two of the three bit-specifiers (`bits`, `int_bits`, `frac_bits`)
        must be set.

        Using NumPy arrays as input is in general faster than e.g. lists.

        Parameters
        ----------
        ndarray : ndarray
            Values to initialize from. The tensor shape will be taken from
            the ndarray shape.
        int_bits : :class:`int`, optional
            Number of integer bits in the created fixed-point tensor.
        frac_bits : :class:`int`, optional
            Number of fractional bits in the created fixed-point tensor.
        bits : :class:`int`, optional
            Total number of bits in the created fixed-point tensor.
        overflow_mode : :class:`OverflowMode`, optional
            Override the current fixed-point conversion overflow mode
            (initially :class:`OverflowMode.WRAP`). Use :class:`OverflowMode.SAT`
            to saturate or :class:`OverflowMode.ERROR` to raise :exc:`OverflowError`.

            .. versionadded:: 0.6
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the output format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy
        >>> import numpy as np
        >>> a = apy.APyCFixedArray.from_array(
        ...     np.array(
        ...         [
        ...             [1.0, 2.0, 3.0],
        ...             [4.0, 5.0, 6.0],
        ...         ]
        ...     ),
        ...     int_bits=10,
        ...     frac_bits=0,
        ... )
        >>> print(a)
        [[1+0j, 2+0j, 3+0j],
         [4+0j, 5+0j, 6+0j]]

        Returns
        -------
        :class:`APyCFixedArray`
        """

    @staticmethod
    def from_bits(
        bit_pattern_sequence: Iterable[Any],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyCFixedArray:
        """
        Create an :class:`APyCFixedArray` object from a sequence of bit patterns.

        Parameters
        ----------
        bit_pattern_sequence : list
            Bit patterns to initialize from.
        int_bits : :class:`int`, optional
            Number of integer bits in the created fixed-point tensor.
        frac_bits : :class:`int`, optional
            Number of fractional bits in the created fixed-point tensor.
        bits : :class:`int`, optional
            Total number of bits in the created fixed-point tensor.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the output format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFixedArray`
        """

    @staticmethod
    def empty(
        shape: int | tuple[int, ...],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyCFixedArray:
        """
        Return a new array of the given shape and format with uninitialized elements.

        The arguments are the same as for :meth:`APyCFixedArray.zeros`. Assign each
        element before reading it. Use :meth:`APyCFixedArray.zeros` if you need zeros.

        .. versionadded:: 0.6
        """

    @staticmethod
    def zeros(
        shape: int | tuple[int, ...],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyCFixedArray:
        """
        Initialize an array with zeros.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        int_bits : :class:`int`, optional
            Number of integer bits.
        frac_bits : :class:`int`, optional
            Number of fractional bits.
        bits : :class:`int`, optional
            Total number of bits.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the array format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFixedArray`
            An array initialized with zeros.
        """

    @staticmethod
    def ones(
        shape: int | tuple[int, ...],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyCFixedArray:
        """
        Initialize an array with ones.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        int_bits : :class:`int`, optional
            Number of integer bits.
        frac_bits : :class:`int`, optional
            Number of fractional bits.
        bits : :class:`int`, optional
            Total number of bits.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the array format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFixedArray`
            An array initialized with ones.
        """

    @staticmethod
    def eye(
        n: int,
        m: int | None = None,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyCFixedArray:
        """
        Initialize an array with ones on the diagonal.

        Parameters
        ----------
        n : :class:`int`
            Number of rows.
        m : :class:`int`, optional
            Number of columns.
        int_bits : :class:`int`, optional
            Number of integer bits.
        frac_bits : :class:`int`, optional
            Number of fractional bits.
        bits : :class:`int`, optional
            Total number of bits.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the array format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFixedArray`
            An array with ones on the diagonal.
        """

    @staticmethod
    def identity(
        n: int,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyCFixedArray:
        """
        Initialize an identity matrix with ones on the diagonal.

        Parameters
        ----------
        n : :class:`int`
            Number of rows (and columns) in *n* x *n* output.
        int_bits : :class:`int`, optional
            Number of integer bits.
        frac_bits : :class:`int`, optional
            Number of fractional bits.
        bits : :class:`int`, optional
            Total number of bits.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the array format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFixedArray`
            An identity matrix with ones on the diagonal.
        """

    @staticmethod
    def full(shape: int | tuple[int, ...], fill_value: APyCFixed) -> APyCFixedArray:
        """
        Initialize an array with the specified value.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        fill_value : :class:`APyCFixed`
            Value to fill the array.

        Returns
        -------
        :class:`APyCFixedArray`
            An array filled with the specified value.
        """

    def conj(self) -> APyCFixedArray:
        """
        Return complex conjugate.

        The complex conjugate has one additional integer bit so that the result
        never overflows.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyCFixedArray`
        """

    def hermitian_transpose(self) -> APyCFixedArray:
        """
        Return Hermitian transpose.

        Equivalent to calling :func:`transpose` followed by :func:`conj`. The
        Hermitian transpose has one additional integer bit so that the result never
        overflows.

        .. versionadded:: 0.5

                    Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFixedArray.from_complex(
        ...     [
        ...         [1.0 - 1.0j, 2.0 + 1.0j, 3.0 - 1.0j],
        ...         [-4.0 + 2.0j, -5.0 + 3.0j, -6.0 - 3.0j],
        ...     ],
        ...     int_bits=5,
        ...     frac_bits=0,
        ... )
        >>> print(a)
        [[ 1-1j,  2+1j,  3-1j],
         [-4+2j, -5+3j, -6-3j]]
        >>> print(a.hermitian_transpose())
        [[ 1+1j, -4-2j],
         [ 2-1j, -5-3j],
         [ 3+1j, -6+3j]]

        Returns
        -------
        :class:`APyCFixedArray`
        """

    def __matmul__(
        self, rhs: APyCFixedArray | APyFixedArray
    ) -> APyCFixedArray | APyCFixed:
        """
        Perform matrix multiplication with the right operand.

        .. versionadded:: 0.6
            Support for :class:`APyFixedArray` as the right operand.
        """

    def __repr__(self) -> str: ...
    def __str__(self, base: int = 10) -> str: ...
    def __getitem__(
        self,
        key: int
        | slice
        | types.EllipsisType
        | Annotated[NDArray[numpy.bool_], dict(order="C")]
        | tuple[int | slice | types.EllipsisType, ...],
    ) -> APyCFixedArray | APyCFixed: ...
    def __setitem__(
        self,
        key: int
        | slice
        | types.EllipsisType
        | Annotated[NDArray[numpy.bool_], dict(order="C")]
        | tuple[int | slice | types.EllipsisType, ...],
        val: APyCFixedArray | APyCFixed | int | float | complex,
    ) -> None:
        """
        Assign a value to the selected elements.

        .. versionadded:: 0.6
            Direct assignment of Python integers, floats, and complex numbers.
        """

    def __len__(self) -> int: ...
    def __iter__(self) -> APyCFixedArrayIterator:
        """
        Iterate over the first axis.

        .. versionadded:: 0.6
        """

    def __array__(
        self, dtype: object | None = None, copy: bool | None = None
    ) -> NDArray[numpy.complex128]: ...
    @overload
    def __and__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __and__(self, arg: APyCFixed, /) -> APyCFixedArray:
        """
        Return the bitwise AND after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __rand__(self, arg: APyCFixed, /) -> APyCFixedArray:
        """
        Return the bitwise AND after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    @overload
    def __or__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __or__(self, arg: APyCFixed, /) -> APyCFixedArray:
        """
        Return the bitwise OR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __ror__(self, arg: APyCFixed, /) -> APyCFixedArray:
        """
        Return the bitwise OR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    @overload
    def __xor__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __xor__(self, arg: APyCFixed, /) -> APyCFixedArray:
        """
        Return the bitwise XOR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __rxor__(self, arg: APyCFixed, /) -> APyCFixedArray:
        """
        Return the bitwise XOR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def all(
        self,
        axis: int | tuple[int, ...] | None = None,
        out: NDArray[Any] | None = None,
        keepdims: bool = False,
        *,
        where: object = True,
    ) -> bool | NDArray[Any]:
        """
        Test whether all selected elements are nonzero. Empty reductions are true.

        Reduce over one axis, a tuple of axes, or the whole array by default. Use keepdims to retain reduced axes with size one. NumPy handles the optional output array (out) and broadcast mask (where).

        .. versionadded:: 0.6
        """

    def any(
        self,
        axis: int | tuple[int, ...] | None = None,
        out: NDArray[Any] | None = None,
        keepdims: bool = False,
        *,
        where: object = True,
    ) -> bool | NDArray[Any]:
        """
        Test whether any selected element is nonzero. Empty reductions are false.

        Reduce over one axis, a tuple of axes, or the whole array by default. Use keepdims to retain reduced axes with size one. NumPy handles the optional output array (out) and broadcast mask (where).

        .. versionadded:: 0.6
        """

class APyCFixedArrayIterator:
    def __iter__(self) -> APyCFixedArrayIterator: ...
    def __next__(self) -> APyCFixedArray | APyCFixed: ...

class APyCFloat:
    """
    Class for configurable complex-valued scalar floating-point formats.

    .. versionadded:: 0.4

    .. note::
        For real-valued floating-point formats, see :class:`APyFloat` and
        :class:`APyFloatArray`.
    """

    @overload
    def __init__(
        self,
        sign: bool | int,
        exp: int,
        man: int,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> None:
        """
        Construct an :class:`APyCFloat` from explicit sign, exponent, and mantissa
        fields.

        `spec` may be any real or complex floating-point scalar or array. Only its
        format fields are used.

        .. versionadded:: 0.6
            Set ``subnormals=False`` to flush subnormal values to signed zero.
        """

    @overload
    def __init__(
        self,
        sign: tuple[bool | int, bool | int],
        exp: tuple[int, int],
        man: tuple[int, int],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> None:
        """
        Create an :class:`APyCFloat` object and initialize both real and imaginary
        parts.

        Parameters
        ----------
        sign : :class:`tuple` of :class:`int` or :class:`bool`
            Sign of real/imaginary parts. `True`/non-zero equals negative.
        exp : :class:`tuple` of :class:`int`
            Exponent of real/imaginary parts as stored, i.e., actual value + bias.
        man : :class:`tuple` of :class:`int`
            Mantissa of the real/imaginary parts as stored, i.e., without a hidden
            one.
        exp_bits : :class:`int`, optional
            Number of exponent bits.
        man_bits : :class:`int`, optional
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFloat`
        """

    def copy(self) -> APyCFloat:
        """
        Create a copy of the object.

        .. versionadded:: 0.3
        """

    def __copy__(self) -> APyCFloat: ...
    def __deepcopy__(self, memo: dict[int, Any]) -> APyCFloat: ...
    def __getstate__(
        self,
    ) -> tuple[
        tuple[int, int, int] | tuple[int, int, int, bool], list[tuple[bool, int, int]]
    ]: ...
    def __setstate__(
        self,
        arg: tuple[
            tuple[int, int, int] | tuple[int, int, int, bool],
            Sequence[tuple[bool, int, int]],
        ],
        /,
    ) -> None: ...
    @overload
    def __eq__(self, arg: APyCFloat, /) -> bool: ...
    @overload
    def __eq__(self, arg: int, /) -> bool: ...
    @overload
    def __eq__(self, arg: APyFloat, /) -> bool: ...
    @overload
    def __eq__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __eq__(self, arg: APyCFixed, /) -> bool: ...
    @overload
    def __eq__(self, arg: float, /) -> bool: ...
    @overload
    def __eq__(self, arg: complex, /) -> bool: ...
    @overload
    def __ne__(self, arg: APyCFloat, /) -> bool: ...
    @overload
    def __ne__(self, arg: int, /) -> bool: ...
    @overload
    def __ne__(self, arg: APyFloat, /) -> bool: ...
    @overload
    def __ne__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __ne__(self, arg: APyCFixed, /) -> bool: ...
    @overload
    def __ne__(self, arg: float, /) -> bool: ...
    @overload
    def __ne__(self, arg: complex, /) -> bool: ...
    @overload
    def __add__(self, arg: APyCFloat, /) -> APyCFloat: ...
    @overload
    def __add__(self, arg: int, /) -> APyCFloat: ...
    @overload
    def __add__(self, arg: APyFloat, /) -> APyCFloat: ...
    @overload
    def __add__(self, arg: float, /) -> APyCFloat: ...
    @overload
    def __add__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __add__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __sub__(self, arg: APyCFloat, /) -> APyCFloat: ...
    @overload
    def __sub__(self, arg: int, /) -> APyCFloat: ...
    @overload
    def __sub__(self, arg: APyFloat, /) -> APyCFloat: ...
    @overload
    def __sub__(self, arg: float, /) -> APyCFloat: ...
    @overload
    def __sub__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __sub__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __mul__(self, arg: APyCFloat, /) -> APyCFloat: ...
    @overload
    def __mul__(self, arg: int, /) -> APyCFloat: ...
    @overload
    def __mul__(self, arg: APyFloat, /) -> APyCFloat: ...
    @overload
    def __mul__(self, arg: float, /) -> APyCFloat: ...
    @overload
    def __mul__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __mul__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: APyCFloat, /) -> APyCFloat: ...
    @overload
    def __truediv__(self, arg: int, /) -> APyCFloat: ...
    @overload
    def __truediv__(self, arg: APyFloat, /) -> APyCFloat: ...
    @overload
    def __truediv__(self, arg: float, /) -> APyCFloat: ...
    @overload
    def __truediv__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __truediv__(self, arg: NDArray, /) -> APyCFloatArray: ...
    def __neg__(self) -> APyCFloat: ...
    def __pos__(self) -> APyCFloat: ...
    @overload
    def __radd__(self, arg: int, /) -> APyCFloat: ...
    @overload
    def __radd__(self, arg: APyFloat, /) -> APyCFloat: ...
    @overload
    def __radd__(self, arg: float, /) -> APyCFloat: ...
    @overload
    def __radd__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __radd__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: int, /) -> APyCFloat: ...
    @overload
    def __rsub__(self, arg: APyFloat, /) -> APyCFloat: ...
    @overload
    def __rsub__(self, arg: float, /) -> APyCFloat: ...
    @overload
    def __rsub__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __rsub__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: int, /) -> APyCFloat: ...
    @overload
    def __rmul__(self, arg: APyFloat, /) -> APyCFloat: ...
    @overload
    def __rmul__(self, arg: float, /) -> APyCFloat: ...
    @overload
    def __rmul__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __rmul__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: int, /) -> APyCFloat: ...
    @overload
    def __rtruediv__(self, arg: APyFloat, /) -> APyCFloat: ...
    @overload
    def __rtruediv__(self, arg: float, /) -> APyCFloat: ...
    @overload
    def __rtruediv__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __rtruediv__(self, arg: NDArray, /) -> APyCFloatArray: ...
    def __and__(self, arg: APyCFloat, /) -> APyCFloat:
        """
        Return the bitwise AND after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __or__(self, arg: APyCFloat, /) -> APyCFloat:
        """
        Return the bitwise OR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __xor__(self, arg: APyCFloat, /) -> APyCFloat:
        """
        Return the bitwise XOR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __invert__(self) -> APyCFloat:
        """
        Invert the bits of both the real and imaginary parts.

        .. versionadded:: 0.6
        """

    @property
    def real(self) -> APyFloat:
        """
        Real part.

        Returns
        -------
        :class:`APyFloat`
        """

    @property
    def imag(self) -> APyFloat:
        """
        Imaginary part.

        Returns
        -------
        :class:`APyFloat`
        """

    @staticmethod
    def from_complex(
        value: object,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloat:
        """
        Create an :class:`APyCFloat` object from an :class:`int`, :class:`float`, or
        :class:`complex`.

        The initialize floating-point value is the one closest to `value`. Ties are
        rounded using :class:`QuantizationMode.TIES_EVEN`.

        Parameters
        ----------
        value : :class:`complex`, :class:`float`, :class:`int`
            Value to initialize from.
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyCFloat.from_complex(1.375, exp_bits=10, man_bits=15)
        >>> a
        APyCFloat(sign=(0, 0), exp=(511, 0), man=(12288, 0), exp_bits=10, man_bits=15)
        >>> str(a)
        '(1.375+0j)'

        Returns
        -------
        :class:`APyCFloat`

        See Also
        --------
        from_complex
        """

    @staticmethod
    def from_float(
        value: object,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloat:
        """
        Alias for :func:`~apytypes.APyCFloat.from_complex`.

        `spec` accepts any real or complex floating-point scalar or array and copies
        its format fields.

        .. versionadded:: 0.6
            Set ``subnormals=False`` to flush subnormal values to signed zero.
        """

    @staticmethod
    def from_number(
        value: object,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloat:
        """
        Alias for :func:`~apytypes.APyCFloat.from_complex`.

        `spec` accepts any real or complex floating-point scalar or array and copies
        its format fields.

        .. versionadded:: 0.6
            Set ``subnormals=False`` to flush subnormal values to signed zero.
        """

    def __bool__(self) -> bool:
        """
        Return whether the value is nonzero.

        .. versionadded:: 0.6
        """

    def __complex__(self) -> complex: ...
    @staticmethod
    def from_bits(
        bits: tuple,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloat:
        """
        Create an :class:`APyCFloat` object from a bit-representation.
        For convenience, leaving out the second item in the tuple
        initializes the imaginary part to 0.

        Parameters
        ----------
        bits : :class:`tuple` of :class:`int`
            The bit-representation for the float.
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Examples
        --------
        Create a complex-valued floating-point number `a` of value -5.75 + 2j
        from its bit pattern (real, imag).

        >>> import apytypes as apy
        >>>
        >>> a = apy.APyCFloat.from_bits((791, 256), exp_bits=5, man_bits=4)
        >>> a
        APyCFloat(sign=(1, 0), exp=(17, 16), man=(7, 0), exp_bits=5, man_bits=4)

        Create a floating-point number `b` of value 1.0 + 0j from its bit pattern.
        Initializing from (240,) is equivalent to initializing from (240, 0).

        >>> b = apy.APyCFloat.from_bits((240,), exp_bits=5, man_bits=4)
        >>> b
        APyCFloat(sign=(0, 0), exp=(15, 0), man=(0, 0), exp_bits=5, man_bits=4)

        Returns
        -------
        :class:`APyCFloat`

        See Also
        --------
        to_bits
        from_float
        """

    def to_bits(self) -> tuple[int, int]:
        """
        Get the bit-representation of an :class:`APyCFloat`.

        Examples
        --------
        Create complex-valued floating-point number `a` of value -5.75 + 2j and
        show its bit pattern (real, imag).

        >>> import apytypes as apy
        >>> a = apy.fp(-5.75 + 2j, exp_bits=5, man_bits=4)
        >>> a.to_bits()
        (791, 256)

        Returns
        -------
        :class:`tuple` of :class:`int`

        See Also
        --------
        from_bits
        """

    def __str__(self, base: int = 10) -> str: ...
    def __repr__(self) -> str: ...
    def cast(
        self,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        quantization: QuantizationMode | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloat:
        """
        Change format of the complex-valued floating-point number.

        This is the primary method for performing quantization when dealing with
        APyTypes floating-point numbers.

        Parameters
        ----------
        exp_bits : :class:`int`, optional
            Number of exponent bits in the result.
        man_bits : :class:`int`, optional
            Number of mantissa bits in the result.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        quantization : :class:`QuantizationMode`, optional.
            Quantization mode to use in this cast. If None, use the global
            quantization mode.
        subnormals : :class:`bool`, optional
            Preserve the current setting if omitted.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFloat`
        """

    @property
    def is_zero(self) -> bool:
        """
        True if, and only if, both the real and imaginary parts are zero.

        Returns
        -------
        :class:`bool`
        """

    def is_identical(self, other: object, ignore_zero_sign: bool = False) -> bool:
        """
        Test if two :py:class:`APyCFloat` objects are identical.

        Two :py:class:`APyCFloat` objects are considered identical if, and only if,
        they have the same sign, exponent, mantissa, and format.

        Parameters
        ----------
        other : :class:`APyCFloat`
            The floating-point object to test identicality against.

        ignore_zero_sign : :class:`bool`, default: :code:`False`
            If :code:`True`, plus and minus zero are considered identical. If
            :code:`False`, plus and minus zero are considered different.

        Returns
        -------
        :class:`bool`
        """

    def conj(self) -> APyCFloat:
        """
        Return complex conjugate.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyCFloat`
        """

    @property
    def man_bits(self) -> int:
        """
        Number of mantissa bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def exp_bits(self) -> int:
        """
        Number of exponent bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def bits(self) -> int:
        """
        Total number of bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def subnormals(self) -> bool:
        """Whether the format supports subnormal numbers."""

    @property
    def bias(self) -> int:
        """
        Exponent bias.

        Returns
        -------
        :class:`int`
        """

    def cast_to_double(self, quantization: QuantizationMode | None = None) -> APyCFloat:
        """
        Cast to IEEE 754 binary64 (double-precision) format.

        .. versionadded:: 0.6

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=11, man_bits=52)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.
        """

    def cast_to_single(self, quantization: QuantizationMode | None = None) -> APyCFloat:
        """
        Cast to IEEE 754 binary32 (single-precision) format.

        .. versionadded:: 0.6

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=8, man_bits=23)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.
        """

    def cast_to_half(self, quantization: QuantizationMode | None = None) -> APyCFloat:
        """
        Cast to IEEE 754 binary16 (half-precision) format.

        .. versionadded:: 0.6

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=5, man_bits=10)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.
        """

    def cast_to_bfloat16(
        self, quantization: QuantizationMode | None = None
    ) -> APyCFloat:
        """
        Cast to bfloat16 format.

        .. versionadded:: 0.6

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=8, man_bits=7)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.
        """

class APyCFloatArray:
    """
    Class for configurable complex-valued array floating-point formats.

    .. versionadded:: 0.4

    .. note::
        For real-valued floating-point formats, see :class:`APyFloat` and
        :class:`APyFloatArray`.
    """

    def __init__(
        self,
        sign_seq: Iterable[Any],
        exp_seq: Iterable[Any],
        man_seq: Iterable[Any],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> None:
        """
        Construct an :class:`APyCFloatArray` from sign, exponent, and mantissa
        sequences.

        Parameters
        ----------
        sign_seq : iterable
            Sign fields for the real and imaginary parts.
        exp_seq : iterable
            Exponent fields for the real and imaginary parts.
        man_seq : iterable
            Mantissa fields for the real and imaginary parts.
        exp_bits : :class:`int`, optional
            Number of exponent bits.
        man_bits : :class:`int`, optional
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. Defaults to the IEEE-like bias for `exp_bits`.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6
        """

    def copy(self) -> APyCFloatArray:
        """Create a copy of the object."""

    def __copy__(self) -> APyCFloatArray: ...
    def __deepcopy__(self, memo: dict[int, Any]) -> APyCFloatArray: ...
    def __getstate__(
        self,
    ) -> tuple[
        tuple[int, int, int] | tuple[int, int, int, bool],
        list[int],
        list[tuple[bool, int, int]],
    ]: ...
    def __setstate__(
        self,
        arg: tuple[
            tuple[int, int, int] | tuple[int, int, int, bool],
            Sequence[int],
            Sequence[tuple[bool, int, int]],
        ],
        /,
    ) -> None: ...
    @overload
    def __add__(self, arg: APyCFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __add__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __add__(self, arg: APyFloat, /) -> APyCFloatArray: ...
    @overload
    def __add__(self, arg: APyFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __add__(self, arg: int, /) -> APyCFloatArray: ...
    @overload
    def __add__(self, arg: float, /) -> APyCFloatArray: ...
    @overload
    def __add__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __add__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __sub__(self, arg: APyCFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __sub__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __sub__(self, arg: APyFloat, /) -> APyCFloatArray: ...
    @overload
    def __sub__(self, arg: APyFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __sub__(self, arg: int, /) -> APyCFloatArray: ...
    @overload
    def __sub__(self, arg: float, /) -> APyCFloatArray: ...
    @overload
    def __sub__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __sub__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __mul__(self, arg: APyCFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __mul__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __mul__(self, arg: APyFloat, /) -> APyCFloatArray: ...
    @overload
    def __mul__(self, arg: APyFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __mul__(self, arg: int, /) -> APyCFloatArray: ...
    @overload
    def __mul__(self, arg: float, /) -> APyCFloatArray: ...
    @overload
    def __mul__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __mul__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: APyCFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: APyFloat, /) -> APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: APyFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: int, /) -> APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: float, /) -> APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: NDArray, /) -> APyCFloatArray: ...
    def __neg__(self) -> APyCFloatArray: ...
    def __pos__(self) -> APyCFloatArray: ...
    @overload
    def __eq__(self, arg: APyCFloatArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: APyCFloat, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: APyFloat, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: APyFloatArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: complex, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyCFloatArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyCFloat, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyFloat, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyFloatArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: complex, /) -> NDArray[numpy.bool]: ...
    @overload
    def __radd__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __radd__(self, arg: APyFloat, /) -> APyCFloatArray: ...
    @overload
    def __radd__(self, arg: APyFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __radd__(self, arg: int, /) -> APyCFloatArray: ...
    @overload
    def __radd__(self, arg: float, /) -> APyCFloatArray: ...
    @overload
    def __radd__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __radd__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: APyFloat, /) -> APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: APyFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: int, /) -> APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: float, /) -> APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: APyFloat, /) -> APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: APyFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: int, /) -> APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: float, /) -> APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: NDArray, /) -> APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: APyFloat, /) -> APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: APyFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: int, /) -> APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: float, /) -> APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: NDArray, /) -> APyCFloatArray: ...
    def __invert__(self) -> APyCFloatArray:
        """
        Invert the bits of both the real and imaginary parts.

        .. versionadded:: 0.6
        """

    @property
    def exp_bits(self) -> int:
        """
        Number of exponent bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def man_bits(self) -> int:
        """
        Number of mantissa bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def bits(self) -> int:
        """
        Total number of bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def subnormals(self) -> bool:
        """Whether the format supports subnormal numbers."""

    @property
    def bias(self) -> int:
        """
        Exponent bias.

        Returns
        -------
        :class:`int`
        """

    @property
    def shape(self) -> tuple[int, ...]:
        """
        The shape of the array.

        Returns
        -------
        :class:`tuple` of :class:`int`
        """

    @property
    def ndim(self) -> int:
        """
        Number of dimensions in the array.

        Returns
        -------
        :class:`int`
        """

    @property
    def T(self) -> APyCFloatArray:
        """
        The transposition of the array.

        Equivalent to calling :func:`transpose`.

        Returns
        -------
        :class:`APyCFloatArray`
        """

    @property
    def H(self) -> APyCFloatArray:
        """
        The Hermitian transpose of the array.

        Equivalent to calling :func:`transpose` followed by :func:`conj`.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyCFloatArray`
        """

    @property
    def real(self) -> APyFloatArray:
        """
        Real part.

        .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloatArray`
        """

    @property
    def imag(self) -> APyFloatArray:
        """
        Imaginary part.

        .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloatArray`
        """

    @staticmethod
    def from_complex(
        complex_sequence: Iterable[Any],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloatArray:
        """
        Create an :class:`APyCFloatArray` from iterable sequence of numbers.

        Using NumPy arrays as input is in general faster than using e.g. lists.

        Parameters
        ----------
        complex_sequence : :class:`~collections.abc.Iterable` of numbers.
            Values to initialize from. The tensor shape will be taken from the
            sequence shape.
        exp_bits : :class:`int`, optional
            Number of exponent bits in the created floating-point tensor.
        man_bits : :class:`int`, optional
            Number of mantissa bits in the created floating-point tensor.
        bias : :class:`int`, optional
            Bias in the created floating-point tensor. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyCFloatArray.from_complex(
        ...     [1.0, 1.25, 1.49], exp_bits=4, man_bits=6
        ... )
        >>> a
        APyCFloatArray(
            [ (0, 0),  (0, 0),  (0, 0)],
            [ (7, 0),  (7, 0),  (7, 0)],
            [ (0, 0), (16, 0), (31, 0)],
            exp_bits=4,
            man_bits=6
        )
        >>> print(a)
        [       1+0j,     1.25+0j, 1.484375+0j]

        >>> b = apy.APyCFloatArray.from_complex(
        ...     [
        ...         [1.0, 2.0, 3.0],
        ...         [4.0, 5.0, 6.0],
        ...     ],
        ...     exp_bits=5,
        ...     man_bits=2,
        ... )
        >>> b
        APyCFloatArray(
            [[ (0, 0),  (0, 0),  (0, 0)],
             [ (0, 0),  (0, 0),  (0, 0)]],
        <BLANKLINE>
            [[(15, 0), (16, 0), (16, 0)],
             [(17, 0), (17, 0), (17, 0)]],
        <BLANKLINE>
            [[ (0, 0),  (0, 0),  (2, 0)],
             [ (0, 0),  (1, 0),  (2, 0)]],
            exp_bits=5,
            man_bits=2
        )
        >>> print(b)
        [[1+0j, 2+0j, 3+0j],
         [4+0j, 5+0j, 6+0j]]

        Returns
        -------
        :class:`APyCFloatArray`

        See Also
        --------
        fp
        from_array
        """

    @staticmethod
    def from_float(
        complex_sequence: Iterable[Any],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloatArray:
        """
        Create an :class:`APyCFloatArray` from iterable sequence of numbers.

        This is an alias for :func:`~apytypes.APyCFloatArray.from_complex`, look
        there for more documentation.

        Parameters
        ----------
        complex_sequence : :class:`~collections.abc.Iterable` of numbers.
            Values to initialize from. The tensor shape will be taken from the
            sequence shape.
        exp_bits : :class:`int`, optional
            Number of exponent bits in the created floating-point tensor.
        man_bits : :class:`int`, optional
            Number of mantissa bits in the created floating-point tensor.
        bias : :class:`int`, optional
            Bias in the created floating-point tensor. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFloatArray`
        """

    @staticmethod
    def from_array(
        ndarray: Annotated[NDArray, dict(order="C")],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloatArray:
        """
        Create an :class:`APyCFloatArray` from an ndarray.

        NumPy inputs include :class:`numpy.float16` and arrays with the
        :code:`ml_dtypes.bfloat16` dtype.

        Parameters
        ----------
        ndarray : ndarray
            Values to initialize from. The tensor shape will be taken from the
            ndarray shape.
        exp_bits : :class:`int`, optional
            Number of exponent bits in the created floating-point tensor.
        man_bits : :class:`int`, optional
            Number of mantissa bits in the created floating-point tensor.
        bias : :class:`int`, optional
            Bias in the created floating-point tensor. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy
        >>> import numpy as np
        >>> a = apy.APyCFloatArray.from_array(
        ...     np.array(
        ...         [
        ...             [1.0, 2.0, 3.0],
        ...             [4.0, 5.0, 6.0],
        ...         ]
        ...     ),
        ...     man_bits=10,
        ...     exp_bits=10,
        ... )
        >>> print(a)
        [[1+0j, 2+0j, 3+0j],
         [4+0j, 5+0j, 6+0j]]

        Returns
        -------
        :class:`APyCFloatArray`

        See Also
        --------
        fp
        from_float
        """

    @staticmethod
    def from_bits(
        bits: Iterable[Any],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloatArray:
        """
        Create an :class:`APyCFloatArray` object from bit-representations.

        Parameters
        ----------
        bits : :class:`int`
            The bit-representations.
        exp_bits : :class:`int`, optional
            Number of exponent bits in the created floating-point tensor.
        man_bits : :class:`int`, optional
            Number of mantissa bits in the created floating-point tensor.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**exp_bits - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyCFloatArray.from_bits(
        ...     [[60, 61], [80, 82]], exp_bits=5, man_bits=2
        ... )
        >>> a
        APyCFloatArray(
            [  (0, 0),   (0, 0)],
            [(15, 15), (20, 20)],
            [  (0, 1),   (0, 2)],
            exp_bits=5,
            man_bits=2
        )
        >>> print(a)
        [1+1.25j,  32+48j]

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def is_identical(self, other: object, ignore_zero_sign: bool = False) -> bool:
        """
        Test if two :py:class:`APyCFloatArray` objects are identical.

        Two :class:`APyCFloatArray` objects are considered identical if, and only
        if

        - They represent exactly the same tensor shape
        - They store the exact same floating-point values in all elements
        - They have the exact same bit format (`exp_bits`, `man_bits`, `bias`, and
            `subnormals`)

        Parameters
        ----------
        other : :class:`APyCFloatArray`
            The floating-point object to test identicality against.

        ignore_zero_sign : :class:`bool`, default: :code:`False`
            If :code:`True`, plus and minus zero are considered identical. If
            :code:`False`, plus and minus zero are considered different.

        Returns
        -------
        :class:`bool`
        """

    def reshape(self, new_shape: int | tuple[int, ...]) -> APyCFloatArray:
        """
        Reshape the APyCFloatArray to the specified shape without changing its data.

        Parameters
        ----------
        new_shape : :class:`tuple` of :class:`int`
            The new shape should be compatible with the original shape. If a
            dimension is -1, its value will be inferred from the length of the array
            and remaining dimensions. Only one dimension can be -1.

        Raises
        ------
        :class:`ValueError`
            If negative dimensions less than -1 are provided, if the total size of
            the new array is not unchanged and divisible by the known dimensions, or
            if the total number of elements does not match the original array.

        Examples
        --------
        >>> import apytypes as apy
        >>> arr = apy.APyCFloatArray.from_float([1, 2, -3, -4], exp_bits=8, man_bits=23)
        >>> print(arr)
        [ 1+0j,  2+0j, -3+0j, -4+0j]
        >>> print(arr.reshape((2, 2)))
        [[ 1+0j,  2+0j],
         [-3+0j, -4+0j]]
        >>> print(arr.reshape((4, 1)))
        [[ 1+0j],
         [ 2+0j],
         [-3+0j],
         [-4+0j]]

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def transpose(self, axes: tuple[int, ...] | None = None) -> APyCFloatArray:
        """
        Return copy of array with axes transposed.

        For a 1-D array, this return the same array.
        For a 2-D array, this is the standard matrix transpose.
        For an n-D array, if axes are given, their order indicates how the
        axes are permuted (see Examples). If axes are not provided, then
        ``a.transpose(a).shape == a.shape[::-1]``.

        Parameters
        ----------
        axes : :class:`tuple` of :class:`int`, optional
            If specified, it must be a tuple or list which contains a
            permutation of [0,1,...,N-1] where N is the number of axes of
            `a`. The `i`'th axis of the returned array will correspond to the
            axis numbered ``axes[i]`` of the input. If not specified,
            defaults to ``range(a.ndim)[::-1]``, which reverses the order of
            the axes.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFloatArray.from_float(
        ...     [[1.0, 2.0, 3.0], [-4.0, -5.0, -6.0]], exp_bits=5, man_bits=5
        ... )
        >>> print(a)
        [[ 1+0j,  2+0j,  3+0j],
         [-4+0j, -5+0j, -6+0j]]
        >>> print(a.transpose())
        [[ 1+0j, -4+0j],
         [ 2+0j, -5+0j],
         [ 3+0j, -6+0j]]

        >>> b = apy.APyCFloatArray.from_float(
        ...     [1.0] * 6, exp_bits=5, man_bits=5
        ... ).reshape((1, 2, 3))
        >>> b.transpose((1, 0, 2)).shape
        (2, 1, 3)
        >>> b.transpose((-2, -3, -1)).shape
        (2, 1, 3)

        Returns
        -------
        :class:`APyCFloatArray`
            `a` with its axes permuted.
        """

    def squeeze(self, axis: int | tuple[int, ...] | None = None) -> APyCFloatArray:
        """
        Remove axes of size one at the specified axis/axes.

        If no axis is given, remove all dimensions with size one.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axes to squeeze, a given axis with a size other than one will
            result in an error. No given axes  will be remove all dimensions
            of size one.

        Returns
        -------
        :class:`APyCFloatArray`

        Raises
        ------
        :class:`ValueError`
            If given an axis of a size other than one a ValueError will be
            thrown.
        :class:`IndexError`
            If a specified axis is outside of the existing number of
            dimensions for the array.
        """

    def swapaxes(self, axis1: int, axis2: int) -> APyCFloatArray:
        """
        Interchange two axes of an array.

        Parameters
        ----------
        axis1 : :class:`int`
            First axis.
        axis2 : :class:`int`
            Second axis.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFloatArray.from_float([[1, 2, 3]], exp_bits=5, man_bits=2)
        >>> print(a)
        [[1+0j, 2+0j, 3+0j]]
        >>> print(a.swapaxes(0, 1))
        [[1+0j],
         [2+0j],
         [3+0j]]

        >>> b = apy.APyCFloatArray.from_float(
        ...     [[[0, 1], [2, 3]], [[4, 5], [6, 7]]], exp_bits=5, man_bits=5
        ... )
        >>> print(b)
        [[[0+0j, 1+0j],
          [2+0j, 3+0j]],
        <BLANKLINE>
         [[4+0j, 5+0j],
          [6+0j, 7+0j]]]
        >>> print(b.swapaxes(0, 2))
        [[[0+0j, 4+0j],
          [2+0j, 6+0j]],
        <BLANKLINE>
         [[1+0j, 5+0j],
          [3+0j, 7+0j]]]

        Returns
        -------
        a_swapped : :class:`APyCFloatArray`
            Copy of `a` with axes swapped
        """

    def flatten(self) -> APyCFloatArray:
        """
        Return a copy of the array collapsed into one dimension.

        Examples
        --------
        >>> import apytypes as apy
        >>> arr = apy.APyCFloatArray.from_float(
        ...     [[1, 2], [-3, -4]], exp_bits=8, man_bits=23
        ... )
        >>> print(arr)
        [[ 1+0j,  2+0j],
         [-3+0j, -4+0j]]
        >>> print(arr.flatten())
        [ 1+0j,  2+0j, -3+0j, -4+0j]

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def ravel(self) -> APyCFloatArray:
        """
        Return a copy of the array collapsed into one dimension. Same as flatten
        with current memory-copy model.

        Examples
        --------
        >>> import apytypes as apy
        >>> arr = apy.APyCFloatArray.from_float(
        ...     [[1, 2], [-3, -4]], exp_bits=8, man_bits=23
        ... )
        >>> print(arr)
        [[ 1+0j,  2+0j],
         [-3+0j, -4+0j]]
        >>> print(arr.ravel())
        [ 1+0j,  2+0j, -3+0j, -4+0j]

        Returns
        -------
        :class:`APyCFloatArray`
        """

    @staticmethod
    def empty(
        shape: int | tuple[int, ...],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloatArray:
        """
        Return a new array of the given shape and format with uninitialized elements.

        The arguments are the same as for :meth:`APyCFloatArray.zeros`. Assign each
        element before reading it. Use :meth:`APyCFloatArray.zeros` if you need zeros.

        .. versionadded:: 0.6
            Set ``subnormals=False`` to flush subnormal values to signed zero.
        """

    @staticmethod
    def zeros(
        shape: int | tuple[int, ...],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloatArray:
        """
        Initialize an array with zeros.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        exp_bits : :class:`int`, optional
            Number of exponent bits.
        man_bits : :class:`int`, optional
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFloatArray`
            An array filled with zeros.
        """

    @staticmethod
    def ones(
        shape: int | tuple[int, ...],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloatArray:
        """
        Initialize an array with ones.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        exp_bits : :class:`int`, optional
            Number of exponent bits.
        man_bits : :class:`int`, optional
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFloatArray`
            An array filled with ones.
        """

    @staticmethod
    def eye(
        n: int,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        m: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloatArray:
        """
        Initialize an array with ones on the diagonal.

        Parameters
        ----------
        n : :class:`int`
            Number of rows (and columns) in the n x n output.
        exp_bits : :class:`int`, optional
            Number of exponent bits.
        man_bits : :class:`int`, optional
            Number of mantissa bits.
        m : :class:`int`, optional
            Number of columns. Default is None, which results in an n x n output.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFloatArray`
            An array with the specified value on the diagonal.
        """

    @staticmethod
    def identity(
        n: int,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloatArray:
        """
        Initialize an identity matrix with ones on the diagonal.

        Parameters
        ----------
        n : :class:`int`
            Number of rows (and columns) in the n x n output.
        exp_bits : :class:`int`, optional
            Number of exponent bits.
        man_bits : :class:`int`, optional
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFloatArray`
            An identity matrix with ones on the diagonal.
        """

    @staticmethod
    def full(shape: int | tuple[int, ...], fill_value: APyCFloat) -> APyCFloatArray:
        """
        Initialize an array filled with the specified value.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        fill_value : APyFloat
            Value to fill the array.

        Returns
        -------
        :class:`APyCFloatArray`
            An array filled with the specified value.
        """

    def to_numpy(
        self, dtype: object | None = None, copy: bool | None = None
    ) -> NDArray[numpy.complex128]:
        """
        Return array as a :class:`numpy.ndarray` of :class:`numpy.complex128`.

        The returned array has the same `shape` and values as `self`. This
        method rounds away from infinity on ties.

        Parameters
        ----------
        dtype : :py:class:`numpy.dtype`
            The desired data type of the output array. This parameter is currently ignored.
        copy : :class:`bool`
            Whether to copy the data or not. Must be :code:`True` or :code:`None`.

        Returns
        -------
        :class:`numpy.ndarray`
        """

    def to_bits(
        self, numpy: bool = False
    ) -> (
        list
        | NDArray[numpy.uint64]
        | NDArray[numpy.uint32]
        | NDArray[numpy.uint16]
        | NDArray[numpy.uint8]
    ):
        """
        Return the underlying bit representations.

        Parameters
        ----------
        numpy : :class:`bool`, default: :code:`False`
            If :code:`True`, the bit representations are returned in a :class:`numpy.ndarray`,
            where the innermost dimension is of size 2, representing the real and imaginary parts.
            If :code:`False`, a :class:`list` of tuples is returned.

        Raises
        ------
        :class:`ValueError`
            If *numpy* is :code:`True` and the total number of bits is more than 64.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFloatArray.from_complex(
        ...     [1.0 + 1.0j, -2.0, 3.0 - 1.0j], exp_bits=5, man_bits=4
        ... )
        >>> a.to_bits()
        [(240, 240), (768, 0), (264, 752)]
        >>> a.to_bits(numpy=True)
        array([[240, 240],
               [768,   0],
               [264, 752]], dtype=uint16)

        Returns
        -------
        :class:`list` of :class:`tuple` of :class:`int` or :class:`numpy.ndarray`
        """

    def broadcast_to(self, shape: int | tuple[int, ...]) -> APyCFloatArray:
        """
        Broadcast array to new shape.

        Parameters
        ----------
        shape : :class:`tuple` of :class:`int` or :class:`int`
            The shape to broadcast to. A single integer ``i`` is interpreted as
            ``(i,)``.

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def cast(
        self,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        quantization: QuantizationMode | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyCFloatArray:
        """
        Change format of the floating-point array.

        This is the primary method for performing quantization when dealing with
        APyTypes floating-point arrays.

        Parameters
        ----------
        exp_bits : :class:`int`, optional
            Number of exponent bits in the result.
        man_bits : :class:`int`, optional
            Number of mantissa bits in the result.
        bias : :class:`int`, optional
            Bias used in the result. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        quantization : :class:`QuantizationMode`, optional.
            Quantization mode to use in this cast. If None, use the global
            quantization mode.
        subnormals : :class:`bool`, optional
            Preserve the current setting if omitted.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def cast_to_double(
        self, quantization: QuantizationMode | None = None
    ) -> APyCFloatArray:
        """
        Cast to IEEE 754 binary64 (double-precision) format.

        .. versionadded:: 0.6

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=11, man_bits=52)

        Parameters
        ----------

        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def cast_to_single(
        self, quantization: QuantizationMode | None = None
    ) -> APyCFloatArray:
        """
        Cast to IEEE 754 binary32 (single-precision) format.

        .. versionadded:: 0.6

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=8, man_bits=23)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def cast_to_half(
        self, quantization: QuantizationMode | None = None
    ) -> APyCFloatArray:
        """
        Cast to IEEE 754 binary16 (half-precision) format.

        .. versionadded:: 0.6

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=5, man_bits=10)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def cast_to_bfloat16(
        self, quantization: QuantizationMode | None = None
    ) -> APyCFloatArray:
        """
        Cast to bfloat16 format.

        .. versionadded:: 0.6

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=8, man_bits=7)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def sum(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyCFloatArray | APyCFloat:
        """
        Return the sum of the elements along specified axis/axes.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis/axes to summate across. Will summate the whole array if no int
            or tuple is specified.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFloatArray.from_float(
        ...     [1, 2, 3, 4, 5, 6], exp_bits=10, man_bits=10
        ... )
        >>> print(a)
        [1+0j, 2+0j, 3+0j, 4+0j, 5+0j, 6+0j]
        >>> print(a.sum())
        (21+0j)

        Returns
        -------
        :class:`APyCFloatArray` or :class:`APyCFloat`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def cumsum(self, axis: int | None = None) -> APyCFloatArray:
        """
        Return the cumulative sum of the elements along a given axis.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to summate across. If not given an axis it will return the
            cumulative sum of the flattened array.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFloatArray.from_float(
        ...     [[1, 2, 3], [4, 5, 6]], exp_bits=10, man_bits=10
        ... )
        >>> print(a)
        [[1+0j, 2+0j, 3+0j],
         [4+0j, 5+0j, 6+0j]]
        >>> print(a.cumsum())
        [ 1+0j,  3+0j,  6+0j, 10+0j, 15+0j, 21+0j]
        >>> print(a.cumsum(0))
        [[1+0j, 2+0j, 3+0j],
         [5+0j, 7+0j, 9+0j]]
        >>> print(a.cumsum(1))
        [[ 1+0j,  3+0j,  6+0j],
         [ 4+0j,  9+0j, 15+0j]]

        Returns
        -------
        :class:`APyCFloatArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nansum(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyCFloatArray | APyCFloat:
        """
        Return the sum of the elements along specified axis/axes treating NaN as 0.

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.

        Examples
        --------
        >>> import apytypes as apy
        >>> nan = float("nan")
        >>> a = apy.APyCFloatArray.from_float(
        ...     [1, 2, 3, 4, 5, nan], exp_bits=10, man_bits=10
        ... )
        >>> print(a)
        [  1+0j,   2+0j,   3+0j,   4+0j,   5+0j, nan+0j]
        >>> print(a.sum())
        (nan+0j)
        >>> print(a.nansum())
        (15+0j)

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis/axes to summate across. Will summate the whole array if no int
            or tuple is specified.

        Returns
        -------
        :class:`APyCFloatArray` or :class:`APyCFloat`
        """

    def nancumsum(self, axis: int | None = None) -> APyCFloatArray:
        """
        Return cumulative sum of elements along a given axis treating NaN as 0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to summate across. If not given an axis it will return the
            cumulative sum of the flattened array.

        Examples
        --------
        >>> import apytypes as apy
        >>> nan = float("nan")
        >>> a = apy.APyCFloatArray.from_float(
        ...     [[1, 2, 3], [4, nan, 6]], exp_bits=10, man_bits=10
        ... )
        >>> print(a)
        [[  1+0j,   2+0j,   3+0j],
         [  4+0j, nan+0j,   6+0j]]
        >>> print(a.cumsum())
        [  1+0j,   3+0j,   6+0j,  10+0j, nan+0j, nan+0j]
        >>> print(a.nancumsum())
        [ 1+0j,  3+0j,  6+0j, 10+0j, 10+0j, 16+0j]

        >>> print(a.cumsum(0))
        [[  1+0j,   2+0j,   3+0j],
         [  5+0j, nan+0j,   9+0j]]
        >>> print(a.nancumsum(0))
        [[1+0j, 2+0j, 3+0j],
         [5+0j, 2+0j, 9+0j]]

        >>> print(a.cumsum(1))
        [[  1+0j,   3+0j,   6+0j],
         [  4+0j, nan+0j, nan+0j]]
        >>> print(a.nancumsum(1))
        [[ 1+0j,  3+0j,  6+0j],
         [ 4+0j,  4+0j, 10+0j]]

        Returns
        -------
        :class:`APyCFloatArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def prod(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyCFloatArray | APyCFloat:
        """
        Return product of elements along specified axis/axes.

        Parameters
        ----------
        axis : :class:`tuple`, int, optional
            The axis/axes to calculate the product across. If not given an axis it
            will return the product of the flattened array.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFloatArray.from_float(
        ...     [1, 2, 3, 4, 5, 6], exp_bits=10, man_bits=10
        ... )
        >>> print(a)
        [1+0j, 2+0j, 3+0j, 4+0j, 5+0j, 6+0j]
        >>> print(a.prod())
        (720+0j)

        Returns
        -------
        :class:`APyCFloatArray` or :class:`APyCFloat`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def cumprod(self, axis: int | None = None) -> APyCFloatArray:
        """
        Return cumulative product of elements along a given axes.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axes to calculate the product across. If not given an axis it will
            return the cumulative product of the flattened array.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyCFloatArray.from_float(
        ...     [[1, 2, 3], [4, 5, 6]], exp_bits=10, man_bits=10
        ... )
        >>> print(a)
        [[1+0j, 2+0j, 3+0j],
         [4+0j, 5+0j, 6+0j]]
        >>> print(a.cumprod())
        [  1+0j,   2+0j,   6+0j,  24+0j, 120+0j, 720+0j]
        >>> print(a.cumprod(0))
        [[ 1+0j,  2+0j,  3+0j],
         [ 4+0j, 10+0j, 18+0j]]
        >>> print(a.cumprod(1))
        [[  1+0j,   2+0j,   6+0j],
         [  4+0j,  20+0j, 120+0j]]

        Returns
        -------
        :class:`APyCFloatArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nanprod(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyCFloatArray | APyCFloat:
        """
        Return product of the elements along a given axis treating NaN as 0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to calculate the product across. If not given an axis it will
            return the product of the flattened array.

        Returns
        -------
        :class:`APyCFloatArray` or :class:`APyCFloat`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nancumprod(self, axis: int | None = None) -> APyCFloatArray:
        """
        Return cumulative product of elements along a given axis treating NaN as 0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to calculate the product across. If not given an axis it will
            return the cumulative product of the flattened array.

        Returns
        -------
        :class:`APyCFloatArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    @overload
    def convolve(
        self, other: APyCFloatArray, mode: ConvolutionMode = ConvolutionMode.FULL
    ) -> APyCFloatArray:
        """
        Return the discrete linear convolution with another one-dimensional array.

        Requires that ``ndim = 1`` for both `self` and `other`.

        Parameters
        ----------
        other : :class:`APyCFloatArray`
            The one-dimensional array of length :code:`N` to convolve with.

        mode : :class:`ConvolutionMode` or {'full', 'same', 'valid'}, default: :class:`~ConvolutionMode.FULL`
            :class:`~ConvolutionMode.FULL`, 'full':
                Return the full convolution for each point of overlap. The
                resulting single-dimensional shape will have length :code:`N + M -
                1`. Boundary effects occurs for points where the `a` and `v` do not
                overlap completely.
            :class:`~ConvolutionMode.SAME`, 'same':
                Return a convolution of length :code:`max(M, N)`. Boundary effects
                still occur around the edges of the result.
            :class:`~ConvolutionMode.VALID`, 'valid':
                Return the convolution for each point of full overlap. The
                resulting single-dimensional shape will have length :code:`max(M, N)
                - min(M, N) + 1`

        Returns
        -------
        convolved : :class:`APyCFloatArray`
            The convolved array.
        """

    @overload
    def convolve(
        self, other: APyCFloatArray, mode: Literal["full", "same", "valid"] = "full"
    ) -> APyCFloatArray: ...
    def conj(self) -> APyCFloatArray:
        """
        Return complex conjugate.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def hermitian_transpose(self) -> APyCFloatArray:
        """
        Return the Hermitian transpose.

        This is equivalent to calling :func:`transpose` followed by :func:`conj`.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def outer(self, rhs: APyCFloatArray) -> APyCFloatArray:
        """
        Compute the outer product between `self` and `rhs`.

        The outer product of 1-D arrays `a` and `b` of length :code:`M` and
        :code:`N`, respectively, is

        .. code-block:: python

            [[   a_0*b_0,     a_0*b_1,   ...     a_0*b_{N-1}   ],
             [   a_1*b_0,        .                    .        ],
             [      .                     .           .        ],
             [ a_{M-1}*b_0,     ...      ...   a_{M-1}*b_{N-1} ]]

        .. versionadded:: 0.5

        Parameters
        ----------
        rhs : :class:`APyCFloatArray`
            Second 1-D input vector to outer product.

        Returns
        -------
        :class:`APyCFloatArray`
        """

    def __matmul__(self, rhs: APyCFloatArray) -> APyCFloatArray | APyCFloat: ...
    def __repr__(self) -> str: ...
    def __str__(self, base: int = 10) -> str: ...
    def __getitem__(
        self,
        key: int
        | slice
        | types.EllipsisType
        | Annotated[NDArray[numpy.bool_], dict(order="C")]
        | tuple[int | slice | types.EllipsisType, ...],
    ) -> APyCFloatArray | APyCFloat: ...
    def __setitem__(
        self,
        key: int
        | slice
        | types.EllipsisType
        | Annotated[NDArray[numpy.bool_], dict(order="C")]
        | tuple[int | slice | types.EllipsisType, ...],
        val: APyCFloatArray | APyCFloat | int | float | complex,
    ) -> None:
        """
        Assign a value to the selected elements.

        .. versionadded:: 0.6
            Direct assignment of Python integers, floats, and complex numbers.
        """

    def __len__(self) -> int: ...
    def __iter__(self) -> APyCFloatArrayIterator:
        """
        Iterate over the first axis.

        .. versionadded:: 0.6
        """

    def __array__(
        self, dtype: object | None = None, copy: bool | None = None
    ) -> NDArray[numpy.complex128]: ...
    @overload
    def __and__(self, arg: APyCFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __and__(self, arg: APyCFloat, /) -> APyCFloatArray:
        """
        Return the bitwise AND after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __rand__(self, arg: APyCFloat, /) -> APyCFloatArray:
        """
        Return the bitwise AND after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    @overload
    def __or__(self, arg: APyCFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __or__(self, arg: APyCFloat, /) -> APyCFloatArray:
        """
        Return the bitwise OR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __ror__(self, arg: APyCFloat, /) -> APyCFloatArray:
        """
        Return the bitwise OR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    @overload
    def __xor__(self, arg: APyCFloatArray, /) -> APyCFloatArray: ...
    @overload
    def __xor__(self, arg: APyCFloat, /) -> APyCFloatArray:
        """
        Return the bitwise XOR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __rxor__(self, arg: APyCFloat, /) -> APyCFloatArray:
        """
        Return the bitwise XOR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def all(
        self,
        axis: int | tuple[int, ...] | None = None,
        out: NDArray[Any] | None = None,
        keepdims: bool = False,
        *,
        where: object = True,
    ) -> bool | NDArray[Any]:
        """
        Test whether all selected elements are nonzero. Empty reductions are true.

        Reduce over one axis, a tuple of axes, or the whole array by default. Use keepdims to retain reduced axes with size one. NumPy handles the optional output array (out) and broadcast mask (where).

        .. versionadded:: 0.6
        """

    def any(
        self,
        axis: int | tuple[int, ...] | None = None,
        out: NDArray[Any] | None = None,
        keepdims: bool = False,
        *,
        where: object = True,
    ) -> bool | NDArray[Any]:
        """
        Test whether any selected element is nonzero. Empty reductions are false.

        Reduce over one axis, a tuple of axes, or the whole array by default. Use keepdims to retain reduced axes with size one. NumPy handles the optional output array (out) and broadcast mask (where).

        .. versionadded:: 0.6
        """

class APyCFloatArrayIterator:
    def __iter__(self) -> APyCFloatArrayIterator: ...
    def __next__(self) -> APyCFloatArray | APyCFloat: ...

class APyFixed:
    """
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

        \\underbrace{
            \\underbrace{
                x_{n-1} \\; x_{n-2} \\; \\ldots \\; x_{k+1} \\; x_{k}
            }_{\\texttt{int\\_bits}}
            \\; . \\;
            \\underbrace{
                x_{k-1} \\; x_{k-2} \\; \\ldots \\; x_{1} \\; x_{0}
            }_{\\texttt{frac\\_bits}}
        }_{\\texttt{bits}}

    The following is an example of a fixed-point number with :code:`bits=8`,
    :code:`int_bits=5`, and :code:`frac_bits=3`, that has a stored value of -6.625

    .. math::

        \\begin{align*}
            1 \\, 1 \\, 0 \\, 0 \\, 1 \\,.\\, 0 \\, 1 \\, 1_{2} = \\frac{-53_{10}}{2^3} = -6.625_{10}
        \\end{align*}

    APyFixed uses static word-length inference to determine word lengths of results to
    arithmetic operations. This ensures that overflow or quantization **never** occurs
    unless explicitly instructed to by a user through the :func:`cast` method. The following
    table shows word lengths of elementary arithmetic operations.


    .. note::
        For real-valued fixed-point array formats, see :class:`APyFixedArray`. For \\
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

    def __init__(
        self,
        bit_pattern: int,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> None:
        """
        Construct an :class:`APyFixed` from a bit pattern.

        `spec` may be any real or complex fixed-point scalar or array. Only its
        bit-specifiers are used, and it cannot be combined with explicit
        bit-specifiers.

        .. versionadded:: 0.6
        """

    def copy(self) -> APyFixed:
        """
        Create a copy of the object.

        .. versionadded:: 0.3
        """

    def __copy__(self) -> APyFixed: ...
    def __deepcopy__(self, memo: dict[int, Any]) -> APyFixed: ...
    def __getstate__(self) -> tuple[int, int, list[int]]: ...
    def __setstate__(self, arg: tuple[int, int, Sequence[int]], /) -> None: ...
    @overload
    def __eq__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __eq__(self, arg: int, /) -> bool: ...
    @overload
    def __eq__(self, arg: float, /) -> bool: ...
    @overload
    def __ne__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __ne__(self, arg: int, /) -> bool: ...
    @overload
    def __ne__(self, arg: float, /) -> bool: ...
    @overload
    def __lt__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __lt__(self, arg: int, /) -> bool: ...
    @overload
    def __lt__(self, arg: float, /) -> bool: ...
    @overload
    def __le__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __le__(self, arg: int, /) -> bool: ...
    @overload
    def __le__(self, arg: float, /) -> bool: ...
    @overload
    def __gt__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __gt__(self, arg: int, /) -> bool: ...
    @overload
    def __gt__(self, arg: float, /) -> bool: ...
    @overload
    def __ge__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __ge__(self, arg: int, /) -> bool: ...
    @overload
    def __ge__(self, arg: float, /) -> bool: ...
    @overload
    def __add__(self, arg: APyFixed, /) -> APyFixed: ...
    @overload
    def __add__(self, arg: int, /) -> APyFixed: ...
    @overload
    def __add__(self, arg: float, /) -> APyFixed: ...
    @overload
    def __add__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __add__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __sub__(self, arg: APyFixed, /) -> APyFixed: ...
    @overload
    def __sub__(self, arg: int, /) -> APyFixed: ...
    @overload
    def __sub__(self, arg: float, /) -> APyFixed: ...
    @overload
    def __sub__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __sub__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __mul__(self, arg: APyFixed, /) -> APyFixed: ...
    @overload
    def __mul__(self, arg: int, /) -> APyFixed: ...
    @overload
    def __mul__(self, arg: float, /) -> APyFixed: ...
    @overload
    def __mul__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __mul__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: APyFixed, /) -> APyFixed: ...
    @overload
    def __truediv__(self, arg: int, /) -> APyFixed: ...
    @overload
    def __truediv__(self, arg: float, /) -> APyFixed: ...
    @overload
    def __truediv__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __truediv__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    def __neg__(self) -> APyFixed: ...
    def __pos__(self) -> APyFixed: ...
    def __ilshift__(self, arg: int, /) -> APyFixed: ...
    def __irshift__(self, arg: int, /) -> APyFixed: ...
    def __and__(self, arg: APyFixed, /) -> APyFixed:
        """
        Return the bitwise AND after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __or__(self, arg: APyFixed, /) -> APyFixed:
        """
        Return the bitwise OR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __xor__(self, arg: APyFixed, /) -> APyFixed:
        """
        Return the bitwise XOR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __invert__(self) -> APyFixed: ...
    @overload
    def __radd__(self, arg: int, /) -> APyFixed: ...
    @overload
    def __radd__(self, arg: float, /) -> APyFixed: ...
    @overload
    def __radd__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __radd__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: int, /) -> APyFixed: ...
    @overload
    def __rsub__(self, arg: float, /) -> APyFixed: ...
    @overload
    def __rsub__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __rsub__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: int, /) -> APyFixed: ...
    @overload
    def __rmul__(self, arg: float, /) -> APyFixed: ...
    @overload
    def __rmul__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __rmul__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: int, /) -> APyFixed: ...
    @overload
    def __rtruediv__(self, arg: float, /) -> APyFixed: ...
    @overload
    def __rtruediv__(self, arg: complex, /) -> APyCFixed: ...
    @overload
    def __rtruediv__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    def __pow__(self, arg: int, /) -> APyFixed: ...
    def to_bits(self) -> int:
        """
        Return underlying bit-pattern in an :class:`int`.

        Examples
        --------
        >>> import apytypes as apy

        Create fixed-point number `fx_a` of value -5.75

        >>> fx_a = apy.fx(-5.75, int_bits=4, frac_bits=4)

        Returns: 164 == 0xA4 == 0b10100100

        >>> fx_a.to_bits()
        164

        Returns
        -------
        :class:`int`
        """

    @overload
    def __getitem__(self, index: int) -> int:
        """
        Get a single raw bit from the fixed-point bit pattern.

        .. versionadded:: 0.6

        Index ``0`` corresponds to the least-significant integer bit. Negative
        indices correspond to fractional bits.

        Parameters
        ----------
        index : :class:`int`
            Bit index in the fixed-point domain.

        Returns
        -------
        :class:`int`
            Either ``0`` or ``1``.
        """

    @overload
    def __getitem__(self, index: slice) -> int:
        """
        Get an inclusive HDL-style bit range from the raw fixed-point bit pattern.

        .. versionadded:: 0.6

        The slice syntax is interpreted as ``msb:lsb`` (inclusive), unlike
        regular Python slicing. Open-ended bounds are allowed:

        - ``x[3:]`` returns bits from index ``3`` down to the least-significant bit.
        - ``x[:3]`` returns bits from the most-significant bit down to index ``3``.

        Parameters
        ----------
        index : :class:`slice`
            HDL-style inclusive bit range with ``start >= stop``.

        Returns
        -------
        :class:`int`
            The extracted bit range as an unsigned integer.
        """

    def to_fraction(self) -> object:
        """
        Get the exact rational value of the :class:`APyFixed`.

        .. versionadded:: 0.5

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.fx(0.125, int_bits=3, frac_bits=15)
        >>> a.to_fraction()
        Fraction(1, 8)

        Returns
        -------
        :class:`Fraction`
            A fraction representing the exact value of the fixed-point number.
        """

    def as_integer_ratio(self) -> object:
        """
        Get (numerator, denominator)-tuple for the exact rational value of the :class:`APyFixed`.

        .. versionadded:: 0.5

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.fx(0.125, int_bits=3, frac_bits=15)
        >>> a.as_integer_ratio()
        (1, 8)

        Returns
        -------
        :class:`tuple`
            A tuple representing the exact value of the fixed-point number.
        """

    @property
    def bits(self) -> int:
        """
        Total number of bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def frac_bits(self) -> int:
        """
        Number of fractional bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def int_bits(self) -> int:
        """
        Number of integer bits.

        Returns
        -------
        :class:`int`
        """

    def is_identical(self, other: APyFixed | APyFixedArray) -> bool:
        """
        Test if two fixed-point objects are exactly identical.

        Two `APyFixed` objects are considered exactly identical if, and only if,
        they represent the same fixed-point value, and have the exact same
        bit-specification (`bits`, `int_bits`, and `frac_bits`). This is a more
        restrictive test than ``==``,  that only tests equality of the numerical
        fixed-point value.

        Parameters
        ----------
        other : :class:`APyFixed`
            The fixed-point number to test identicality against

        Examples
        --------
        >>> import apytypes as apy
        >>> fx_a = apy.fx(2.0, int_bits=3, frac_bits=3)
        >>> fx_b = apy.fx(2.0, int_bits=4, frac_bits=3)

        `fx_a` and `fx_b` store the same fixed-point value

        >>> fx_a == fx_b
        True

        `fx_a` and `fx_b` differ in the `int_bits` specifier

        >>> fx_a.is_identical(fx_b)
        False

        Returns
        -------
        :class:`bool`
        """

    @property
    def is_zero(self) -> bool:
        """True if the value equals zero, false otherwise."""

    def cast(
        self,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        quantization: QuantizationMode | None = None,
        overflow: OverflowMode | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyFixed:
        """
        Change format of the fixed-point number.

        This is the primary method for performing quantization and
        overflowing/saturation when dealing with APyTypes fixed-point numbers.

        Specify only `int_bits` to keep the current `frac_bits`, or only
        `frac_bits` to keep the current `int_bits`. You can also specify any
        two of `bits`, `int_bits`, and `frac_bits`. `bits` alone is not enough.

        Parameters
        ----------
        int_bits : :class:`int`, optional
            Number of integer bits in the result.
        frac_bits : :class:`int`, optional
            Number of fractional bits in the result.
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use in this cast.
        overflow : :class:`OverflowMode`, optional
            Overflowing mode to use in this cast.
        bits : :class:`int`, optional
            Total number of bits in the result.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the result format. Real and complex types are
            both accepted; only bit-specifiers are used. Cannot be combined with
            explicit bit-specifiers.

            .. versionadded:: 0.6

        Examples
        --------
        >>> import apytypes as apy
        >>> fx = apy.fx(2.125, int_bits=3, frac_bits=3)

        Truncation (2.0)

        >>> fx.cast(frac_bits=2, quantization=apy.QuantizationMode.TRN)
        APyFixed(8, int_bits=3, frac_bits=2)

        Rounding (2.25)

        >>> fx.cast(frac_bits=2, quantization=apy.QuantizationMode.RND)
        APyFixed(9, int_bits=3, frac_bits=2)

        Two's complement overflowing (-1.875)

        >>> fx.cast(int_bits=2, overflow=apy.OverflowMode.WRAP)
        APyFixed(17, int_bits=2, frac_bits=3)

        Returns
        -------
        :class:`APyFixed`
        """

    @property
    def leading_ones(self) -> int:
        """
        Number of leading ones.

        Returns
        -------
        :class:`int`
        """

    @property
    def leading_zeros(self) -> int:
        """
        Number of leading zeros.

        Returns
        -------
        :class:`int`
        """

    @property
    def leading_fractional_zeros(self) -> int:
        """
        Number of leading zeros after the binary fixed-point.

        Returns
        -------
        :class:`int`
        """

    @property
    def leading_signs(self) -> int:
        """
        Number of leading sign-bits.

        That is, the number of bits that is identical to the most significant bit.

        Returns
        -------
        :class:`int`
        """

    @property
    def trailing_zeros(self) -> int:
        """
        Number of trailing zeros.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`int`
        """

    @property
    def real(self) -> APyFixed:
        """
        Real part.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyFixed`
        """

    @property
    def imag(self) -> APyFixed:
        """
        Imaginary part.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyFixed`
        """

    def __abs__(self) -> APyFixed: ...
    def next_up(self) -> APyFixed:
        """
        Return the next representable fixed-point number in the same format.

        The word length is not increased. At the maximum representable value,
        the result is unchanged: the operation saturates instead of wrapping.

        .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFixed`
        """

    def next_down(self) -> APyFixed:
        """
        Return the previous representable fixed-point number in the same format.

        The word length is not increased. At the minimum representable value,
        the result is unchanged: the operation saturates instead of wrapping.

        .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFixed`
        """

    def __int__(self) -> int:
        """
        Convert to a Python integer, truncating toward zero.

        .. versionadded:: 0.6
        """

    def __trunc__(self) -> int:
        """
        Convert to a Python integer, truncating toward zero.

        .. versionadded:: 0.6
        """

    def __bool__(self) -> bool:
        """
        Return whether the value is nonzero.

        .. versionadded:: 0.6
        """

    def __float__(self) -> float: ...
    def __repr__(self) -> str: ...
    def __str__(self, base: int = 10) -> str: ...
    def __lshift__(self, shift_amnt: int) -> APyFixed: ...
    def __rshift__(self, shift_amnt: int) -> APyFixed: ...
    @staticmethod
    def from_float(
        value: object,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
        overflow_mode: OverflowMode | None = None,
    ) -> APyFixed:
        """
        Create an :class:`APyFixed` object from an :class:`int`, :class:`float`,
        :class:`APyFixed`, or :class:`APyFloat`.

        NumPy :class:`numpy.float16` and :code:`ml_dtypes.bfloat16` scalars
        are also accepted.

        .. attention::
            It is in all cases better to use :func:`~apytypes.APyFixed.cast` to
            create an :class:`APyFixed` from another :class:`APyFixed`.

        The input is rounded to nearest, ties away from zero
        (:class:`QuantizationMode.RND_INF`), before handling overflow.
        Specify two of `bits`, `int_bits`, `frac_bits`, or supply `spec`.

        Parameters
        ----------
        value : :class:`int`, :class:`float`
            Floating point value to initialize from
        int_bits : :class:`int`, optional
            Number of integer bits in the created fixed-point object
        frac_bits : :class:`int`, optional
            Number of fractional bits in the created fixed-point object
        bits : :class:`int`, optional
            Total number of bits in the created fixed-point object
        overflow_mode : :class:`OverflowMode`, optional
            Override the current fixed-point conversion overflow mode
            (initially :class:`OverflowMode.WRAP`). Use :class:`OverflowMode.SAT`
            to saturate or :class:`OverflowMode.ERROR` to raise :exc:`OverflowError`.

            .. versionadded:: 0.6
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the output format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Examples
        --------
        >>> import apytypes as apy
        >>> fx_a = apy.APyFixed.from_float(1.234, int_bits=2, frac_bits=2)

        Fixed-point `fx_a`, initialized from the floating-point value 1.234,
        rounded to 1.25 as it is the closest representable number

        >>> fx_a
        APyFixed(5, int_bits=2, frac_bits=2)
        >>> str(fx_a)
        '1.25'

        Returns
        -------
        :class:`APyFixed`
        """

    @staticmethod
    def from_number(
        value: object,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
        overflow_mode: OverflowMode | None = None,
    ) -> APyFixed:
        """
        Alias for :func:`~apytypes.APyFixed.from_float`.

        `spec` accepts a real or complex fixed-point scalar or array and copies
        only its bit-specifiers.

        .. versionadded:: 0.6
        """

    @staticmethod
    def from_str(
        string_value: str,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        base: int = 10,
        bits: int | None = None,
        *,
        spec: object | None = None,
        overflow_mode: OverflowMode | None = None,
    ) -> APyFixed:
        """
        Create an :class:`APyFixed` object from :class:`str`.

        Exactly two of three bit-specifiers (`bits`, `int_bits`, `frac_bits`) must
        be set.

        Parameters
        ----------
        string_value : str
            String to initialize the value from
        int_bits : :class:`int`, optional
            Number of integer bits in the created fixed-point object
        frac_bits : :class:`int`, optional
            Number of fractional bits in the created fixed-point object
        base : :class:`int`, default: 10
            Numeric base used in `string_value`
        bits : :class:`int`, optional
            Total number of bits in the created fixed-point object
        overflow_mode : :class:`OverflowMode`, optional
            Override the current fixed-point conversion overflow mode
            (initially :class:`OverflowMode.WRAP`). Use :class:`OverflowMode.SAT`
            to saturate or :class:`OverflowMode.ERROR` to raise :exc:`OverflowError`.

            .. versionadded:: 0.6
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the output format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Examples
        --------
        >>> import apytypes as apy

        Larger fixed-point value initialization from a string (base-10)

        >>> fx_a = apy.APyFixed.from_str(
        ...     "-1376018206341311063223476816643087998331620501540496640."
        ...     "021222579872958058370179355618716816066859017361262100333952697594702"
        ...     "314679773970519809467311447652539955943903993200932791396783892142688"
        ...     "708904952458654442554723081083186210082207584128592922850820472478833"
        ...     "257136662269306798708182072507551281664490003441493733349403017982015"
        ...     "56238154807942919433116912841796875",
        ...     bits=511,
        ...     int_bits=199,
        ...     base=10,
        ... )

        Returns
        -------
        :class:`APyFixed`
        """

class APyFixedArray:
    """
    Multidimensional array with a configurable fixed-point format.

    .. versionadded:: 0.6
        Arithmetic with Python :class:`complex` numbers returns an :class:`APyCFixedArray`.
    """

    def __init__(
        self,
        bit_pattern_sequence: Iterable[Any],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> None:
        """
        Construct an :class:`APyFixedArray` from bit patterns.

        `spec` may be any real or complex fixed-point scalar or array. Only its
        bit-specifiers are used, and it cannot be combined with explicit
        bit-specifiers.

        .. versionadded:: 0.6
        """

    def copy(self) -> APyFixedArray:
        """
        Create a copy of the object.

        .. versionadded:: 0.3
        """

    def __copy__(self) -> APyFixedArray: ...
    def __deepcopy__(self, memo: dict[int, Any]) -> APyFixedArray: ...
    def __getstate__(self) -> tuple[int, int, list[int], list[int]]: ...
    def __setstate__(
        self, arg: tuple[int, int, Sequence[int], Sequence[int]], /
    ) -> None: ...
    @overload
    def __add__(self, arg: APyFixedArray, /) -> APyFixedArray: ...
    @overload
    def __add__(self, arg: APyFixed, /) -> APyFixedArray: ...
    @overload
    def __add__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __add__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __add__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __add__(self, arg: int, /) -> APyFixedArray: ...
    @overload
    def __add__(self, arg: float, /) -> APyFixedArray: ...
    @overload
    def __add__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __sub__(self, arg: APyFixedArray, /) -> APyFixedArray: ...
    @overload
    def __sub__(self, arg: APyFixed, /) -> APyFixedArray: ...
    @overload
    def __sub__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __sub__(self, arg: int, /) -> APyFixedArray: ...
    @overload
    def __sub__(self, arg: float, /) -> APyFixedArray: ...
    @overload
    def __sub__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __mul__(self, arg: APyFixedArray, /) -> APyFixedArray: ...
    @overload
    def __mul__(self, arg: APyFixed, /) -> APyFixedArray: ...
    @overload
    def __mul__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __mul__(self, arg: int, /) -> APyFixedArray: ...
    @overload
    def __mul__(self, arg: float, /) -> APyFixedArray: ...
    @overload
    def __mul__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: APyFixedArray, /) -> APyFixedArray: ...
    @overload
    def __truediv__(self, arg: APyFixed, /) -> APyFixedArray: ...
    @overload
    def __truediv__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __truediv__(self, arg: int, /) -> APyFixedArray: ...
    @overload
    def __truediv__(self, arg: float, /) -> APyFixedArray: ...
    @overload
    def __truediv__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    def __neg__(self) -> APyFixedArray: ...
    def __pos__(self) -> APyFixedArray: ...
    def __ilshift__(self, arg: int, /) -> APyFixedArray: ...
    def __irshift__(self, arg: int, /) -> APyFixedArray: ...
    def __lshift__(self, arg: int, /) -> APyFixedArray: ...
    def __rshift__(self, arg: int, /) -> APyFixedArray: ...
    @overload
    def __eq__(self, arg: APyFixedArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: APyFixed, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyFixedArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyFixed, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __lt__(self, arg: APyFixedArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __lt__(self, arg: APyFixed, /) -> NDArray[numpy.bool]: ...
    @overload
    def __lt__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __lt__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __gt__(self, arg: APyFixedArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __gt__(self, arg: APyFixed, /) -> NDArray[numpy.bool]: ...
    @overload
    def __gt__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __gt__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __le__(self, arg: APyFixedArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __le__(self, arg: APyFixed, /) -> NDArray[numpy.bool]: ...
    @overload
    def __le__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __le__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ge__(self, arg: APyFixedArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ge__(self, arg: APyFixed, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ge__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ge__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __radd__(self, arg: APyFixed, /) -> APyFixedArray: ...
    @overload
    def __radd__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __radd__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __radd__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __radd__(self, arg: int, /) -> APyFixedArray: ...
    @overload
    def __radd__(self, arg: float, /) -> APyFixedArray: ...
    @overload
    def __radd__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: APyFixed, /) -> APyFixedArray: ...
    @overload
    def __rsub__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __rsub__(self, arg: int, /) -> APyFixedArray: ...
    @overload
    def __rsub__(self, arg: float, /) -> APyFixedArray: ...
    @overload
    def __rsub__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: APyFixed, /) -> APyFixedArray: ...
    @overload
    def __rmul__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __rmul__(self, arg: int, /) -> APyFixedArray: ...
    @overload
    def __rmul__(self, arg: float, /) -> APyFixedArray: ...
    @overload
    def __rmul__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: APyFixed, /) -> APyFixedArray: ...
    @overload
    def __rtruediv__(self, arg: APyCFixed, /) -> APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: complex, /) -> APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: APyCFixedArray, /) -> APyCFixedArray: ...
    @overload
    def __rtruediv__(self, arg: int, /) -> APyFixedArray: ...
    @overload
    def __rtruediv__(self, arg: float, /) -> APyFixedArray: ...
    @overload
    def __rtruediv__(self, arg: NDArray, /) -> APyFixedArray | APyCFixedArray: ...
    def __invert__(self) -> APyFixedArray: ...
    @property
    def bits(self) -> int:
        """
        Total number of bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def int_bits(self) -> int:
        """
        Number of integer bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def frac_bits(self) -> int:
        """
        Number of fractional bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def shape(self) -> tuple[int, ...]:
        """
        The shape of the array.

        Returns
        -------
        :class:`tuple` of :class:`int`
        """

    @property
    def ndim(self) -> int:
        """
        Number of dimensions in the array.

        Returns
        -------
        :class:`int`
        """

    @property
    def T(self) -> APyFixedArray:
        """
        The transposition of the array.

        Equivalent to calling :func:`transpose`.

        Returns
        -------
        :class:`APyFixedArray`
        """

    @property
    def real(self) -> APyFixedArray:
        """
        Real part.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyFixedArray`
        """

    @property
    def imag(self) -> APyFixedArray:
        """
        Imaginary part.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyFixedArray`
        """

    @property
    def trailing_zeros(self) -> NDArray[numpy.uint64]:
        """
        Number of trailing zeros.

        .. versionadded:: 0.5

        Returns
        -------
        Array of :class:`int`
        """

    @property
    def leading_zeros(self) -> NDArray[numpy.uint64]:
        """
        Number of leading zeros.

        .. versionadded:: 0.5

        Returns
        -------
        Array of :class:`int`
        """

    @property
    def leading_ones(self) -> NDArray[numpy.uint64]:
        """
        Number of leading ones.

        .. versionadded:: 0.5

        Returns
        -------
        Array of :class:`int`
        """

    @property
    def leading_signs(self) -> NDArray[numpy.uint64]:
        """
        Number of leading sign-bits.

        That is, the number of bits that is identical to the most significant bit.

        .. versionadded:: 0.5

        Returns
        -------
        Array of :class:`int`
        """

    @property
    def is_zero(self) -> NDArray[numpy.bool]:
        """
        True if value equals zero, false otherwise.

        .. versionadded:: 0.5

        Returns
        -------
        Array of :class:`bool`
        """

    def to_numpy(
        self, dtype: object | None = None, copy: bool | None = None
    ) -> NDArray[numpy.float64]:
        """
        Return array as a :class:`numpy.ndarray` of :class:`numpy.float64`.

        The returned array has the same `shape` and values as `self`. This
        method rounds away from infinity on ties.

        Parameters
        ----------
        dtype : :py:class:`numpy.dtype`
            The desired data type of the output array. This parameter is currently ignored.
        copy : :class:`bool`
            Whether to copy the data or not. Must be :code:`True` or :code:`None`.

        Returns
        -------
        :class:`numpy.ndarray`
        """

    def to_bits(
        self, numpy: bool = False
    ) -> (
        list
        | NDArray[numpy.uint64]
        | NDArray[numpy.uint32]
        | NDArray[numpy.uint16]
        | NDArray[numpy.uint8]
    ):
        """
        Return the underlying bit representations.

        Parameters
        ----------
        numpy : :class:`bool`, default: :code:`False`
            If :code:`True`, return the bit representations in a :class:`numpy.ndarray`.
            If :code:`False`, return the bit representations in a :class:`list`.

        Raises
        ------
        :class:`ValueError`
            If *numpy* is :code:`True` and the total number of bits is more than 64.

        Examples
        --------
        >>> from apytypes import fx
        >>> a = fx([2, 3, 4, 5], int_bits=5, frac_bits=1)
        >>> a
        APyFixedArray([ 4,  6,  8, 10], int_bits=5, frac_bits=1)
        >>> a.to_bits()
        [4, 6, 8, 10]
        >>> a.to_bits(numpy=True)
        array([ 4,  6,  8, 10], dtype=uint8)

        Returns
        -------
        :class:`list` of :class:`int` or :class:`numpy.ndarray`
        """

    def reshape(self, new_shape: int | tuple[int, ...]) -> APyFixedArray:
        """
        Reshape the APyFixedArray to the specified shape without changing its data.

        Parameters
        ----------
        new_shape : :class:`int` or :class:`tuple` of :class:`int`
            The new shape should be compatible with the original shape. If a
            dimension is -1, its value will be inferred from the length of the array
            and remaining dimensions. Only one dimension can be -1.

        Raises
        ------
        :class:`ValueError`
            If negative dimensions less than -1 are provided, if the total size of
            the new array is not unchanged and divisible by the known dimensions, or
            if the total number of elements does not match the original array.

        Examples
        --------
        >>> from apytypes import fx
        >>> a = fx([2, 3, 4, 5], int_bits=5, frac_bits=1)
        >>> a
        APyFixedArray([ 4,  6,  8, 10], int_bits=5, frac_bits=1)

        >>> a.reshape((2, 2))
        APyFixedArray([[ 4,  6],
                       [ 8, 10]], int_bits=5, frac_bits=1)

        >>> a.reshape((4, 1))
        APyFixedArray([[ 4],
                       [ 6],
                       [ 8],
                       [10]], int_bits=5, frac_bits=1)

        Returns
        -------
        :class:`APyFixedArray`
        """

    def flatten(self) -> APyFixedArray:
        """
        Return a copy of the array collapsed into one dimension.

        Examples
        --------
        >>> from apytypes import fx
        >>> a = fx([[2, 3], [4, 5]], int_bits=5, frac_bits=1)
        >>> a
        APyFixedArray([[ 4,  6],
                       [ 8, 10]], int_bits=5, frac_bits=1)

        >>> a.flatten()
        APyFixedArray([ 4,  6,  8, 10], int_bits=5, frac_bits=1)

        Returns
        -------
        :class:`APyFixedArray`
        """

    def ravel(self) -> APyFixedArray:
        """
        Return a copy of the array collapsed into one dimension. Same as flatten
        with current memory-copy model.

        Examples
        --------
        >>> from apytypes import fx
        >>> a = fx([[2, 3], [4, 5]], int_bits=5, frac_bits=1)
        >>> a
        APyFixedArray([[ 4,  6],
                       [ 8, 10]], int_bits=5, frac_bits=1)

        >>> a.ravel()
        APyFixedArray([ 4,  6,  8, 10], int_bits=5, frac_bits=1)

        Returns
        -------
        :class:`APyFixedArray`
        """

    def is_identical(self, other: object) -> bool:
        """
        Test if two :class:`APyFixedArray` objects are identical.

        Two :class:`APyFixedArray` objects are considered identical if, and only if

        - They represent exactly the same tensor shape
        - They store the exact same fixed-point values in all tensor elements
        - They have the exact same bit specification (`bits`, `int_bits`, and
          `frac_bits` are all equal)

        Returns
        -------
        :class:`bool`
        """

    def swapaxes(self, axis1: int, axis2: int) -> APyFixedArray:
        """
        Interchange two axes of an array.

        Parameters
        ----------
        axis1 : :class:`int`
            First axis.
        axis2 : :class:`int`
            Second axis.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.fx([[1, 2, 3]], int_bits=5, frac_bits=0)
        >>> a
        APyFixedArray([[1, 2, 3]], int_bits=5, frac_bits=0)
        >>> a.swapaxes(0, 1)
        APyFixedArray([[1],
                       [2],
                       [3]], int_bits=5, frac_bits=0)

        >>> b = apy.fx([[[0, 1], [2, 3]], [[4, 5], [6, 7]]], int_bits=5, frac_bits=0)
        >>> b
        APyFixedArray([[[0, 1],
                        [2, 3]],
        <BLANKLINE>
                       [[4, 5],
                        [6, 7]]], int_bits=5, frac_bits=0)
        >>> b.swapaxes(0, 2)
        APyFixedArray([[[0, 4],
                        [2, 6]],
        <BLANKLINE>
                       [[1, 5],
                        [3, 7]]], int_bits=5, frac_bits=0)

        Returns
        -------
        a_swapped : :class:`APyFixedArray`
            Copy of `a` with axes swapped
        """

    def transpose(self, axes: tuple[int, ...] | None = None) -> APyFixedArray:
        """
        Return copy of array with axes transposed.

        For a 1-D array, this return the same array.
        For a 2-D array, this is the standard matrix transpose.
        For an n-D array, if axes are given, their order indicates how the
        axes are permuted (see Examples). If axes are not provided, then
        ``a.transpose(a).shape == a.shape[::-1]``.

        Parameters
        ----------
        axes : :class:`tuple` of :class:`int`, optional
            If specified, it must be a tuple or list which contains a permutation
            of [0,1,...,N-1] where N is the number of axes of `a`. The `i`'th axis
            of the returned array will correspond to the axis numbered ``axes[i]``
            of the input. If not specified, defaults to ``range(a.ndim)[::-1]``,
            which reverses the order of the axes.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.fx([[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]], int_bits=5, frac_bits=0)
        >>> a
        APyFixedArray([[1, 2, 3],
                       [4, 5, 6]], int_bits=5, frac_bits=0)
        >>> a.transpose()
        APyFixedArray([[1, 4],
                       [2, 5],
                       [3, 6]], int_bits=5, frac_bits=0)

        >>> b = apy.ones((1, 2, 3), int_bits=5, frac_bits=0)
        >>> b.transpose((1, 0, 2)).shape
        (2, 1, 3)
        >>> b.transpose((-2, -3, -1)).shape
        (2, 1, 3)

        Returns
        -------
        :class:`APyFixedArray`
            `a` with its axes permuted.
        """

    def cast(
        self,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        quantization: QuantizationMode | None = None,
        overflow: OverflowMode | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyFixedArray:
        """
        Change format of the fixed-point array.

        This is the primary method for performing quantization and
        overflowing/saturation when dealing with APyTypes fixed-point arrays.

        Specify only `int_bits` to keep the current `frac_bits`, or only
        `frac_bits` to keep the current `int_bits`. You can also specify any
        two of `bits`, `int_bits`, and `frac_bits`. `bits` alone is not enough.

        Parameters
        ----------
        int_bits : :class:`int`, optional
            Number of integer bits in the result.
        frac_bits : :class:`int`, optional
            Number of fractional bits in the result.
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use in this cast.
        overflow : :class:`OverflowMode`, optional
            Overflowing mode to use in this cast.
        bits : :class:`int`, optional
            Total number of bits in the result.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the result format. Real and complex types are
            both accepted; only bit-specifiers are used. Cannot be combined with
            explicit bit-specifiers.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFixedArray`
        """

    def broadcast_to(self, shape: int | tuple[int, ...]) -> APyFixedArray:
        """
        Broadcast array to new shape.

        .. versionadded:: 0.2

        Parameters
        ----------
        shape : :class:`tuple` of :class:`int` or :class:`int`
            The shape to broadcast to. A single integer ``i`` is interpreted as
            ``(i,)``.

        Returns
        -------
        :class:`APyFixedArray`
        """

    @overload
    def convolve(
        self, other: APyFixedArray, mode: ConvolutionMode = ConvolutionMode.FULL
    ) -> APyFixedArray:
        """
        Return the discrete linear convolution with another one-dimensional array.

        Requires that ``ndim = 1`` for both `self` and `other`.

        Parameters
        ----------
        other : :class:`APyFixedArray`
            The one-dimensional array of length :code:`N` to convolve with.

        mode : :class:`ConvolutionMode` or {'full', 'same', 'valid'}, default: :class:`~ConvolutionMode.FULL`
            :class:`~ConvolutionMode.FULL`, 'full':
                Return the full convolution for each point of overlap. The
                resulting single-dimensional shape will have length :code:`N + M -
                1`. Boundary effects occurs for points where the `a` and `v` do not
                overlap completely.
            :class:`~ConvolutionMode.SAME`, 'same':
                Return a convolution of length :code:`max(M, N)`. Boundary effects
                still occur around the edges of the result.
            :class:`~ConvolutionMode.VALID`, 'valid':
                Return the convolution for each point of full overlap. The
                resulting single-dimensional shape will have length :code:`max(M, N)
                - min(M, N) + 1`

        Returns
        -------
        convolved : :class:`APyFixedArray`
            The convolved array.
        """

    @overload
    def convolve(
        self, other: APyFixedArray, mode: Literal["full", "same", "valid"] = "full"
    ) -> APyFixedArray: ...
    def squeeze(self, axis: int | tuple[int, ...] | None = None) -> APyFixedArray:
        """
        Remove axes of size one at the specified axis/axes.

        If no axis is given, remove all dimensions with size one.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axes to squeeze, a given axis with a size other than one will result
            in an error. No given axes  will be remove all dimensions of size one.

        Returns
        -------
        :class:`APyFixedArray`

        Raises
        ------
        :class:`ValueError`
            If given an axis of a size other than one a ValueError will be thrown.
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def sum(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFixedArray | APyFixed:
        """
        Return the sum of the elements along specified axis/axes.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis/axes to summate across. Will summate the whole array if no int
            or tuple is specified.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyFixedArray([1, 2, 3, 4, 5, 6], int_bits=10, frac_bits=0)
        >>> a.sum()
        APyFixed(21, int_bits=13, frac_bits=0)

        Returns
        -------
        :class:`APyFixedArray` or :class:`APyFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def cumsum(self, axis: int | None = None) -> APyFixedArray:
        """
        Return the cumulative sum of the elements along a given axes.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axes to summate across. If not given an axis it will return the
            cumulative sum of the flattened array.

        Examples
        --------
        >>> from apytypes import fx
        >>> a = fx([[1, 2, 3], [4, 5, 6]], int_bits=10, frac_bits=0)
        >>> a
        APyFixedArray([[1, 2, 3],
                       [4, 5, 6]], int_bits=10, frac_bits=0)

        >>> a.cumsum()
        APyFixedArray([ 1,  3,  6, 10, 15, 21], int_bits=13, frac_bits=0)

        >>> a.cumsum(0)
        APyFixedArray([[1, 2, 3],
                       [5, 7, 9]], int_bits=11, frac_bits=0)

        >>> a.cumsum(1)
        APyFixedArray([[ 1,  3,  6],
                       [ 4,  9, 15]], int_bits=12, frac_bits=0)

        Returns
        -------
        :class:`APyFixedArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nansum(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFixedArray | APyFixed:
        """
        Return the sum of the elements along specified axis/axes treating NaN as 0.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis/axes to summate across. Will summate the whole array if no int
            or tuple is specified.

        Returns
        -------
        :class:`APyFixedArray` or :class:`APyFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nancumsum(self, axis: int | None = None) -> APyFixedArray:
        """
        Return the cumulative sum of the elements along a given axis treating NaN as
        0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to summate across. If not given an axis it will return the
            cumulative sum of the flattened array.

        Returns
        -------
        :class:`APyFixedArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def max(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFixedArray | APyFixed:
        """
        Return the maximum value from an array or the maximum values along an axis.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis to get the maximum along.

        Examples
        --------
        >>> from apytypes import fx
        >>> a = fx([[1, 2, 3], [4, 5, 6]], int_bits=10, frac_bits=0)
        >>> a
        APyFixedArray([[1, 2, 3],
                       [4, 5, 6]], int_bits=10, frac_bits=0)

        >>> a.max()
        APyFixed(6, int_bits=10, frac_bits=0)

        >>> a.max(0)
        APyFixedArray([4, 5, 6], int_bits=10, frac_bits=0)

        >>> a.max(1)
        APyFixedArray([3, 6], int_bits=10, frac_bits=0)

        Returns
        -------
        :class:`APyFixedArray` or :class:`APyFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def min(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFixedArray | APyFixed:
        """
        Return the minimum value from an array or the minimum values along an axis.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis to get the minimum along.

        Examples
        --------
        >>> from apytypes import fx
        >>> a = fx([[1, 2, 3], [4, 5, 6]], int_bits=10, frac_bits=0)
        >>> a
        APyFixedArray([[1, 2, 3],
                       [4, 5, 6]], int_bits=10, frac_bits=0)

        >>> a.min()
        APyFixed(1, int_bits=10, frac_bits=0)

        >>> a.min(0)
        APyFixedArray([1, 2, 3], int_bits=10, frac_bits=0)

        >>> a.min(1)
        APyFixedArray([1, 4], int_bits=10, frac_bits=0)

        Returns
        -------
        :class:`APyFixedArray` or :class:`APyFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nanmax(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFixedArray | APyFixed:
        """
        Return the maximum value from an array or the maximum values along an axis,
        ignoring NaN.

        Issues a warning when encountering an all-nan slice or axis.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis to get the maximum along.

        Returns
        -------
        :class:`APyFixedArray` or :class:`APyFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nanmin(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFixedArray | APyFixed:
        """
        Return the minimum value from an array or the minimum values along an axis,
        ignoring NaN.

        Issues a warning when encountering an all-nan slice or axis.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis to get the minimum along.

        Returns
        -------
        :class:`APyFixedArray` or :class:`APyFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def prod(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFixedArray | APyFixed:
        """
        Return the product of the elements along specified axis/axes.

        The number of integer bits of the product is :math:`\\texttt{int\\_bits}_{\\texttt{result}} = N \\times (\\texttt{int\\_bits} - 1) + 2`
        where :math:`N` is the number of elements in the product.

        Parameters
        ----------
        axis : :class:`tuple`, int, optional
            The axis/axes to calculate the product across. If not given an axis it
            will return the product of the flattened array.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.APyFixedArray([1, 2, 3, 4, 5, 6], int_bits=10, frac_bits=0)
        >>> a.prod()
        APyFixed(720, int_bits=56, frac_bits=0)

        Returns
        -------
        :class:`APyFixedArray` or :class:`APyFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def cumprod(self, axis: int | None = None) -> APyFixedArray:
        """
        Return the cumulative product of the elements along a given axes.

        The number of bits of the cumulative product is calculated as :math:`\\texttt{int\\_bits}_{\\texttt{result}} = \\max\\{N \\times (\\texttt{int\\_bits} - 1) + 2, \\texttt{int\\_bits}\\}` and
        :math:`\\texttt{frac\\_bits}_{\\texttt{result}} = \\max\\{N \\times \\texttt{frac\\_bits}, \\texttt{frac\\_bits}\\}`
        where :math:`N` is the number of elements in the product.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axes to calculate the product across. If not given an axis it will
            return the cumulative product of the flattened array.

        Examples
        --------
        >>> from apytypes import fx
        >>> a = fx([[1, 2, 3], [4, 5, 6]], int_bits=10, frac_bits=0)
        >>> a
        APyFixedArray([[1, 2, 3],
                       [4, 5, 6]], int_bits=10, frac_bits=0)

        >>> a.cumprod()
        APyFixedArray([  1,   2,   6,  24, 120, 720], int_bits=56, frac_bits=0)

        >>> a.cumprod(0)
        APyFixedArray([[ 1,  2,  3],
                       [ 4, 10, 18]], int_bits=20, frac_bits=0)

        >>> a.cumprod(1)
        APyFixedArray([[  1,   2,   6],
                       [  4,  20, 120]], int_bits=29, frac_bits=0)

        Returns
        -------
        :class:`APyFixedArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nanprod(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFixedArray | APyFixed:
        """
        Return the product of the elements along a given axis treating NaN as 0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to calculate the product across. If not given an axis it
            will return the product of the flattened array.

        Returns
        -------
        :class:`APyFixedArray` or :class:`APyFixed`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions
            for the array.
        """

    def nancumprod(self, axis: int | None = None) -> APyFixedArray:
        """
        Return the cumulative product of the elements along a given axis
        treating NaN as 0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to calculate the product across. If not given an axis it
            will return the cumulative product of the flattened array.

        Returns
        -------
        :class:`APyFixedArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions
            for the array.
        """

    def outer(self, rhs: APyFixedArray) -> APyFixedArray:
        """
        Compute the outer product between `self` and `rhs`.

        The outer product of 1-D arrays `a` and `b` of length :code:`M` and
        :code:`N`, respectively, is

        .. code-block:: python

            [[   a_0*b_0,     a_0*b_1,   ...     a_0*b_{N-1}   ],
             [   a_1*b_0,        .                    .        ],
             [      .                     .           .        ],
             [ a_{M-1}*b_0,     ...      ...   a_{M-1}*b_{N-1} ]]

        .. versionadded:: 0.5

        Parameters
        ----------
        rhs : :class:`APyFixedArray`
            Second 1-D input vector to outer product.

        Returns
        -------
        :class:`APyFixedArray`
        """

    @staticmethod
    def from_float(
        number_seq: Iterable[Any],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
        overflow_mode: OverflowMode | None = None,
    ) -> APyFixedArray:
        """
        Create an :class:`APyFixedArray` from iterable sequence of numbers.

        The input is rounded to nearest, ties away from zero
        (:class:`QuantizationMode.RND_INF`), before handling overflow.
        Specify two of `bits`, `int_bits`, `frac_bits`, or supply `spec`.

        Using NumPy arrays as input is in general faster than e.g. lists.

        Parameters
        ----------
        number_seq : :class:`~collections.abc.Iterable` of numbers.
            Values to initialize from. The tensor shape will be taken from the
            sequence shape.
        int_bits : :class:`int`, optional
            Number of integer bits in the created fixed-point tensor.
        frac_bits : :class:`int`, optional
            Number of fractional bits in the created fixed-point tensor.
        bits : :class:`int`, optional
            Total number of bits in the created fixed-point tensor.
        overflow_mode : :class:`OverflowMode`, optional
            Override the current fixed-point conversion overflow mode
            (initially :class:`OverflowMode.WRAP`). Use :class:`OverflowMode.SAT`
            to saturate or :class:`OverflowMode.ERROR` to raise :exc:`OverflowError`.

            .. versionadded:: 0.6
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the output format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyFixedArray.from_float([1.0, 1.25, 1.49], int_bits=2, frac_bits=2)
        >>> a
        APyFixedArray([4, 5, 6], int_bits=2, frac_bits=2)

        >>> b = apy.APyFixedArray.from_float(
        ...     [
        ...         [1.0, 2.0, 3.0],
        ...         [4.0, 5.0, 6.0],
        ...     ],
        ...     int_bits=5,
        ...     frac_bits=0,
        ... )
        >>> b
        APyFixedArray([[1, 2, 3],
                       [4, 5, 6]], int_bits=5, frac_bits=0)


        Returns
        -------
        :class:`APyFixedArray`

        See Also
        --------
        fx
        """

    @staticmethod
    def from_array(
        ndarray: Annotated[NDArray, dict(order="C")],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
        overflow_mode: OverflowMode | None = None,
    ) -> APyFixedArray:
        """
        Create an :class:`APyFixedArray` object from an ndarray.

        NumPy inputs include :class:`numpy.float16` and arrays with the
        :code:`ml_dtypes.bfloat16` dtype.

        The input is rounded to nearest, ties away from zero
        (:class:`QuantizationMode.RND_INF`), before handling overflow.
        Specify two of `bits`, `int_bits`, `frac_bits`, or supply `spec`.

        .. hint:: Using NumPy arrays as input is in general faster than e.g. lists.

        Parameters
        ----------
        ndarray : ndarray
            Values to initialize from. The tensor shape will be taken from the
            ndarray shape.
        int_bits : :class:`int`, optional
            Number of integer bits in the created fixed-point tensor.
        frac_bits : :class:`int`, optional
            Number of fractional bits in the created fixed-point tensor.
        bits : :class:`int`, optional
            Total number of bits in the created fixed-point tensor.
        overflow_mode : :class:`OverflowMode`, optional
            Override the current fixed-point conversion overflow mode
            (initially :class:`OverflowMode.WRAP`). Use :class:`OverflowMode.SAT`
            to saturate or :class:`OverflowMode.ERROR` to raise :exc:`OverflowError`.

            .. versionadded:: 0.6
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the output format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Examples
        --------
        >>> import apytypes as apy
        >>> import numpy as np
        >>> a = apy.APyFixedArray.from_array(
        ...     np.array(
        ...         [
        ...             [1.0, 2.0, 3.0],
        ...             [4.0, 5.0, 6.0],
        ...         ]
        ...     ),
        ...     int_bits=10,
        ...     frac_bits=0,
        ... )
        >>> a
        APyFixedArray([[1, 2, 3],
                       [4, 5, 6]], int_bits=10, frac_bits=0)

        Returns
        -------
        :class:`APyFixedArray`

        See Also
        --------
        fx
        """

    @staticmethod
    def empty(
        shape: int | tuple[int, ...],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyFixedArray:
        """
        Return a new array of the given shape and format with uninitialized elements.

        The arguments are the same as for :meth:`APyFixedArray.zeros`. Assign each
        element before reading it. Use :meth:`APyFixedArray.zeros` if you need zeros.

        .. versionadded:: 0.6
        """

    @staticmethod
    def zeros(
        shape: int | tuple[int, ...],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyFixedArray:
        """
        Initialize an array with zeros.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        int_bits : :class:`int`, optional
            Number of integer bits.
        frac_bits : :class:`int`, optional
            Number of fractional bits.
        bits : :class:`int`, optional
            Total number of bits.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the array format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFixedArray`
            An array initialized with zeros.
        """

    @staticmethod
    def ones(
        shape: int | tuple[int, ...],
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyFixedArray:
        """
        Initialize an array with ones.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        int_bits : :class:`int`, optional
            Number of integer bits.
        frac_bits : :class:`int`, optional
            Number of fractional bits.
        bits : :class:`int`, optional
            Total number of bits.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the array format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFixedArray`
            An array initialized with ones.
        """

    @staticmethod
    def eye(
        n: int,
        m: int | None = None,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyFixedArray:
        """
        Initialize an array with ones on the diagonal.

        Parameters
        ----------
        n : :class:`int`
            Number of rows.
        m : :class:`int`, optional
            Number of columns.
        int_bits : :class:`int`, optional
            Number of integer bits.
        frac_bits : :class:`int`, optional
            Number of fractional bits.
        bits : :class:`int`, optional
            Total number of bits.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the array format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFixedArray`
            An array with ones on the diagonal.
        """

    @staticmethod
    def identity(
        n: int,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        bits: int | None = None,
        *,
        spec: object | None = None,
    ) -> APyFixedArray:
        """
        Initialize an identity matrix with ones on the diagonal.

        Parameters
        ----------
        n : :class:`int`
            Number of rows (and columns) in *n* x *n* output.
        int_bits : :class:`int`, optional
            Number of integer bits.
        frac_bits : :class:`int`, optional
            Number of fractional bits.
        bits : :class:`int`, optional
            Total number of bits.
        spec : fixed-point scalar or array, optional
            Use its bit-specifiers as the array format. Real and complex types are
            both accepted; only bit-specifiers are used.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFixedArray`
            An identity matrix with ones on the diagonal.
        """

    @staticmethod
    def full(shape: int | tuple[int, ...], fill_value: APyFixed) -> APyFixedArray:
        """
        Initialize an array with the specified value.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        fill_value : :class:`APyFixed`
            Value to fill the array.

        Returns
        -------
        :class:`APyFixedArray`
            An array filled with the specified value.
        """

    @overload
    def __matmul__(self, rhs: APyFixedArray) -> APyFixedArray | APyFixed: ...
    @overload
    def __matmul__(self, rhs: APyCFixedArray) -> APyCFixedArray | APyCFixed:
        """
        Perform matrix multiplication with the right operand.

        .. versionadded:: 0.6
            Support for :class:`APyCFixedArray` as the right operand.
        """

    def __repr__(self) -> str: ...
    def __abs__(self) -> APyFixedArray: ...
    def next_up(self) -> APyFixedArray:
        """
        Return the next representable value of each element in the same format.

        The word length is not increased. Elements at the maximum representable
        value remain unchanged: the operation saturates instead of wrapping.

        .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFixedArray`
        """

    def next_down(self) -> APyFixedArray:
        """
        Return the previous representable value of each element in the same format.

        The word length is not increased. Elements at the minimum representable
        value remain unchanged: the operation saturates instead of wrapping.

        .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFixedArray`
        """

    def __str__(self, base: int = 10) -> str: ...
    def __getitem__(
        self,
        key: int
        | slice
        | types.EllipsisType
        | Annotated[NDArray[numpy.bool_], dict(order="C")]
        | tuple[int | slice | types.EllipsisType, ...],
    ) -> APyFixedArray | APyFixed: ...
    def __setitem__(
        self,
        key: int
        | slice
        | types.EllipsisType
        | Annotated[NDArray[numpy.bool_], dict(order="C")]
        | tuple[int | slice | types.EllipsisType, ...],
        val: APyFixedArray | APyFixed | int | float,
    ) -> None:
        """
        Assign a value to the selected elements.

        .. versionadded:: 0.6
            Direct assignment of Python integers and floats.
        """

    def __len__(self) -> int: ...
    def __iter__(self) -> APyFixedArrayIterator: ...
    def __array__(
        self, dtype: object | None = None, copy: bool | None = None
    ) -> NDArray[numpy.float64]: ...
    @overload
    def __and__(self, arg: APyFixedArray, /) -> APyFixedArray: ...
    @overload
    def __and__(self, arg: APyFixed, /) -> APyFixedArray:
        """
        Return the bitwise AND after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __rand__(self, arg: APyFixed, /) -> APyFixedArray:
        """
        Return the bitwise AND after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    @overload
    def __or__(self, arg: APyFixedArray, /) -> APyFixedArray: ...
    @overload
    def __or__(self, arg: APyFixed, /) -> APyFixedArray:
        """
        Return the bitwise OR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __ror__(self, arg: APyFixed, /) -> APyFixedArray:
        """
        Return the bitwise OR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    @overload
    def __xor__(self, arg: APyFixedArray, /) -> APyFixedArray: ...
    @overload
    def __xor__(self, arg: APyFixed, /) -> APyFixedArray:
        """
        Return the bitwise XOR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __rxor__(self, arg: APyFixed, /) -> APyFixedArray:
        """
        Return the bitwise XOR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def all(
        self,
        axis: int | tuple[int, ...] | None = None,
        out: NDArray[Any] | None = None,
        keepdims: bool = False,
        *,
        where: object = True,
    ) -> bool | NDArray[Any]:
        """
        Test whether all selected elements are nonzero. Empty reductions are true.

        Reduce over one axis, a tuple of axes, or the whole array by default. Use keepdims to retain reduced axes with size one. NumPy handles the optional output array (out) and broadcast mask (where).

        .. versionadded:: 0.6
        """

    def any(
        self,
        axis: int | tuple[int, ...] | None = None,
        out: NDArray[Any] | None = None,
        keepdims: bool = False,
        *,
        where: object = True,
    ) -> bool | NDArray[Any]:
        """
        Test whether any selected element is nonzero. Empty reductions are false.

        Reduce over one axis, a tuple of axes, or the whole array by default. Use keepdims to retain reduced axes with size one. NumPy handles the optional output array (out) and broadcast mask (where).

        .. versionadded:: 0.6
        """

class APyFixedArrayIterator:
    def __iter__(self) -> APyFixedArrayIterator: ...
    def __next__(self) -> APyFixedArray | APyFixed: ...

class APyFloat:
    """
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

        (-1)^{\\texttt{sign}} \\times 2^{\\texttt{exp} - \\texttt{bias}} \\times (1 +
        \\texttt{man} \\times 2^{\\texttt{-man\\_bits}}).

    In general, if the bias is not explicitly given for a format :class:`APyFloat` will
    default to an IEEE-like bias using the formula

    .. math::

        \\texttt{bias} = 2^{\\texttt{exp\\_bits - 1}} - 1.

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

        \\texttt{bias}_3 = \\frac{\\left ( \\left (\\texttt{bias}_1 + 1 \\right ) /
        2^{\\texttt{exp\\_bits}_1} + \\left (\\texttt{bias}_2 + 1 \\right ) /
        2^{\\texttt{exp\\_bits}_2} \\right ) \\times 2^{\\texttt{exp\\_bits}_3}}{2} - 1,

    where :math:`\\texttt{exp\\_bits}_1` and :math:`\\texttt{exp\\_bits}_2` are the bit widths
    of the operands, :math:`\\texttt{bias}_1` and :math:`\\texttt{bias}_2` are the input
    biases, and :math:`\\texttt{exp\\_bits}_3` is the target bit width. Note that this formula
    still results in an IEEE-like bias when the inputs use IEEE-like biases.
    """

    def __init__(
        self,
        sign: int,
        exp: int,
        man: int,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> None:
        """
        Create an :class:`APyFloat` object.

        Parameters
        ----------
        sign : :class:`bool` or int
            The sign of the float. False/0 means positive. True/non-zero means
            negative.
        exp : :class:`int`
            Exponent of the float as stored, i.e., actual value + bias.
        man : :class:`int`
            Mantissa of the float as stored, i.e., without a hidden one.
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloat`
        """

    def copy(self) -> APyFloat:
        """
        Create a copy of the object.

        .. versionadded:: 0.3
        """

    def __copy__(self) -> APyFloat: ...
    def __deepcopy__(self, memo: dict[int, Any]) -> APyFloat: ...
    def __getstate__(
        self,
    ) -> tuple[
        tuple[int, int, int] | tuple[int, int, int, bool], tuple[bool, int, int]
    ]: ...
    def __setstate__(
        self,
        arg: tuple[
            tuple[int, int, int] | tuple[int, int, int, bool], tuple[bool, int, int]
        ],
        /,
    ) -> None: ...
    @overload
    def __eq__(self, arg: APyFloat, /) -> bool: ...
    @overload
    def __eq__(self, arg: int, /) -> bool: ...
    @overload
    def __eq__(self, arg: float, /) -> bool: ...
    @overload
    def __eq__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __ne__(self, arg: APyFloat, /) -> bool: ...
    @overload
    def __ne__(self, arg: int, /) -> bool: ...
    @overload
    def __ne__(self, arg: float, /) -> bool: ...
    @overload
    def __ne__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __lt__(self, arg: APyFloat, /) -> bool: ...
    @overload
    def __lt__(self, arg: int, /) -> bool: ...
    @overload
    def __lt__(self, arg: float, /) -> bool: ...
    @overload
    def __lt__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __gt__(self, arg: APyFloat, /) -> bool: ...
    @overload
    def __gt__(self, arg: int, /) -> bool: ...
    @overload
    def __gt__(self, arg: float, /) -> bool: ...
    @overload
    def __gt__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __le__(self, arg: APyFloat, /) -> bool: ...
    @overload
    def __le__(self, arg: int, /) -> bool: ...
    @overload
    def __le__(self, arg: float, /) -> bool: ...
    @overload
    def __le__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __ge__(self, arg: APyFloat, /) -> bool: ...
    @overload
    def __ge__(self, arg: int, /) -> bool: ...
    @overload
    def __ge__(self, arg: float, /) -> bool: ...
    @overload
    def __ge__(self, arg: APyFixed, /) -> bool: ...
    @overload
    def __add__(self, arg: APyFloat, /) -> APyFloat: ...
    @overload
    def __add__(self, arg: int, /) -> APyFloat: ...
    @overload
    def __add__(self, arg: float, /) -> APyFloat: ...
    @overload
    def __add__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __add__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __sub__(self, arg: APyFloat, /) -> APyFloat: ...
    @overload
    def __sub__(self, arg: int, /) -> APyFloat: ...
    @overload
    def __sub__(self, arg: float, /) -> APyFloat: ...
    @overload
    def __sub__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __sub__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __mul__(self, arg: APyFloat, /) -> APyFloat: ...
    @overload
    def __mul__(self, arg: int, /) -> APyFloat: ...
    @overload
    def __mul__(self, arg: float, /) -> APyFloat: ...
    @overload
    def __mul__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __mul__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: APyFloat, /) -> APyFloat: ...
    @overload
    def __truediv__(self, arg: int, /) -> APyFloat: ...
    @overload
    def __truediv__(self, arg: float, /) -> APyFloat: ...
    @overload
    def __truediv__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __truediv__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    def __neg__(self) -> APyFloat: ...
    def __pos__(self) -> APyFloat: ...
    def __abs__(self) -> APyFloat: ...
    @overload
    def __pow__(self, arg: APyFloat, /) -> APyFloat: ...
    @overload
    def __pow__(self, arg: int, /) -> APyFloat: ...
    def __and__(self, arg: APyFloat, /) -> APyFloat: ...
    def __or__(self, arg: APyFloat, /) -> APyFloat: ...
    def __xor__(self, arg: APyFloat, /) -> APyFloat: ...
    def __invert__(self) -> APyFloat: ...
    @overload
    def __radd__(self, arg: int, /) -> APyFloat: ...
    @overload
    def __radd__(self, arg: float, /) -> APyFloat: ...
    @overload
    def __radd__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __radd__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: int, /) -> APyFloat: ...
    @overload
    def __rsub__(self, arg: float, /) -> APyFloat: ...
    @overload
    def __rsub__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __rsub__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: int, /) -> APyFloat: ...
    @overload
    def __rmul__(self, arg: float, /) -> APyFloat: ...
    @overload
    def __rmul__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __rmul__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: int, /) -> APyFloat: ...
    @overload
    def __rtruediv__(self, arg: float, /) -> APyFloat: ...
    @overload
    def __rtruediv__(self, arg: complex, /) -> APyCFloat: ...
    @overload
    def __rtruediv__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @staticmethod
    def from_float(
        value: object,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloat:
        """
        Create an :class:`APyFloat` object from an :class:`int`, :class:`float`,
        :class:`APyFixed`, or :class:`APyFloat`.

        .. attention::
            It is in all cases better to use :func:`~apytypes.APyFloat.cast` to
            create an :class:`APyFloat` from another :class:`APyFloat`.

        The quantization mode used is :class:`QuantizationMode.TIES_EVEN`.

        Parameters
        ----------
        value : :class:`int`, :class:`float`
            Floating-point value to initialize from.
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy

        `a`, initialized from floating-point values.

        >>> a = apy.APyFloat.from_float(1.35, exp_bits=10, man_bits=15)

        Returns
        -------
        :class:`APyFloat`

        See Also
        --------
        from_bits
        """

    @staticmethod
    def from_number(
        value: object,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloat:
        """
        Alias for :func:`~apytypes.APyFloat.from_float`.

        `spec` accepts any real or complex floating-point scalar or array and copies
        its format fields.

        .. versionadded:: 0.6
            Set ``subnormals=False`` to flush subnormal values to signed zero.
        """

    def __int__(self) -> int:
        """
        Convert to a Python integer, truncating toward zero.

        .. versionadded:: 0.6
        """

    def __trunc__(self) -> int:
        """
        Convert to a Python integer, truncating toward zero.

        .. versionadded:: 0.6
        """

    def __bool__(self) -> bool:
        """
        Return whether the value is nonzero.

        .. versionadded:: 0.6
        """

    def __float__(self) -> float: ...
    @staticmethod
    def from_bits(
        bits: int,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloat:
        """
        Create an :class:`APyFloat` object from a bit-representation.

        Parameters
        ----------
        bits : :class:`int`
            The bit-representation for the float.
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy

        `a`, initialized to -1.5 from a bit pattern.

        >>> a = apy.APyFloat.from_bits(0b1_01111_10, exp_bits=5, man_bits=2)

        Returns
        -------
        :class:`APyFloat`

        See Also
        --------
        to_bits
        from_float
        """

    def to_bits(self) -> int:
        """
        Get the bit-representation of an :class:`APyFloat`.

        Examples
        --------

        >>> import apytypes as apy

        `a`, initialized to -1.5 from a bit pattern.

        >>> a = apy.APyFloat.from_bits(0b1_01111_10, exp_bits=5, man_bits=2)
        >>> a
        APyFloat(sign=1, exp=15, man=2, exp_bits=5, man_bits=2)
        >>> a.to_bits() == 0b1_01111_10
        True

        Returns
        -------
        :class:`int`

        See Also
        --------
        from_bits
        """

    @overload
    def __getitem__(self, index: int) -> int:
        """
        Get a single raw bit from the floating-point bit pattern.

        .. versionadded:: 0.6

        Index ``0`` corresponds to the least-significant exponent bit. Negative
        indices correspond to mantissa bits, where index ``-1`` is the
        most-significant mantissa bit. The sign bit is at index ``exp_bits``.

        Parameters
        ----------
        index : :class:`int`
            Bit index in the floating-point storage domain.

        Returns
        -------
        :class:`int`
            Either ``0`` or ``1``.
        """

    @overload
    def __getitem__(self, index: slice) -> int:
        """
        Get an inclusive HDL-style bit range from the floating-point bit pattern.

        .. versionadded:: 0.6

        The slice syntax is interpreted as ``msb:lsb`` (inclusive), unlike
        regular Python slicing. Open-ended bounds are allowed:

        - ``x[3:]`` returns bits from index ``3`` down to the least-significant bit.
        - ``x[:3]`` returns bits from the sign bit down to and including index ``3``.

        Parameters
        ----------
        index : :class:`slice`
            HDL-style inclusive bit range with ``start >= stop``.

        Returns
        -------
        :class:`int`
            The extracted bit range as an unsigned integer.
        """

    def to_fraction(self) -> object:
        """
        Get the exact rational value of the :class:`APyFloat`.

        .. versionadded:: 0.5

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.fp(0.125, exp_bits=6, man_bits=15)
        >>> a.to_fraction()
        Fraction(1, 8)

        Returns
        -------
        :class:`Fraction`
            A fraction representing the exact value of the floating-point number.
        """

    def as_integer_ratio(self) -> object:
        """
        Get (numerator, denominator)-tuple for the exact rational value of the :class:`APyFloat`.

        .. versionadded:: 0.5

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.fp(0.125, exp_bits=6, man_bits=15)
        >>> a.as_integer_ratio()
        (1, 8)

        Returns
        -------
        :class:`tuple`
            A tuple representing the exact value of the floating-point number as (numerator, denominator).
        """

    def __str__(self) -> str: ...
    def __repr__(self) -> str: ...
    def cast(
        self,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        quantization: QuantizationMode | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloat:
        """
        Change format of the floating-point number.

        This is the primary method for performing quantization when dealing with
        APyTypes floating-point numbers.

        Parameters
        ----------
        exp_bits : :class:`int`, optional
            Number of exponent bits in the result.
        man_bits : :class:`int`, optional
            Number of mantissa bits in the result.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        quantization : :class:`QuantizationMode`, optional.
            Quantization mode to use in this cast. If None, use the global
            quantization mode.
        subnormals : :class:`bool`, optional
            Preserve the current setting if omitted.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloat`
        """

    @property
    def is_zero(self) -> bool:
        """
        True if and only if value is zero.

        Returns
        -------
        :class:`bool`
        """

    @property
    def is_normal(self) -> bool:
        """
        True if and only if value is normal (not zero, subnormal, infinite, or NaN).

        Returns
        -------
        :class:`bool`
        """

    @property
    def is_subnormal(self) -> bool:
        """
        True if and only if value is subnormal.

        Returns
        -------
        :class:`bool`
        """

    @property
    def is_finite(self) -> bool:
        """
        True if and only if value is zero, subnormal, or normal.

        Returns
        -------
        :class:`bool`
        """

    @property
    def is_nan(self) -> bool:
        """
        True if and only if value is NaN.

        Returns
        -------
        :class:`bool`
        """

    @property
    def is_inf(self) -> bool:
        """
        True if and only if value is infinite.

        Returns
        -------
        :class:`bool`
        """

    def is_identical(self, other: object, ignore_zero_sign: bool = False) -> bool:
        """
        Test if two :py:class:`APyFloat` objects are identical.

        Two :py:class:`APyFloat` objects are considered identical if, and only if,
        they have the same sign, exponent, mantissa, and format.

        Parameters
        ----------
        other : :class:`APyFloat`
            The floating-point object to test identicality against.

        ignore_zero_sign : :class:`bool`, default: :code:`False`
            If :code:`True`, plus and minus zero are considered identical. If
            :code:`False`, plus and minus zero are considered non-identical.

        Returns
        -------
        :class:`bool`
        """

    @property
    def sign(self) -> bool:
        """
        Sign bit.

        See Also
        --------
        true_sign

        Returns
        -------
        :class:`bool`
        """

    @property
    def true_sign(self) -> int:
        """
        Sign value.

        See Also
        --------
        sign

        Returns
        -------
        :class:`int`
        """

    @property
    def man(self) -> int:
        """
        Mantissa bits.

        These are without a possible hidden one.

        See Also
        --------
        true_man

        Returns
        -------
        :class:`int`
        """

    @property
    def true_man(self) -> int:
        """
        Mantissa value.

        These are with a possible hidden one.

        See Also
        --------
        man

        Returns
        -------
        :class:`int`
        """

    @property
    def exp(self) -> int:
        """
        Exponent bits with bias.

        See Also
        --------
        true_exp

        Returns
        -------
        :class:`int`
        """

    @property
    def true_exp(self) -> int:
        """
        Exponent value.

        The bias value is subtracted and exponent adjusted in case of
        a subnormal number.

        See Also
        --------
        exp

        Returns
        -------
        :class:`int`
        """

    @property
    def subnormals(self) -> bool:
        """Whether the format supports subnormal numbers."""

    @property
    def bias(self) -> int:
        """
        Exponent bias.

        Returns
        -------
        :class:`int`
        """

    @property
    def man_bits(self) -> int:
        """
        Number of mantissa bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def exp_bits(self) -> int:
        """
        Number of exponent bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def bits(self) -> int:
        """
        Total number of bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def real(self) -> APyFloat:
        """
        Real part.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyFloat`
        """

    @property
    def imag(self) -> APyFloat:
        """
        Imaginary part.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyFloat`
        """

    def cast_to_double(self, quantization: QuantizationMode | None = None) -> APyFloat:
        """
        Cast to IEEE 754 binary64 (double-precision) format.

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=11, man_bits=52)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.
        """

    def cast_to_single(self, quantization: QuantizationMode | None = None) -> APyFloat:
        """
        Cast to IEEE 754 binary32 (single-precision) format.

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=8, man_bits=23)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.
        """

    def cast_to_half(self, quantization: QuantizationMode | None = None) -> APyFloat:
        """
        Cast to IEEE 754 binary16 (half-precision) format.

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=5, man_bits=10)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.
        """

    def cast_to_bfloat16(
        self, quantization: QuantizationMode | None = None
    ) -> APyFloat:
        """
        Cast to bfloat16 format.

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=8, man_bits=7)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.
        """

    def next_up(self) -> APyFloat:
        """
        Get the next larger number.

        That means the smallest floating-point number in the same format
        that compares greater.

        See Also
        --------
        next_down

        Returns
        -------
        :class:`APyFloat`
        """

    def next_down(self) -> APyFloat:
        """
        Get the next smaller number.

        That means the largest floating-point number in the same format that
        compares less.

        See Also
        --------
        next_up

        Returns
        -------
        :class:`APyFloat`
        """

    @staticmethod
    def zero(
        exp_bits: int,
        man_bits: int,
        bias: int | None = None,
        *,
        subnormals: bool = True,
    ) -> APyFloat:
        """
        Create an :class:`APyFloat` object that is initialized to positive zero.

        .. versionadded:: 0.4

        Parameters
        ----------
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            Whether the format supports subnormal numbers. Defaults to true.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy

        `a`, initialized to positive zero.

        >>> a = apy.APyFloat.zero(exp_bits=10, man_bits=15)

        Returns
        -------
        :class:`APyFloat`

        See Also
        --------
        inf
        nan
        """

    @staticmethod
    def inf(
        exp_bits: int,
        man_bits: int,
        bias: int | None = None,
        *,
        subnormals: bool = True,
    ) -> APyFloat:
        """
        Create an :class:`APyFloat` object that is initialized to positive infinity.

        .. versionadded:: 0.3.1

        Parameters
        ----------
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            Whether the format supports subnormal numbers. Defaults to true.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy

        `a`, initialized to positive infinity.

        >>> a = apy.APyFloat.inf(exp_bits=10, man_bits=15)

        Returns
        -------
        :class:`APyFloat`

        See Also
        --------
        zero
        nan
        """

    @staticmethod
    def nan(
        exp_bits: int,
        man_bits: int,
        bias: int | None = None,
        *,
        subnormals: bool = True,
    ) -> APyFloat:
        """
        Create an :class:`APyFloat` object that is initialized to NaN.

        .. versionadded:: 0.3.1

        Parameters
        ----------
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            Whether the format supports subnormal numbers. Defaults to true.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy

        `a`, initialized to NaN.

        >>> a = apy.APyFloat.nan(exp_bits=10, man_bits=15)

        Returns
        -------
        :class:`APyFloat`

        See Also
        --------
        zero
        inf
        """

class APyFloatArray:
    """
    Class for multidimensional arrays with configurable floating-point formats.

    :class:`APyFloatArray` is a class for multidimensional arrays with configurable
    floating-point formats. The interface is much like the one of NumPy, and direct plotting
    is supported by most functions in Matplotlib. :class:`APyFloatArray` should always be
    preferred, if possible, when working with arrays as it allows for better performance,
    and integration with other features of APyTypes.

    For information about the workings of floating-point numbers, see its scalar
    equivalent :class:`APyFloat`.
    """

    def __init__(
        self,
        signs: Iterable[Any],
        exps: Iterable[Any],
        mans: Iterable[Any],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> None:
        """
        Create an :class:`APyFloatArray` object.

        Parameters
        ----------
        signs : :class:`~collections.abc.Iterable` of :class:`bool` or :class:`int`
            The sign of the float. False/0 means positive. True/non-zero means
            negative.
        exps : :class:`~collections.abc.Iterable` of :class:`int`
            Exponents of the floats as stored, i.e., actual value + bias.
        mans : :class:`~collections.abc.Iterable` of :class:`int`
            Mantissas of the floats as stored, i.e., without a hidden one.
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloatArray`
        """

    def copy(self) -> APyFloatArray:
        """
        Create a copy of the object.

        .. versionadded:: 0.3
        """

    def __copy__(self) -> APyFloatArray: ...
    def __deepcopy__(self, memo: dict[int, Any]) -> APyFloatArray: ...
    def __getstate__(
        self,
    ) -> tuple[
        tuple[int, int, int] | tuple[int, int, int, bool],
        list[int],
        list[tuple[bool, int, int]],
    ]: ...
    def __setstate__(
        self,
        arg: tuple[
            tuple[int, int, int] | tuple[int, int, int, bool],
            Sequence[int],
            Sequence[tuple[bool, int, int]],
        ],
        /,
    ) -> None: ...
    @overload
    def __add__(self, arg: APyFloatArray, /) -> APyFloatArray: ...
    @overload
    def __add__(self, arg: int, /) -> APyFloatArray: ...
    @overload
    def __add__(self, arg: float, /) -> APyFloatArray: ...
    @overload
    def __add__(self, arg: APyFloat, /) -> APyFloatArray: ...
    @overload
    def __add__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __add__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __add__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __sub__(self, arg: APyFloatArray, /) -> APyFloatArray: ...
    @overload
    def __sub__(self, arg: int, /) -> APyFloatArray: ...
    @overload
    def __sub__(self, arg: float, /) -> APyFloatArray: ...
    @overload
    def __sub__(self, arg: APyFloat, /) -> APyFloatArray: ...
    @overload
    def __sub__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __sub__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __sub__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __mul__(self, arg: APyFloatArray, /) -> APyFloatArray: ...
    @overload
    def __mul__(self, arg: int, /) -> APyFloatArray: ...
    @overload
    def __mul__(self, arg: float, /) -> APyFloatArray: ...
    @overload
    def __mul__(self, arg: APyFloat, /) -> APyFloatArray: ...
    @overload
    def __mul__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __mul__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __mul__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: APyFloatArray, /) -> APyFloatArray: ...
    @overload
    def __truediv__(self, arg: int, /) -> APyFloatArray: ...
    @overload
    def __truediv__(self, arg: float, /) -> APyFloatArray: ...
    @overload
    def __truediv__(self, arg: APyFloat, /) -> APyFloatArray: ...
    @overload
    def __truediv__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __truediv__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    def __neg__(self) -> APyFloatArray: ...
    def __pos__(self) -> APyFloatArray: ...
    @overload
    def __eq__(self, arg: APyFloatArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __eq__(self, arg: APyFloat, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyFloatArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ne__(self, arg: APyFloat, /) -> NDArray[numpy.bool]: ...
    @overload
    def __lt__(self, arg: APyFloatArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __lt__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __lt__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __lt__(self, arg: APyFloat, /) -> NDArray[numpy.bool]: ...
    @overload
    def __gt__(self, arg: APyFloatArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __gt__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __gt__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __gt__(self, arg: APyFloat, /) -> NDArray[numpy.bool]: ...
    @overload
    def __le__(self, arg: APyFloatArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __le__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __le__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __le__(self, arg: APyFloat, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ge__(self, arg: APyFloatArray, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ge__(self, arg: int, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ge__(self, arg: float, /) -> NDArray[numpy.bool]: ...
    @overload
    def __ge__(self, arg: APyFloat, /) -> NDArray[numpy.bool]: ...
    def __abs__(self) -> APyFloatArray: ...
    def next_up(self) -> APyFloatArray:
        """
        Return the next larger representable value for each element.

        .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloatArray`
        """

    def next_down(self) -> APyFloatArray:
        """
        Return the next smaller representable value for each element.

        .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloatArray`
        """

    @overload
    def __radd__(self, arg: int, /) -> APyFloatArray: ...
    @overload
    def __radd__(self, arg: float, /) -> APyFloatArray: ...
    @overload
    def __radd__(self, arg: APyFloat, /) -> APyFloatArray: ...
    @overload
    def __radd__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __radd__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __radd__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: int, /) -> APyFloatArray: ...
    @overload
    def __rsub__(self, arg: float, /) -> APyFloatArray: ...
    @overload
    def __rsub__(self, arg: APyFloat, /) -> APyFloatArray: ...
    @overload
    def __rsub__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __rsub__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: int, /) -> APyFloatArray: ...
    @overload
    def __rmul__(self, arg: float, /) -> APyFloatArray: ...
    @overload
    def __rmul__(self, arg: APyFloat, /) -> APyFloatArray: ...
    @overload
    def __rmul__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __rmul__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: int, /) -> APyFloatArray: ...
    @overload
    def __rtruediv__(self, arg: float, /) -> APyFloatArray: ...
    @overload
    def __rtruediv__(self, arg: APyFloat, /) -> APyFloatArray: ...
    @overload
    def __rtruediv__(self, arg: APyCFloat, /) -> APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: complex, /) -> APyCFloatArray: ...
    @overload
    def __rtruediv__(self, arg: NDArray, /) -> APyFloatArray | APyCFloatArray: ...
    def __invert__(self) -> APyFloatArray: ...
    @property
    def exp_bits(self) -> int:
        """
        Number of exponent bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def man_bits(self) -> int:
        """
        Number of mantissa bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def bits(self) -> int:
        """
        Total number of bits.

        Returns
        -------
        :class:`int`
        """

    @property
    def subnormals(self) -> bool:
        """Whether the format supports subnormal numbers."""

    @property
    def bias(self) -> int:
        """
        Exponent bias.

        Returns
        -------
        :class:`int`
        """

    @property
    def shape(self) -> tuple[int, ...]:
        """
        The shape of the array.

        Returns
        -------
        :class:`tuple` of :class:`int`
        """

    @property
    def ndim(self) -> int:
        """
        Number of dimensions in the array.

        Returns
        -------
        :class:`int`
        """

    @property
    def T(self) -> APyFloatArray:
        """
        The transposition of the array.

        Equivalent to calling :func:`transpose`.

        Returns
        -------
        :class:`APyFloatArray`
        """

    @property
    def real(self) -> APyFloatArray:
        """
        Real part.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyFloatArray`
        """

    @property
    def imag(self) -> APyFloatArray:
        """
        Imaginary part.

        .. versionadded:: 0.5

        Returns
        -------
        :class:`APyFloatArray`
        """

    def to_numpy(
        self, dtype: object | None = None, copy: bool | None = None
    ) -> NDArray[numpy.float64]:
        """
        Return array as a :class:`numpy.ndarray` of :class:`numpy.float64`.

        The returned array has the same `shape` and values as `self`. This
        method rounds away from infinity on ties.

        Parameters
        ----------
        dtype : :py:class:`numpy.dtype`
            The desired data type of the output array. This parameter is currently ignored.
        copy : :class:`bool`
            Whether to copy the data or not. Must be :code:`True` or :code:`None`.

        Returns
        -------
        :class:`numpy.ndarray`
        """

    def to_bits(
        self, numpy: bool = False
    ) -> (
        list
        | NDArray[numpy.uint64]
        | NDArray[numpy.uint32]
        | NDArray[numpy.uint16]
        | NDArray[numpy.uint8]
    ):
        """
        Return the underlying bit representations.

        Parameters
        ----------
        numpy : :class:`bool`, default: :code:`False`
            If :code:`True`, return the bit representations in a :class:`numpy.ndarray`.
            If :code:`False`, return the bit representations in a :class:`list`.

        Raises
        ------
        :class:`ValueError`
            If *numpy* is :code:`True` and the total number of bits is more than 64.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.fp([1.0, 0.25, -1.5], exp_bits=5, man_bits=5)
        >>> a.to_bits()
        [480, 416, 1520]
        >>> a.to_bits(numpy=True)
        array([ 480,  416, 1520], dtype=uint16)

        Returns
        -------
        :class:`list` of :class:`int` or :class:`numpy.ndarray`
        """

    def reshape(self, new_shape: int | tuple[int, ...]) -> APyFloatArray:
        """
        Reshape the APyFloatArray to the specified shape without changing its data.

        Parameters
        ----------
        new_shape : :class:`tuple` of :class:`int`
            The new shape should be compatible with the original shape. If a
            dimension is -1, its value will be inferred from the length of the array
            and remaining dimensions. Only one dimension can be -1.

        Raises
        ------
        :class:`ValueError`
            If negative dimensions less than -1 are provided, if the total size of
            the new array is not unchanged and divisible by the known dimensions, or
            if the total number of elements does not match the original array.

        Examples
        --------

        >>> import apytypes as apy
        >>> arr = apy.fp([1, 2, -3, -4], exp_bits=8, man_bits=23)
        >>> print(arr)
        [ 1,  2, -3, -4]
        >>> print(arr.reshape((2, 2)))
        [[ 1,  2],
         [-3, -4]]
        >>> print(arr.reshape((4, 1)))
        [[ 1],
         [ 2],
         [-3],
         [-4]]

        Returns
        -------
        :class:`APyFloatArray`
        """

    def flatten(self) -> APyFloatArray:
        """
        Return a copy of the array collapsed into one dimension.

        Examples
        --------
        >>> import apytypes as apy
        >>> arr = apy.fp([[1, 2], [-3, -4]], exp_bits=8, man_bits=23)
        >>> print(arr)
        [[ 1,  2],
         [-3, -4]]
        >>> print(arr.flatten())
        [ 1,  2, -3, -4]

        Returns
        -------
        :class:`APyFloatArray`
        """

    def ravel(self) -> APyFloatArray:
        """
        Return a copy of the array collapsed into one dimension. Same as flatten
        with current memory-copy model.

        Examples
        --------
        >>> import apytypes as apy
        >>> arr = apy.fp([[1, 2], [-3, -4]], exp_bits=8, man_bits=23)
        >>> print(arr)
        [[ 1,  2],
         [-3, -4]]
        >>> print(arr.ravel())
        [ 1,  2, -3, -4]

        Returns
        -------
        :class:`APyFloatArray`
        """

    @staticmethod
    def from_float(
        number_sequence: Iterable[Any],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloatArray:
        """
        Create an :class:`APyFloatArray` from iterable sequence of numbers.

        Parameters
        ----------
        number_sequence : :class:`~collections.abc.Iterable` of numbers
            Floating point values to initialize from. The tensor shape will be taken
            from the sequence shape.
        exp_bits : :class:`int`
            Number of exponent bits in the created floating-point tensor.
        man_bits : :class:`int`
            Number of mantissa bits in the created floating-point tensor.
        bias : :class:`int`, optional
            Bias in the created floating-point tensor. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyFloatArray.from_float(
        ...     [1.0, 1.25, 1.49], exp_bits=10, man_bits=15
        ... )
        >>> a
        APyFloatArray(
            [    0,     0,     0],
            [  511,   511,   511],
            [    0,  8192, 16056],
            exp_bits=10,
            man_bits=15
        )
        >>> print(a)
        [             1,           1.25, 1.489990234375]

        >>> b = apy.APyFloatArray.from_float(
        ...     [
        ...         [1.0, 2.0, 3.0],
        ...         [4.0, 5.0, 6.0],
        ...     ],
        ...     exp_bits=5,
        ...     man_bits=2,
        ... )
        >>> b
        APyFloatArray(
            [[ 0,  0,  0],
             [ 0,  0,  0]],
        <BLANKLINE>
            [[15, 16, 16],
             [17, 17, 17]],
        <BLANKLINE>
            [[ 0,  0,  2],
             [ 0,  1,  2]],
            exp_bits=5,
            man_bits=2
        )
        >>> print(b)
        [[1, 2, 3],
         [4, 5, 6]]

        Returns
        -------
        :class:`APyFloatArray`

        See Also
        --------
        fp
        from_array
        """

    @staticmethod
    def from_array(
        ndarray: Annotated[NDArray, dict(order="C")],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloatArray:
        """
        Create an :class:`APyFloatArray` from an ndarray.

        NumPy inputs include :class:`numpy.float16` and arrays with the
        :code:`ml_dtypes.bfloat16` dtype.

        Parameters
        ----------
        ndarray : ndarray
            Values to initialize from. The tensor shape will be taken from the
            ndarray shape.
        exp_bits : :class:`int`
            Number of exponent bits in the created floating-point tensor.
        man_bits : :class:`int`
            Number of mantissa bits in the created floating-point tensor.
        bias : :class:`int`, optional
            Bias in the created floating-point tensor. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy
        >>> import numpy as np
        >>> a = apy.APyFloatArray.from_array(
        ...     np.array(
        ...         [
        ...             [1.0, 2.0, 3.0],
        ...             [4.0, 5.0, 6.0],
        ...         ]
        ...     ),
        ...     man_bits=10,
        ...     exp_bits=10,
        ... )
        >>> print(a)
        [[1, 2, 3],
         [4, 5, 6]]
        >>> a
        APyFloatArray(
            [[  0,   0,   0],
             [  0,   0,   0]],
        <BLANKLINE>
            [[511, 512, 512],
             [513, 513, 513]],
        <BLANKLINE>
            [[  0,   0, 512],
             [  0, 256, 512]],
            exp_bits=10,
            man_bits=10
        )

        Returns
        -------
        :class:`APyFloatArray`

        See Also
        --------
        fp
        from_float
        """

    @staticmethod
    def from_bits(
        bits: Iterable,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloatArray:
        """
        Create an :class:`APyFloatArray` object from bit-representations.

        Parameters
        ----------
        bits : :class:`int`
            The bit-representations.
        exp_bits : :class:`int`
            Number of exponent bits in the created floating-point tensor
        man_bits : :class:`int`
            Number of mantissa bits in the created floating-point tensor
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.APyFloatArray.from_bits(
        ...     [[60, 61], [80, 82]], exp_bits=5, man_bits=2
        ... )
        >>> a
        APyFloatArray(
            [[ 0,  0],
             [ 0,  0]],
        <BLANKLINE>
            [[15, 15],
             [20, 20]],
        <BLANKLINE>
            [[ 0,  1],
             [ 0,  2]],
            exp_bits=5,
            man_bits=2
        )
        >>> print(a)
        [[   1, 1.25],
         [  32,   48]]

        Returns
        -------
        :class:`APyFloatArray`
        """

    @staticmethod
    def empty(
        shape: int | tuple[int, ...],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloatArray:
        """
        Return a new array of the given shape and format with uninitialized elements.

        The arguments are the same as for :meth:`APyFloatArray.zeros`. Assign each
        element before reading it. Use :meth:`APyFloatArray.zeros` if you need zeros.

        .. versionadded:: 0.6
            Set ``subnormals=False`` to flush subnormal values to signed zero.
        """

    @staticmethod
    def zeros(
        shape: int | tuple[int, ...],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloatArray:
        """
        Initialize an array with zeros.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloatArray`
            An array filled with zeros.
        """

    @staticmethod
    def ones(
        shape: int | tuple[int, ...],
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloatArray:
        """
        Initialize an array with ones.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloatArray`
            An array filled with ones.
        """

    @staticmethod
    def eye(
        n: int,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        m: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloatArray:
        """
        Initialize an array with ones on the diagonal.

        Parameters
        ----------
        n : :class:`int`
            Number of rows (and columns) in the n x n output.
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        m : :class:`int`, optional
            Number of columns. Default is None, which results in an n x n output.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloatArray`
            An array with the specified value on the diagonal.
        """

    @staticmethod
    def identity(
        n: int,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloatArray:
        """
        Initialize an identity matrix with ones on the diagonal.

        Parameters
        ----------
        n : :class:`int`
            Number of rows (and columns) in the n x n output.
        exp_bits : :class:`int`
            Number of exponent bits.
        man_bits : :class:`int`
            Number of mantissa bits.
        bias : :class:`int`, optional
            Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        subnormals : :class:`bool`, optional
            If false, flush subnormal values to signed zero. Defaults to true.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloatArray`
            An identity matrix with ones on the diagonal.
        """

    @staticmethod
    def full(shape: int | tuple[int, ...], fill_value: APyFloat) -> APyFloatArray:
        """
        Initialize an array filled with the specified value.

        Parameters
        ----------
        shape : :class:`tuple`
            Shape of the array.
        fill_value : APyFloat
            Value to fill the array.

        Returns
        -------
        :class:`APyFloatArray`
            An array filled with the specified value.
        """

    def __matmul__(self, rhs: APyFloatArray) -> APyFloatArray | APyFloat: ...
    def __repr__(self) -> str: ...
    def __len__(self) -> int: ...
    def __str__(self, base: int = 10) -> str: ...
    def is_identical(self, other: object, ignore_zero_sign: bool = False) -> bool:
        """
        Test if two :class:`APyFloatArray` objects are identical.

        Two :class:`APyFloatArray` objects are considered identical if, and only if

        - They represent exactly the same tensor shape
        - They store the exact same floating-point values in all tensor elements
        - They have the exact same bit format (`exp_bits`, `man_bits`, `bias`, and
            `subnormals`)

        Parameters
        ----------
        other : :class:`APyFloatArray`
            The other array to compare against.

        ignore_zero_sign : :class:`bool`, default: :code:`False`
            If :code:`True`, plus and minus zero are considered identical. If
            :code:`False`, plus and minus zero are considered non-identical.

        Returns
        -------
        :class:`bool`
        """

    def swapaxes(self, axis1: int, axis2: int) -> APyFloatArray:
        """
        Interchange two axes of an array.

        Parameters
        ----------
        axis1 : :class:`int`
            First axis.
        axis2 : :class:`int`
            Second axis.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.fp([[1, 2, 3]], exp_bits=5, man_bits=2)
        >>> print(a)
        [[1, 2, 3]]
        >>> print(a.swapaxes(0, 1))
        [[1],
         [2],
         [3]]

        >>> b = apy.fp([[[0, 1], [2, 3]], [[4, 5], [6, 7]]], exp_bits=5, man_bits=5)
        >>> print(b)
        [[[0, 1],
          [2, 3]],
        <BLANKLINE>
         [[4, 5],
          [6, 7]]]
        >>> print(b.swapaxes(0, 2))
        [[[0, 4],
          [2, 6]],
        <BLANKLINE>
         [[1, 5],
          [3, 7]]]

        Returns
        -------
        a_swapped : :class:`APyFloatArray`
            Copy of `a` with axes swapped
        """

    def transpose(self, axes: tuple[int, ...] | None = None) -> APyFloatArray:
        """
        Return copy of array with axes transposed.

        For a 1-D array, this return the same array.
        For a 2-D array, this is the standard matrix transpose.
        For an n-D array, if axes are given, their order indicates how the
        axes are permuted (see Examples). If axes are not provided, then
        ``a.transpose(a).shape == a.shape[::-1]``.

        Parameters
        ----------
        axes : :class:`tuple` of :class:`int`, optional
            If specified, it must be a tuple or list which contains a permutation
            of [0,1,...,N-1] where N is the number of axes of `a`. The `i`'th axis
            of the returned array will correspond to the axis numbered ``axes[i]``
            of the input. If not specified, defaults to ``range(a.ndim)[::-1]``,
            which reverses the order of the axes.

        Examples
        --------
        >>> import apytypes as apy
        >>> a = apy.fp([[1, 2, 3], [-4, -5, -6]], exp_bits=5, man_bits=2)
        >>> print(a)
        [[ 1,  2,  3],
         [-4, -5, -6]]
        >>> print(a.transpose())
        [[ 1, -4],
         [ 2, -5],
         [ 3, -6]]

        >>> b = apy.fp([1.0] * 6, exp_bits=5, man_bits=2).reshape((1, 2, 3))
        >>> b.shape
        (1, 2, 3)
        >>> b.transpose((1, 0, 2)).shape
        (2, 1, 3)
        >>> b.transpose((-2, -3, -1)).shape
        (2, 1, 3)

        Returns
        -------
        :class:`APyFloatArray`
            `a` with its axes permuted.
        """

    def broadcast_to(self, shape: int | tuple[int, ...]) -> APyFloatArray:
        """
        Broadcast array to new shape.

        .. versionadded:: 0.2

        Parameters
        ----------
        shape : :class:`tuple` of :class:`int` or :class:`int`
            The shape to broadcast to. A single integer ``i`` is interpreted as
            ``(i,)``.

        Returns
        -------
        :class:`APyFloatArray`
        """

    @overload
    def convolve(
        self, other: APyFloatArray, mode: ConvolutionMode = ConvolutionMode.FULL
    ) -> APyFloatArray:
        """
        Return the discrete linear convolution with another one-dimensional array.

        Requires that ``ndim = 1`` for both `self` and `other`.

        Parameters
        ----------
        other : :class:`APyFloatArray`
            The one-dimensional array of length :code:`N` to convolve with.

        mode : :class:`ConvolutionMode` or {'full', 'same', 'valid'}, default: :class:`~ConvolutionMode.FULL`
            :class:`~ConvolutionMode.FULL`, 'full':
                Return the full convolution for each point of overlap. The
                resulting single-dimensional shape will have length :code:`N + M -
                1`. Boundary effects occurs for points where the `a` and `v` do not
                overlap completely.
            :class:`~ConvolutionMode.SAME`, 'same':
                Return a convolution of length :code:`max(M, N)`. Boundary effects
                still occur around the edges of the result.
            :class:`~ConvolutionMode.VALID`, 'valid':
                Return the convolution for each point of full overlap. The
                resulting single-dimensional shape will have length :code:`max(M, N)
                - min(M, N) + 1`

        Returns
        -------
        convolved : :class:`APyFloatArray`
            The convolved array.
        """

    @overload
    def convolve(
        self, other: APyFloatArray, mode: Literal["full", "same", "valid"] = "full"
    ) -> APyFloatArray: ...
    def squeeze(self, axis: int | tuple[int, ...] | None = None) -> APyFloatArray:
        """
        Remove axes of size one at the specified axis/axes.

        If no axis is given, remove all dimensions with size one.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis/axes to squeeze, a given axis with a size other than one will
            result in an error. No given axes  will be remove all dimensions of size
            1.

        Returns
        -------
        :class:`APyFloatArray`

        Raises
        ------
        :class:`ValueError`
            If given an axis of a size other than one, a ValueError will be thrown.
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def sum(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFloatArray | APyFloat:
        """
        Return the sum of the elements along specified axis/axes.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis/axes to summate across. Will summate the whole array if no int
            or tuple is specified.

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.fp([1, 2, 3, 4, 5, 6], exp_bits=10, man_bits=10)
        >>> a
        APyFloatArray(
            [  0,   0,   0,   0,   0,   0],
            [511, 512, 512, 513, 513, 513],
            [  0,   0, 512,   0, 256, 512],
            exp_bits=10,
            man_bits=10
        )
        >>> a.sum()
        APyFloat(sign=0, exp=515, man=320, exp_bits=10, man_bits=10)
        >>> print(a)
        [1, 2, 3, 4, 5, 6]
        >>> print(a.sum())
        21

        Returns
        -------
        :class:`APyFloatArray` or :class:`APyFloat`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def cumsum(self, axis: int | None = None) -> APyFloatArray:
        """
        Return the cumulative sum of the elements along a given axis.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to summate across. If not given an axis it will return the
            cumulative sum of the flattened array.

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.fp([[1, 2, 3], [4, 5, 6]], exp_bits=10, man_bits=10)
        >>> print(a)
        [[1, 2, 3],
         [4, 5, 6]]
        >>> print(a.cumsum())
        [ 1,  3,  6, 10, 15, 21]
        >>> print(a.cumsum(0))
        [[1, 2, 3],
         [5, 7, 9]]
        >>> print(a.cumsum(1))
        [[ 1,  3,  6],
         [ 4,  9, 15]]

        Returns
        -------
        :class:`APyFloatArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nansum(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFloatArray | APyFloat:
        """
        Return the sum of the elements along specified axis/axes treating NaN as 0.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis/axes to summate across. Will summate the whole array if no int
            or tuple is specified.

        Examples
        --------

        >>> import apytypes as apy
        >>> nan = float("nan")
        >>> a = apy.fp([1, 2, 3, 4, 5, nan], exp_bits=10, man_bits=10)
        >>> print(a)
        [  1,   2,   3,   4,   5, nan]
        >>> print(a.sum())
        nan
        >>> print(a.nansum())
        15

        Returns
        -------
        :class:`APyFloatArray` or :class:`APyFloat`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nancumsum(self, axis: int | None = None) -> APyFloatArray:
        """
        Return cumulative sum of elements along a given axis treating NaN as 0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to summate across. If not given an axis it will return the
            cumulative sum of the flattened array.

        Examples
        --------

        >>> import apytypes as apy
        >>> nan = float("nan")
        >>> a = apy.fp([[1, 2, 3], [4, 5, nan]], exp_bits=10, man_bits=10)
        >>> print(a)
        [[  1,   2,   3],
         [  4,   5, nan]]
        >>> print(a.cumsum())
        [  1,   3,   6,  10,  15, nan]
        >>> print(a.nancumsum())
        [ 1,  3,  6, 10, 15, 15]

        >>> print(a.cumsum(0))
        [[  1,   2,   3],
         [  5,   7, nan]]
        >>> print(a.nancumsum(0))
        [[1, 2, 3],
         [5, 7, 3]]

        >>> print(a.cumsum(1))
        [[  1,   3,   6],
         [  4,   9, nan]]
        >>> print(a.nancumsum(1))
        [[1, 3, 6],
         [4, 9, 9]]

        Returns
        -------
        :class:`APyFloatArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def prod(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFloatArray | APyFloat:
        """
        Return product of elements along specified axis/axes.

        Parameters
        ----------
        axis : :class:`tuple`, int, optional
            The axis/axes to calculate the product across. If not given an axis it
            will return the product of the flattened array.

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.fp([1, 2, 3, 4, 5, 6], exp_bits=10, man_bits=10)
        >>> a
        APyFloatArray(
            [  0,   0,   0,   0,   0,   0],
            [511, 512, 512, 513, 513, 513],
            [  0,   0, 512,   0, 256, 512],
            exp_bits=10,
            man_bits=10
        )
        >>> a.prod()
        APyFloat(sign=0, exp=520, man=416, exp_bits=10, man_bits=10)
        >>> print(a)
        [1, 2, 3, 4, 5, 6]
        >>> print(a.prod())
        720

        Returns
        -------
        :class:`APyFloatArray` or :class:`APyFloat`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def cumprod(self, axis: int | None = None) -> APyFloatArray:
        """
        Return cumulative product of elements along a given axes.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axes to calculate the product across. If not given an axis it will
            return the cumulative product of the flattened array.

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.fp([[1, 2, 3], [4, 5, 6]], exp_bits=10, man_bits=10)
        >>> print(a)
        [[1, 2, 3],
         [4, 5, 6]]
        >>> print(a.cumprod())
        [  1,   2,   6,  24, 120, 720]
        >>> print(a.cumprod(0))
        [[ 1,  2,  3],
         [ 4, 10, 18]]
        >>> print(a.cumprod(1))
        [[  1,   2,   6],
         [  4,  20, 120]]

        Returns
        -------
        :class:`APyFloatArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nanprod(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFloatArray | APyFloat:
        """
        Return product of the elements along a given axis treating NaN as 0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to calculate the product across. If not given an axis it will
            return the product of the flattened array.

        Returns
        -------
        :class:`APyFloatArray` or :class:`APyFloat`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nancumprod(self, axis: int | None = None) -> APyFloatArray:
        """
        Return cumulative product of elements along a given axis treating NaN as 0.

        Parameters
        ----------
        axis : :class:`int`, optional
            The axis to calculate the product across. If not given an axis it will
            return the cumulative product of the flattened array.

        Returns
        -------
        :class:`APyFloatArray`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def max(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFloatArray | APyFloat:
        """
        Return maximum value of array or along an axis.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis to get the maximum along.

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.fp([[1, 2, 3], [4, 5, 6]], exp_bits=10, man_bits=10)
        >>> print(a)
        [[1, 2, 3],
         [4, 5, 6]]
        >>> print(a.max())
        6
        >>> print(a.max(0))
        [4, 5, 6]
        >>> print(a.max(1))
        [3, 6]

        Returns
        -------
        :class:`APyFloatArray` or :class:`APyFloat`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def min(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFloatArray | APyFloat:
        """
        Return maximum value of array or along an axis.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis to get the minimum along.

        Examples
        --------

        >>> import apytypes as apy
        >>> a = apy.fp([[1, 2, 3], [4, 5, 6]], exp_bits=10, man_bits=10)
        >>> print(a)
        [[1, 2, 3],
         [4, 5, 6]]

        >>> print(a.min())
        1

        >>> print(a.min(0))
        [1, 2, 3]

        >>> print(a.min(1))
        [1, 4]

        Returns
        -------
        :class:`APyFloatArray` or :class:`APyFloat`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nanmax(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFloatArray | APyFloat:
        """
        Return maximum value of array or along an axis ignoring NaN.

        Issues a warning when encountering an all-nan slice or axis.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis to get the maximum along.

        Returns
        -------
        :class:`APyFloatArray` or :class:`APyFloat`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def nanmin(
        self, axis: int | tuple[int, ...] | None = None
    ) -> APyFloatArray | APyFloat:
        """
        Return minimum value of array or along an axis ignoring NaN.

        Issues a warning when encountering an all-nan slice or axis.

        Parameters
        ----------
        axis : :class:`tuple` of :class:`int` or :class:`int`, optional
            The axis to get the minimum along.

        Returns
        -------
        :class:`APyFloatArray` or :class:`APyFloat`

        Raises
        ------
        :class:`IndexError`
            If a specified axis is outside of the existing number of dimensions for
            the array.
        """

    def __getitem__(
        self,
        key: int
        | slice
        | types.EllipsisType
        | Annotated[NDArray[numpy.bool_], dict(order="C")]
        | tuple[int | slice | types.EllipsisType, ...],
    ) -> APyFloatArray | APyFloat: ...
    def __setitem__(
        self,
        key: int
        | slice
        | types.EllipsisType
        | Annotated[NDArray[numpy.bool_], dict(order="C")]
        | tuple[int | slice | types.EllipsisType, ...],
        val: APyFloatArray | APyFloat | int | float,
    ) -> None:
        """
        Assign a value to the selected elements.

        .. versionadded:: 0.6
            Direct assignment of Python integers and floats.
        """

    def __iter__(self) -> APyFloatArrayIterator: ...
    def __array__(
        self, dtype: object | None = None, copy: bool | None = None
    ) -> NDArray[numpy.float64]: ...
    def cast(
        self,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        quantization: QuantizationMode | None = None,
        *,
        spec: object | None = None,
        subnormals: bool | None = None,
    ) -> APyFloatArray:
        """
        Change format of the floating-point array.

        This is the primary method for performing quantization when dealing with
        APyTypes floating-point arrays.

        Parameters
        ----------
        exp_bits : :class:`int`, optional
            Number of exponent bits in the result.
        man_bits : :class:`int`, optional
            Number of mantissa bits in the result.
        bias : :class:`int`, optional
            Bias used in the result. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
        quantization : :class:`QuantizationMode`, optional.
            Quantization mode to use in this cast. If None, use the global
            quantization mode.
        subnormals : :class:`bool`, optional
            Preserve the current setting if omitted.

            .. versionadded:: 0.6

        spec : floating-point scalar or array, optional
            Copy the format, including subnormal support, from a real or complex value.

            .. versionadded:: 0.6

        Returns
        -------
        :class:`APyFloatArray`
        """

    def cast_to_double(
        self, quantization: QuantizationMode | None = None
    ) -> APyFloatArray:
        """
        Cast to IEEE 754 binary64 (double-precision) format.

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=11, man_bits=52)

        Parameters
        ----------

        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.

        Returns
        -------
        :class:`APyFloatArray`
        """

    def cast_to_single(
        self, quantization: QuantizationMode | None = None
    ) -> APyFloatArray:
        """
        Cast to IEEE 754 binary32 (single-precision) format.

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=8, man_bits=23)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.

        Returns
        -------
        :class:`APyFloatArray`
        """

    def cast_to_half(
        self, quantization: QuantizationMode | None = None
    ) -> APyFloatArray:
        """
        Cast to IEEE 754 binary16 (half-precision) format.

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=5, man_bits=10)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.

        Returns
        -------
        :class:`APyFloatArray`
        """

    def cast_to_bfloat16(
        self, quantization: QuantizationMode | None = None
    ) -> APyFloatArray:
        """
        Cast to bfloat16 format.

        Convenience method corresponding to

        .. code-block:: python

           f.cast(exp_bits=8, man_bits=7)

        Parameters
        ----------
        quantization : :class:`QuantizationMode`, optional
            Quantization mode to use. If not provided, the global mode,
            see :func:`get_float_quantization_mode`, is used.

        Returns
        -------
        :class:`APyFloatArray`
        """

    def outer(self, rhs: APyFloatArray) -> APyFloatArray:
        """
        Compute the outer product between `self` and `rhs`.

        The outer product of 1-D arrays `a` and `b` of length :code:`M` and
        :code:`N`, respectively, is:

        .. code-block:: python

            [[   a_0*b_0,     a_0*b_1,   ...     a_0*b_{N-1}   ],
             [   a_1*b_0,        .                    .        ],
             [      .                     .           .        ],
             [ a_{M-1}*b_0,     ...      ...   a_{M-1}*b_{N-1} ]]

        .. versionadded:: 0.5

        Parameters
        ----------
        rhs : :class:`APyFloatArray`
            Second 1-D input vector to outer product.

        Returns
        -------
        :class:`APyFloatArray`
        """

    @overload
    def __and__(self, arg: APyFloatArray, /) -> APyFloatArray: ...
    @overload
    def __and__(self, arg: APyFloat, /) -> APyFloatArray:
        """
        Return the bitwise AND after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __rand__(self, arg: APyFloat, /) -> APyFloatArray:
        """
        Return the bitwise AND after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    @overload
    def __or__(self, arg: APyFloatArray, /) -> APyFloatArray: ...
    @overload
    def __or__(self, arg: APyFloat, /) -> APyFloatArray:
        """
        Return the bitwise OR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __ror__(self, arg: APyFloat, /) -> APyFloatArray:
        """
        Return the bitwise OR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    @overload
    def __xor__(self, arg: APyFloatArray, /) -> APyFloatArray: ...
    @overload
    def __xor__(self, arg: APyFloat, /) -> APyFloatArray:
        """
        Return the bitwise XOR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def __rxor__(self, arg: APyFloat, /) -> APyFloatArray:
        """
        Return the bitwise XOR after extending both operands to a common format.

        .. versionadded:: 0.6
        """

    def all(
        self,
        axis: int | tuple[int, ...] | None = None,
        out: NDArray[Any] | None = None,
        keepdims: bool = False,
        *,
        where: object = True,
    ) -> bool | NDArray[Any]:
        """
        Test whether all selected elements are nonzero. Empty reductions are true.

        Reduce over one axis, a tuple of axes, or the whole array by default. Use keepdims to retain reduced axes with size one. NumPy handles the optional output array (out) and broadcast mask (where).

        .. versionadded:: 0.6
        """

    def any(
        self,
        axis: int | tuple[int, ...] | None = None,
        out: NDArray[Any] | None = None,
        keepdims: bool = False,
        *,
        where: object = True,
    ) -> bool | NDArray[Any]:
        """
        Test whether any selected element is nonzero. Empty reductions are false.

        Reduce over one axis, a tuple of axes, or the whole array by default. Use keepdims to retain reduced axes with size one. NumPy handles the optional output array (out) and broadcast mask (where).

        .. versionadded:: 0.6
        """

class APyFloatArrayIterator:
    def __iter__(self) -> APyFloatArrayIterator: ...
    def __next__(self) -> APyFloatArray | APyFloat: ...

class ContextManager:
    pass

class APyCFloatDivisionContext(ContextManager):
    """Temporarily select the complex floating-point division algorithm."""

    def __init__(self, mode: ComplexDivisionMode) -> None: ...
    def __enter__(self) -> None: ...
    def __exit__(
        self,
        exc_type: object | None = None,
        exc_value: object | None = None,
        traceback: object | None = None,
    ) -> None: ...

class APyFloatQuantizationContext(ContextManager):
    """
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

    def __init__(
        self, quantization: QuantizationMode, seed: int | None = None
    ) -> None: ...
    def __enter__(self) -> None: ...
    def __exit__(
        self,
        exc_type: object | None = None,
        exc_value: object | None = None,
        traceback: object | None = None,
    ) -> None: ...

class DotSize(enum.Enum):
    """
    Select one fused multiply-add per update (FMA) or fuse the whole dot product (FULL).

    .. versionadded:: 0.6
    """

    FMA = 1
    """
    Select one fused multiply-add per update (FMA) or fuse the whole dot product (FULL).

    .. versionadded:: 0.6
    """

    FULL = "full"
    """
    Select one fused multiply-add per update (FMA) or fuse the whole dot product (FULL).

    .. versionadded:: 0.6
    """

class AccumulatorDistribution(enum.StrEnum):
    """
    Assign updates to partial sums cyclically (INTERLEAVED) or in contiguous blocks (BLOCKED).

    .. versionadded:: 0.6
    """

    INTERLEAVED = "interleaved"

    BLOCKED = "blocked"

class AccumulatorReduction(enum.StrEnum):
    """
    Combine partial sums from left to right (SEQUENTIAL) or in pairs (TREE).

    .. versionadded:: 0.6
    """

    SEQUENTIAL = "sequential"

    TREE = "tree"

class APyFixedAccumulatorContext(ContextManager):
    def __init__(
        self,
        int_bits: int | None = None,
        frac_bits: int | None = None,
        quantization: QuantizationMode | None = None,
        overflow: OverflowMode | None = None,
        bits: int | None = None,
    ) -> None: ...
    def __enter__(self) -> None: ...
    def __exit__(
        self,
        exc_type: object | None = None,
        exc_value: object | None = None,
        traceback: object | None = None,
    ) -> None: ...

class APyFloatAccumulatorContext(ContextManager):
    """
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

    >>> bn = (np.random.uniform(0, 1, size=100),)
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

    def __init__(
        self,
        exp_bits: int | None = None,
        man_bits: int | None = None,
        bias: int | None = None,
        quantization: QuantizationMode | None = None,
        seed: int | None = None,
        *,
        dot_size: DotSize | int | Literal["fma", "full"] | None = None,
        accumulators: int = 1,
        distribution: AccumulatorDistribution
        | Literal["interleaved", "blocked"] = "interleaved",
        reduction: AccumulatorReduction | Literal["sequential", "tree"] = "sequential",
        subnormals: bool | None = None,
    ) -> None: ...
    @property
    def subnormals(self) -> bool | None:
        """
        Subnormal support in the accumulator, or None to inherit the promoted format.
        """

    @property
    def dot_size(self) -> int | Literal["full"] | None:
        """
        Number of fused products per update, ``'full'``, or ``None`` for separate operations.

        .. versionadded:: 0.6
        """

    @property
    def accumulators(self) -> int:
        """
        Number of independent partial sums.

        .. versionadded:: 0.6
        """

    @property
    def distribution(self) -> AccumulatorDistribution:
        """
        How updates are assigned to partial sums.

        .. versionadded:: 0.6
        """

    @property
    def reduction(self) -> AccumulatorReduction:
        """
        Order in which partial sums are combined.

        .. versionadded:: 0.6
        """

    def __enter__(self) -> None: ...
    def __exit__(
        self,
        exc_type: object | None = None,
        exc_value: object | None = None,
        traceback: object | None = None,
    ) -> None: ...

class APyFixedConversionContext(ContextManager):
    """
    Temporarily set the overflow mode for fixed-point numeric constructors.
    """

    def __init__(self, overflow_mode: OverflowMode) -> None: ...
    def __enter__(self) -> None: ...
    def __exit__(
        self,
        exc_type: object | None = None,
        exc_value: object | None = None,
        traceback: object | None = None,
    ) -> None: ...

class APyFixedCastContext(ContextManager):
    def __init__(
        self,
        quantization: QuantizationMode | None = None,
        overflow: OverflowMode | None = None,
    ) -> None: ...
    def __enter__(self) -> None: ...
    def __exit__(
        self,
        exc_type: object | None = None,
        exc_value: object | None = None,
        traceback: object | None = None,
    ) -> None: ...
