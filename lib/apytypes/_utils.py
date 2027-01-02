import math
import warnings
from collections.abc import Callable, Iterable, Iterator
from functools import partial
from typing import Any, Literal, overload

from apytypes._apytypes import (
    APyCFixed,
    APyCFixedArray,
    APyCFloat,
    APyCFloatArray,
    APyFixed,
    APyFixedArray,
    APyFloat,
    APyFloatArray,
    OverflowMode,
)
from apytypes._array_functions import (
    _determine_array_type,
    _specifiers_from_spec,
    _validate_spec,
)
from apytypes.typing import APyArray, APyScalar


@overload
def fx(
    value: int | float,
    *,
    spec: APyFixed | APyFixedArray,
    overflow_mode: OverflowMode | None = None,
) -> APyFixed: ...


@overload
def fx(
    value: int | float,
    *,
    spec: APyCFixed | APyCFixedArray,
    overflow_mode: OverflowMode | None = None,
) -> APyCFixed: ...


@overload
def fx(
    value: complex,
    *,
    spec: APyFixed | APyCFixed | APyFixedArray | APyCFixedArray,
    overflow_mode: OverflowMode | None = None,
) -> APyCFixed: ...


@overload
def fx(
    value: Iterable[Any],
    *,
    spec: APyFixed | APyFixedArray,
    overflow_mode: OverflowMode | None = None,
) -> APyFixedArray: ...


@overload
def fx(
    value: Iterable[Any],
    *,
    spec: APyCFixed | APyCFixedArray,
    overflow_mode: OverflowMode | None = None,
) -> APyCFixedArray: ...


@overload
def fx(
    value: int | float,
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    *,
    force_complex: Literal[False] = False,
    overflow_mode: OverflowMode | None = None,
) -> APyFixed: ...


@overload
def fx(
    value: int | float,
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    *,
    force_complex: Literal[True],
    overflow_mode: OverflowMode | None = None,
) -> APyCFixed: ...


@overload
def fx(
    value: complex,
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    *,
    force_complex: bool = False,
    overflow_mode: OverflowMode | None = None,
) -> APyCFixed: ...


@overload
def fx(
    value: Iterable[Any],
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    *,
    force_complex: Literal[False] = False,
    overflow_mode: OverflowMode | None = None,
) -> APyFixedArray: ...


@overload
def fx(
    value: Iterable[Any],
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    *,
    force_complex: Literal[True],
    overflow_mode: OverflowMode | None = None,
) -> APyCFixedArray: ...


def fx(
    value: int | float | complex | Iterable[Any],
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    *,
    force_complex: bool = False,
    spec: APyFixed | APyCFixed | APyFixedArray | APyCFixedArray | None = None,
    overflow_mode: OverflowMode | None = None,
) -> APyFixed | APyCFixed | APyFixedArray | APyCFixedArray:
    """
    Create a fixed-point scalar or array.

    Convenience function that passes `value` and bit-specifiers to one of:

    * :func:`APyFixed.from_float`
    * :func:`APyFixedArray.from_float`
    * :func:`APyCFixed.from_complex`
    * :func:`APyCFixedArray.from_complex`

    depending on `value`. Returns :class:`APyFixed` when `value` is :class:`int` or
    :class:`float`. Returns :class:`APyCFixed` when `value` is :class:`complex` or when
    *force_complex* is :code:`True`. Returns :class:`APyFixedArray` or :class:`APyCFixedArray`
    when `value` is a sequence of numbers.

    .. versionadded:: 0.3

    Parameters
    ----------
    val : :class:`int`, :class:`float`, list of int or float, ndarray
        Floating-point/integer/complex value(s) to initialize from.
    int_bits : :class:`int`, optional
        Number of integer bits in the created fixed-point object.
    frac_bits : :class:`int`, optional
        Number of fractional bits in the created fixed-point object.
    bits : :class:`int`, optional
        Total number of bits in the created fixed-point object.
    force_complex : :class:`bool`, default: :code:`False`
        If :code:`True`, force the return value to be :class:`APyCFixed` or
        :class:`APyCFixedArray`, even if *value* is real.
    spec : :class:`APyFixed`, :class:`APyCFixed`, :class:`APyFixedArray`, or :class:`APyCFixedArray`, optional
        Specification object from which to infer bit-specifiers and complex-valuedness.
        Cannot be used together with `int_bits`, `frac_bits`, `bits`, or `force_complex`.

            .. versionadded:: 0.6

    overflow_mode : :class:`OverflowMode`, optional
        Override the current fixed-point conversion overflow mode. Values are
        rounded to nearest, ties away from zero, before checking for overflow.

        .. versionadded:: 0.6

    Returns
    -------
    :class:`APyFixed`, :class:`APyFixedArray`, :class:`APyCFixed`, or
    :class:`APyCFixedArray`

    """
    _validate_spec(spec, int_bits, frac_bits, bits, force_complex or None)
    if spec is not None:
        int_bits, frac_bits, bits, _, _, _, _, force_complex = _specifiers_from_spec(
            spec
        )

    if isinstance(value, Iterable):
        if not force_complex:
            # The complex fallback must see items consumed by the real conversion.
            if isinstance(value, Iterator):
                value = list(value)
            try:
                return APyFixedArray.from_float(
                    value, int_bits, frac_bits, bits, overflow_mode=overflow_mode
                )
            except TypeError:
                pass
        return APyCFixedArray.from_complex(
            value, int_bits, frac_bits, bits, overflow_mode=overflow_mode
        )
    if force_complex or isinstance(value, complex):
        return APyCFixed.from_complex(
            value, int_bits, frac_bits, bits, overflow_mode=overflow_mode
        )
    return APyFixed.from_float(
        value, int_bits, frac_bits, bits, overflow_mode=overflow_mode
    )


@overload
def fp(
    value: int | float,
    *,
    spec: APyFloat | APyFloatArray,
) -> APyFloat: ...


@overload
def fp(
    value: int | float,
    *,
    spec: APyCFloat | APyCFloatArray,
) -> APyCFloat: ...


@overload
def fp(
    value: complex,
    *,
    spec: APyFloat | APyCFloat | APyFloatArray | APyCFloatArray,
) -> APyCFloat: ...


@overload
def fp(
    value: Iterable[Any],
    *,
    spec: APyFloat | APyFloatArray,
) -> APyFloatArray: ...


@overload
def fp(
    value: Iterable[Any],
    *,
    spec: APyCFloat | APyCFloatArray,
) -> APyCFloatArray: ...


@overload
def fp(
    value: int | float,
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    *,
    subnormals: bool | None = None,
    force_complex: Literal[False] = False,
) -> APyFloat: ...


@overload
def fp(
    value: int | float,
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    *,
    subnormals: bool | None = None,
    force_complex: Literal[True],
) -> APyCFloat: ...


@overload
def fp(
    value: complex,
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    *,
    subnormals: bool | None = None,
    force_complex: bool = False,
) -> APyCFloat: ...


@overload
def fp(
    value: Iterable[Any],
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    *,
    subnormals: bool | None = None,
    force_complex: Literal[False] = False,
) -> APyFloatArray: ...


@overload
def fp(
    value: Iterable[Any],
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    *,
    subnormals: bool | None = None,
    force_complex: Literal[True],
) -> APyCFloatArray: ...


def fp(
    value: int | float | complex | Iterable[Any],
    exp_bits: int | None = None,
    man_bits: int | None = None,
    bias: int | None = None,
    *,
    subnormals: bool | None = None,
    force_complex: bool = False,
    spec: APyFloat | APyCFloat | APyFloatArray | APyCFloatArray | None = None,
) -> APyFloat | APyCFloat | APyFloatArray | APyCFloatArray:
    """
    Create a floating-point scalar or array.

    Convenience function that passes `value` and bit-specifiers to one of:

    * :func:`APyFloat.from_float`
    * :func:`APyFloatArray.from_float`
    * :func:`APyCFloat.from_complex`
    * :func:`APyCFloatArray.from_complex`

    depending on `value`. Returns :class:`APyFloat` when `value` is :class:`int` or
    :class:`float`. Returns :class:`APyCFloat` when `value` is :class:`complex` or when
    *force_complex* is :code:`True`. Returns :class:`APyFloatArray` or :class:`APyCFloatArray` when
    `value` is a sequence of numbers.

    .. versionadded:: 0.3

    Parameters
    ----------
    value : :class:`int`, :class:`float`, list of int or float, ndarray
        Floating-point/integer/complex value(s) to initialize from.
    exp_bits : :class:`int`, optional
        Number of exponent bits. Required unless `spec` is given.
    man_bits : :class:`int`, optional
        Number of mantissa bits. Required unless `spec` is given.
    subnormals : :class:`bool`, optional
        If false, flush subnormal values to signed zero.

        .. versionadded:: 0.6

    bias : :class:`int`, optional
        Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
    force_complex : :class:`bool`, default: :code:`False`
        If :code:`True`, force the return value to be :class:`APyCFloat` or
        :class:`APyCFloatArray`, even if *value* is real.
    spec : :class:`APyFloat`, :class:`APyCFloat`, :class:`APyFloatArray`, or :class:`APyCFloatArray`, optional
        Specification object from which to infer bit-specifiers and complex-valuedness.
        Cannot be used together with `exp_bits`, `man_bits`, `bias`, `subnormals`, or `force_complex`.

            .. versionadded:: 0.6

    Returns
    -------
    :class:`APyFloat`, :class:`APyFloatArray`, :class:`APyCFloat`, or
    :class:`APyCFloatArray`

    """
    _validate_spec(spec, exp_bits, man_bits, bias, subnormals, force_complex or None)
    if spec is not None:
        _, _, _, exp_bits, man_bits, bias, subnormals, force_complex = (
            _specifiers_from_spec(spec)
        )

    if isinstance(value, Iterable):
        if force_complex:
            return APyCFloatArray.from_complex(
                value, exp_bits, man_bits, bias, subnormals=subnormals
            )
        else:
            # The complex fallback must see items consumed by the real conversion.
            if isinstance(value, Iterator):
                value = list(value)
            try:
                return APyFloatArray.from_float(
                    value, exp_bits, man_bits, bias, subnormals=subnormals
                )
            except TypeError:
                return APyCFloatArray.from_float(
                    value, exp_bits, man_bits, bias, subnormals=subnormals
                )
    else:
        if isinstance(value, complex):
            return APyCFloat.from_complex(
                value, exp_bits, man_bits, bias, subnormals=subnormals
            )
        else:
            if force_complex:
                return APyCFloat.from_complex(
                    value, exp_bits, man_bits, bias, subnormals=subnormals
                )
            else:
                return APyFloat.from_float(
                    value, exp_bits, man_bits, bias, subnormals=subnormals
                )


def _process_args(
    args: tuple[APyFloat | APyFixed | APyFixedArray | APyFloatArray, ...],
) -> tuple[list[float], partial]:
    fargs = []
    float_args: list[APyFloat | APyFloatArray] = []
    frac_bits = -math.inf
    int_bits = -math.inf
    fn = None
    for arg in args:
        if isinstance(arg, APyFixed):
            if fn == fp:
                warnings.warn(
                    "Mix of APyFloat(Array) and APyFixed arguments, will return APyFloat(Array).",
                    UserWarning,
                )
            else:
                fn = fx
            int_bits = max(arg.int_bits, int_bits)
            frac_bits = max(arg.frac_bits, frac_bits)
            fargs.append(float(arg))
        elif isinstance(arg, APyFixedArray):
            if fn == fp:
                warnings.warn(
                    "Mix of APyFloat(Array) and APyFixedArray arguments, will return APyFloat(Array).",
                    UserWarning,
                )
            else:
                fn = fx
            int_bits = max(arg.int_bits, int_bits)
            frac_bits = max(arg.frac_bits, frac_bits)
            fargs.append(arg.to_numpy())
        elif isinstance(arg, APyFloat | APyFloatArray):
            if fn == fx:
                warnings.warn(
                    f"Mix of APyFixed(Array) and {type(arg).__name__} arguments, "
                    "will return APyFixed(Array).",
                    UserWarning,
                )
            else:
                fn = fp
            float_args.append(arg)
            fargs.append(float(arg) if isinstance(arg, APyFloat) else arg.to_numpy())

    if fn == fx:
        return fargs, partial(fx, int_bits=int(int_bits), frac_bits=int(frac_bits))
    elif fn == fp:
        exp_bits = max(arg.exp_bits for arg in float_args)
        man_bits = max(arg.man_bits for arg in float_args)
        # Scale bias + 1 to the result width and round only after averaging.
        bias_sum = sum(
            (arg.bias + 1) << (exp_bits - arg.exp_bits) for arg in float_args
        )
        bias = bias_sum // len(float_args) - 1
        if bias >= 1 << 32:
            raise OverflowError("fn(): exponent bias overflow")
        return fargs, partial(
            fp,
            exp_bits=exp_bits,
            man_bits=man_bits,
            bias=bias,
            subnormals=any(arg.subnormals for arg in float_args),
        )
    else:
        raise TypeError("Expected APyTypes arguments")


def fn(
    fn: Callable[[int | float], int | float],
    *args: APyFloat | APyFixed | APyFixedArray | APyFloatArray,
) -> APyFloat | APyFixed | APyFixedArray | APyFloatArray:
    """
    Utility function to evaluate functions on arguments and convert back.

    This does exactly:

    1. Convert argument(s) to float
    2. Evaluate function with float argument(s)
    3. Convert the result back to the numeric type of the first argument

    For floating-point arguments, the result uses the largest exponent and
    mantissa widths. The exponent bias is the rounded-down average of the
    biases scaled to the result exponent width, as in :class:`APyFloat`
    arithmetic. Mixing fixed- and floating-point arguments emits a warning
    and uses the format of the first argument's numeric family.

    Hence, there may be numerical issues, but it provides a simple way to
    perform, e.g., ``sin``, assuming that it is based on a look-up table.

    .. versionadded:: 0.3

    Parameters
    ----------
    fn : callable
       The function to evaluate.
    args : APyFixed, APyFloat, APyFixedArray, APyFloatArray
       The argument(s) to evaluate the function for.

    Examples
    --------
    >>> import apytypes as apy
    >>> import math
    >>> a = apy.APyFixed(19, 1, 5)
    >>> apy.fn(math.sin, a)
    APyFixed(18, int_bits=1, frac_bits=5)

    Returns
    -------
    :class:`APyFloat`, :class:`APyFloatArray`, :class:`APyFixed`, :class:`APyFixedArray`

    """
    pargs, conv = _process_args(args)
    fval = fn(*pargs)
    return conv(fval)


@overload
def from_bits(
    bit_patterns: int,
    *,
    spec: APyFixed | APyFixedArray,
) -> APyFixed: ...


@overload
def from_bits(
    bit_patterns: int,
    *,
    spec: APyCFixed | APyCFixedArray,
) -> APyCFixed: ...


@overload
def from_bits(
    bit_patterns: Iterable[Any],
    *,
    spec: APyFixed | APyFixedArray,
) -> APyFixedArray: ...


@overload
def from_bits(
    bit_patterns: Iterable[Any],
    *,
    spec: APyCFixed | APyCFixedArray,
) -> APyCFixedArray: ...


@overload
def from_bits(
    bit_patterns: int,
    *,
    spec: APyFloat | APyFloatArray,
) -> APyFloat: ...


@overload
def from_bits(
    bit_patterns: int,
    *,
    spec: APyCFloat | APyCFloatArray,
) -> APyCFloat: ...


@overload
def from_bits(
    bit_patterns: tuple[Any, ...],
    *,
    spec: APyCFloat | APyCFloatArray,
) -> APyCFloat: ...


@overload
def from_bits(
    bit_patterns: Iterable[Any],
    *,
    spec: APyFloat | APyFloatArray,
) -> APyFloatArray: ...


@overload
def from_bits(
    bit_patterns: Iterable[Any],
    *,
    spec: APyCFloat | APyCFloatArray,
) -> APyCFloatArray: ...


@overload
def from_bits(
    bit_patterns: int,
    *,
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    exp_bits: None = None,
    man_bits: None = None,
    bias: None = None,
    force_complex: Literal[False] = False,
) -> APyFixed: ...


@overload
def from_bits(
    bit_patterns: int,
    *,
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    exp_bits: None = None,
    man_bits: None = None,
    bias: None = None,
    force_complex: Literal[True],
) -> APyCFixed: ...


@overload
def from_bits(
    bit_patterns: int,
    *,
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    exp_bits: None = None,
    man_bits: None = None,
    bias: None = None,
    force_complex: bool,
) -> APyFixed | APyCFixed: ...


@overload
def from_bits(
    bit_patterns: Iterable[Any],
    *,
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    exp_bits: None = None,
    man_bits: None = None,
    bias: None = None,
    force_complex: Literal[False] = False,
) -> APyFixedArray: ...


@overload
def from_bits(
    bit_patterns: Iterable[Any],
    *,
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    exp_bits: None = None,
    man_bits: None = None,
    bias: None = None,
    force_complex: Literal[True],
) -> APyCFixedArray: ...


@overload
def from_bits(
    bit_patterns: Iterable[Any],
    *,
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    exp_bits: None = None,
    man_bits: None = None,
    bias: None = None,
    force_complex: bool,
) -> APyFixedArray | APyCFixedArray: ...


@overload
def from_bits(
    bit_patterns: int,
    *,
    int_bits: None = None,
    frac_bits: None = None,
    bits: None = None,
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    subnormals: bool | None = None,
    force_complex: Literal[False] = False,
) -> APyFloat: ...


@overload
def from_bits(
    bit_patterns: int,
    *,
    int_bits: None = None,
    frac_bits: None = None,
    bits: None = None,
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    subnormals: bool | None = None,
    force_complex: Literal[True],
) -> APyCFloat: ...


@overload
def from_bits(
    bit_patterns: int,
    *,
    int_bits: None = None,
    frac_bits: None = None,
    bits: None = None,
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    subnormals: bool | None = None,
    force_complex: bool,
) -> APyFloat | APyCFloat: ...


@overload
def from_bits(
    bit_patterns: tuple[Any, ...],
    *,
    int_bits: None = None,
    frac_bits: None = None,
    bits: None = None,
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    subnormals: bool | None = None,
    force_complex: Literal[True],
) -> APyCFloat: ...


@overload
def from_bits(
    bit_patterns: tuple[Any, ...],
    *,
    int_bits: None = None,
    frac_bits: None = None,
    bits: None = None,
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    subnormals: bool | None = None,
    force_complex: bool,
) -> APyFloatArray | APyCFloat: ...


@overload
def from_bits(
    bit_patterns: Iterable[Any],
    *,
    int_bits: None = None,
    frac_bits: None = None,
    bits: None = None,
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    subnormals: bool | None = None,
    force_complex: Literal[False] = False,
) -> APyFloatArray: ...


@overload
def from_bits(
    bit_patterns: Iterable[Any],
    *,
    int_bits: None = None,
    frac_bits: None = None,
    bits: None = None,
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    subnormals: bool | None = None,
    force_complex: Literal[True],
) -> APyCFloatArray: ...


@overload
def from_bits(
    bit_patterns: Iterable[Any],
    *,
    int_bits: None = None,
    frac_bits: None = None,
    bits: None = None,
    exp_bits: int,
    man_bits: int,
    bias: int | None = None,
    subnormals: bool | None = None,
    force_complex: bool,
) -> APyFloatArray | APyCFloatArray: ...


def from_bits(
    bit_patterns: int | Iterable[Any],
    *,
    int_bits: int | None = None,
    frac_bits: int | None = None,
    bits: int | None = None,
    exp_bits: int | None = None,
    man_bits: int | None = None,
    bias: int | None = None,
    subnormals: bool | None = None,
    force_complex: bool = False,
    spec: APyScalar | APyArray | None = None,
) -> (
    APyFloat
    | APyCFloat
    | APyFloatArray
    | APyCFloatArray
    | APyFixed
    | APyCFixed
    | APyFixedArray
    | APyCFixedArray
):
    """
    Create an APyType scalar or array from bit pattern.

    .. versionadded:: 0.6

    Parameters
    ----------
    bit_patterns : :class:`int` or :class:`Iterable`
        Bit representation of the number(s).
        Number of rows and columns in output.
    int_bits : :class:`int`, optional
        Number of fixed-point integer bits.
    frac_bits : :class:`int`, optional
        Number of fixed-point fractional bits.
    bits : :class:`int`, optional
        Number of fixed-point bits.
    exp_bits : :class:`int`, optional
        Number of floating-point exponential bits.
    man_bits : :class:`int`, optional
        Number of floating-point mantissa bits.
    subnormals : :class:`bool`, optional
        If false, flush subnormal values to signed zero.

        .. versionadded:: 0.6

    bias : :class:`int`, optional
        Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
    force_complex : :class:`bool`, optional
        Returns a complex-valued type.
    spec : :class:`APyScalar` or :class:`APyArray`, optional
        Specification object from which to infer type and bit-specifiers. Cannot be
        used together with the other bit-specifier arguments or `force_complex`.

            .. versionadded:: 0.6

    Returns
    -------
    result : :class:`APyFixed`, :class:`APyFloat`, :class:`APyFixedArray`, :class:`APyFloatArray`, :class:`APyCFixed`, :class:`APyCFloat`, :class:`APyCFixedArray` or :class:`APyCFloatArray`
    """
    _validate_spec(
        spec,
        int_bits,
        frac_bits,
        bits,
        exp_bits,
        man_bits,
        bias,
        subnormals,
        force_complex or None,
    )
    if spec is not None:
        (
            int_bits,
            frac_bits,
            bits,
            exp_bits,
            man_bits,
            bias,
            subnormals,
            force_complex,
        ) = _specifiers_from_spec(spec)
    apy_type = _determine_array_type(
        int_bits, frac_bits, bits, exp_bits, man_bits, bias, subnormals
    )
    if apy_type is None:
        raise ValueError("from_bits: could not determine data type from bit-specifiers")

    if apy_type is APyFixedArray:
        actual_type = None
        if force_complex:
            actual_type = (
                APyCFixedArray if isinstance(bit_patterns, Iterable) else APyCFixed
            )
        else:
            actual_type = (
                APyFixedArray if isinstance(bit_patterns, Iterable) else APyFixed
            )
        return actual_type(bit_patterns, int_bits, frac_bits, bits)
    else:
        actual_type = None
        if force_complex:
            actual_type = (
                APyCFloat
                if isinstance(bit_patterns, tuple)
                or not isinstance(bit_patterns, Iterable)
                else APyCFloatArray
            )
        else:
            actual_type = (
                APyFloatArray if isinstance(bit_patterns, Iterable) else APyFloat
            )
        if actual_type is APyCFloat and not isinstance(bit_patterns, tuple):
            bit_patterns = (bit_patterns,)
        return actual_type.from_bits(
            bit_patterns, exp_bits, man_bits, bias, subnormals=subnormals
        )
