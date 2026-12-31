"""Regression tests for floating-point formats at arithmetic kernel boundaries."""

import math
import operator
from collections.abc import Callable
from fractions import Fraction

import pytest

from apytypes import (
    APyCFloat,
    APyCFloatArray,
    APyFloat,
    APyFloatArray,
    APyFloatQuantizationContext,
    QuantizationMode,
)


@pytest.mark.parametrize("array", [False, True])
@pytest.mark.parametrize("value", [2**-11, 1.25 * 2**-8])
def test_complex_division_mixed_bias(array: bool, value: float) -> None:
    # Both inputs and the quotient are exact in their respective formats.
    cls = APyCFloatArray if array else APyCFloat
    x = cls.from_float([value] if array else value, 4, 3, bias=9)
    y = cls.from_float([2**-4] if array else 2**-4, 4, 3, bias=5)
    result = x / y
    assert complex(result[0] if array else result) == value * 16


@pytest.mark.parametrize("array", [False, True])
@pytest.mark.parametrize("width", [3, 4])
def test_complex_division_by_zero(array: bool, width: int) -> None:
    cls = APyCFloatArray if array else APyCFloat
    x = cls.from_float([1.5] if array else 1.5, width, width - 1)
    y = cls.from_float([0.0] if array else 0.0, 4, 3)
    result = x / y
    assert complex(result[0] if array else result).real == math.inf


@pytest.mark.parametrize("cls", [APyFloatArray, APyCFloatArray])
@pytest.mark.parametrize("method", ["prod", "cumprod", "nanprod", "nancumprod"])
def test_singleton_product(
    cls: type[APyFloatArray] | type[APyCFloatArray], method: str
) -> None:
    # 0.5 is representable but the would-be seed 1.0 is not.
    x = cls.from_float([0.5], 4, 3, bias=15)
    result = getattr(x, method)()
    assert result.is_identical(x if "cum" in method else x[0])


@pytest.mark.parametrize(
    "op", [operator.eq, operator.ne, operator.lt, operator.le, operator.gt, operator.ge]
)
@pytest.mark.parametrize(("value", "other"), [(1.0, 1.01), (16, 17)])
def test_array_comparison_matches_element(
    op: Callable, value: float, other: float
) -> None:
    pytest.importorskip("numpy")
    x = APyFloatArray.from_float([value], 4, 3)
    assert op(x, other).tolist() == [op(value, other)]
    assert op(other, x).tolist() == [op(other, value)]


@pytest.mark.parametrize("value", [2**53, 2**53 + 1])
def test_compare_exact_integer(value: int) -> None:
    x = APyFloat.from_float(value, 8, 60)
    assert int(x) == value
    other = 2**53 + 1
    assert (x == other) == (value == other)


@pytest.mark.parametrize(("value", "power"), [(2, 0), (1, 3)])
def test_power_bias_zero(value: int, power: int) -> None:
    x = APyFloat.from_float(value, 4, 3, bias=0)
    assert float(x**power) == 1.0


def test_cube_underflow() -> None:
    x = APyFloat(0, 0, 64, 8, 7)  # 2**-127
    assert (x**3).to_bits() == 0


@pytest.mark.parametrize("m", [15, 16])
def test_even_power_overflow(m: int) -> None:
    x = APyFloat.from_float(-16, 4, m)
    assert float(x**4) == math.inf


def test_wide_cube() -> None:
    m = 60
    x = APyFloat(0, 7, (1 << (m - 1)) + 1, 4, m)
    cube = (Fraction(3, 2) + Fraction(1, 1 << m)) ** 3
    # The exact result is between 2 and 4, so one ULP is 2**(1-m).
    expected_man = round(cube * (1 << (m - 1))) - (1 << m)
    assert (x**3).to_bits() == (8 << m) + expected_man


@pytest.mark.parametrize(
    ("step", "expected"), [("next_up", 0.25), ("next_down", -0.25)]
)
def test_no_mantissa_next_from_zero(step: str, expected: float) -> None:
    zero = APyFloat.from_bits(0, 3, 0)
    assert float(getattr(zero, step)()) == expected


def test_no_mantissa_conversion() -> None:
    assert APyFloat.from_float(3.0, 4, 0).is_identical(APyFloat.from_float(3, 4, 0))


@pytest.mark.parametrize(
    ("mode", "expected"),
    [(QuantizationMode.TIES_EVEN, 1.0), (QuantizationMode.TIES_ODD, 0.5)],
)
def test_no_mantissa_midpoint(mode: QuantizationMode, expected: float) -> None:
    x = APyFloat.from_float(0.25, 3, 0)
    y = APyFloat.from_float(0.5, 3, 0)
    with APyFloatQuantizationContext(mode):
        assert float(x + y) == expected


@pytest.mark.parametrize("array", [False, True])
@pytest.mark.parametrize("m", [3, 4])
def test_cast_exponent_overflow(array: bool, m: int) -> None:
    cls = APyFloatArray if array else APyFloat
    x = cls.from_float([2.0] if array else 2.0, 4, 4)
    result = x.cast(4, m, bias=2**32 - 1)
    assert (result[0] if array else result).to_bits() == 15 << m


@pytest.mark.parametrize(
    ("op", "m"),
    [
        (operator.mul, 30),
        (operator.mul, 31),
        (operator.add, 59),
        (operator.add, 60),
        (operator.truediv, 3),
    ],
)
def test_trn_mag_exact_negative(
    op: Callable[[APyFloat, APyFloat], APyFloat], m: int
) -> None:
    x = APyFloat.from_float(-1.5, 4, m)
    y = APyFloat.from_float(1.0, 4, m)
    # TRN_MAG adds one local ULP even for exact negative results.
    with APyFloatQuantizationContext(QuantizationMode.TRN_MAG):
        result = op(x, y)
    expected_man = 0 if op is operator.add else 1 << (m - 1)
    assert result.man == expected_man + 1


@pytest.mark.parametrize("sign", [1, -1])
@pytest.mark.parametrize("bits", [62, 63, 130, 1200])
def test_integer_comparison_preserves_discarded_bits(sign: int, bits: int) -> None:
    pytest.importorskip("numpy")
    base = sign * 2**bits
    x = APyFloatArray.from_float([base], 12, 61)
    for offset in (-1, 0, 1):
        other = base + offset
        assert (x[0] == other) == (base == other)
        assert (x[0] < other) == (base < other)
        assert (other < x[0]) == (other < base)
        assert (x == other).tolist() == [base == other]
        assert (x < other).tolist() == [base < other]
        assert (other < x).tolist() == [other < base]


@pytest.mark.parametrize("cls", [APyFloatArray, APyCFloatArray])
def test_product_seeds_per_axis(
    cls: type[APyFloatArray] | type[APyCFloatArray],
) -> None:
    x = cls.from_float([[0.5, 0.25], [0.25, 0.25]], 4, 3, bias=15)
    expected = cls.from_float([0.125, 0.0625], 4, 3, bias=15)
    for axis in (0, 1):
        assert x.prod(axis=axis).is_identical(expected)
        assert x.cumprod(axis=axis)[1, 1].is_identical(expected[1])

    y = cls.from_float([[math.nan, 0.5], [0.25, 0.25]], 4, 3, bias=15)
    expected = cls.from_float([0.25, 0.125], 4, 3, bias=15)
    assert y.nanprod(axis=0).is_identical(expected)
    assert y.nancumprod(axis=0)[1].is_identical(expected)

    empty = cls.from_float([], 4, 3, bias=15).reshape((0, 2))
    assert empty.cumprod(axis=0).is_identical(empty)
    assert empty.nancumprod().shape == (0,)


@pytest.mark.parametrize(
    ("a", "b"),
    [
        ((14, 4, 2), (5, 3, 2)),  # Same input bias, different result bias.
        ((5, 4, 2**32 - 1), (2, 4, (2**32 - 1) // 3)),
    ],
)
def test_complex_division_rebiases_only_quotient(
    a: tuple[int, int, int], b: tuple[int, int, int]
) -> None:
    def operand(exp: int, bits: int, bias: int) -> APyCFloat:
        return APyCFloat.from_bits((exp << 3, 0), bits, 3, bias=bias)

    x, y = operand(*a), operand(*b)
    result = x / y
    assert result.real.is_identical(x.real / y.real)
    assert result.imag.is_zero


def test_complex_division_mixed_bias_broadcast() -> None:
    z = 2**-11 + 2**-10 * 1j
    a = APyCFloatArray.from_float([z, -z], 4, 3, bias=9)
    b = APyCFloat.from_float(2**-4 + 2**-4 * 1j, 4, 3, bias=5)
    result = a / b
    assert complex(result[0]) == z / complex(b)
    assert complex(result[1]) == -z / complex(b)


@pytest.mark.parametrize(
    ("value", "other"),
    [(1.0, 1.01), (16, 17), (2**53, 2**53 + 1), (1 + 1j, 1 + 1j), (1 + 1j, 1 + 1.01j)],
)
def test_complex_comparison_preserves_python_number(
    value: complex, other: complex
) -> None:
    pytest.importorskip("numpy")
    fmt = (8, 60) if value == 2**53 else (4, 3)
    x = APyCFloatArray.from_float([value], *fmt)
    assert (x[0] == other) == (value == other)
    assert (x[0] != other) == (value != other)
    assert (x == other).tolist() == [value == other]
    assert (x != other).tolist() == [value != other]
