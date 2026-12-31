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


@pytest.mark.parametrize("cls", [APyFloatArray, APyCFloatArray])
@pytest.mark.parametrize("dtype", ["int64", "uint64"])
@pytest.mark.parametrize("m", [23, 61])
def test_numpy_integer_rounds_once(
    cls: type[APyFloatArray] | type[APyCFloatArray], dtype: str, m: int
) -> None:
    np = pytest.importorskip("numpy")
    # The second value is just above a binary32 midpoint, but binary64
    # rounds it to the midpoint. Both values are exact with 61 fraction bits.
    values = [2**53 + 1, 2**53 + 2**29 + 1, 2**63 - 1]
    if dtype == "int64":
        values.extend([-(2**53 + 1), -(2**63)])
    else:
        values.extend([2**63 + 4, 2**64 - 1])
    src = np.array(values, dtype=dtype)
    expected = cls.from_float(values, 8, m)
    assert cls.from_array(src, 8, m).is_identical(expected)
    assert cls.from_float(src, 8, m).is_identical(expected)
    assert cls.from_float(list(src), 8, m).is_identical(expected)


@pytest.mark.parametrize("cls", [APyFloat, APyCFloat])
@pytest.mark.parametrize(
    ("dtype", "value"), [("int64", -(2**53 + 1)), ("uint64", 2**63 + 4)]
)
def test_numpy_integer_scalar(
    cls: type[APyFloat] | type[APyCFloat], dtype: str, value: int
) -> None:
    np = pytest.importorskip("numpy")
    scalar = np.dtype(dtype).type(value)
    assert cls.from_float(scalar, 8, 61).is_identical(cls.from_float(value, 8, 61))


@pytest.mark.parametrize("m", [31, 61])
@pytest.mark.parametrize(
    ("mode", "positive", "negative"),
    [
        (QuantizationMode.TIES_EVEN, 0, 0),
        (QuantizationMode.TO_POS, 1, 0),
        (QuantizationMode.TO_NEG, 0, 1),
    ],
)
def test_wide_product_extreme_bias(
    m: int, mode: QuantizationMode, positive: int, negative: int
) -> None:
    bias = 2**32 - 1
    x = APyFloatArray([0, 1], [1, 1], [0, 0], 4, m, bias=bias)
    expected = APyFloatArray([0, 1], [0, 0], [positive, negative], 4, m, bias=bias)
    with APyFloatQuantizationContext(mode):
        assert (x * x[0]).is_identical(expected)
        assert (x[0] * x[0]).is_identical(expected[0])
        assert (x[1] * x[0]).is_identical(expected[1])


def test_wide_product_half_min_subnormal() -> None:
    m = 31
    x = APyFloat(0, 1, 0, 4, m, bias=m + 2)
    y = APyFloat(0, 1, 1, 4, m, bias=m + 2)
    assert (x * x).to_bits() == 0
    assert (x * y).to_bits() == 1


def test_wide_product_weighted_underflow() -> None:
    m = 31
    tiny = APyFloat(0, 1, 0, 4, m, bias=2**32 - 1)
    x = APyFloat(0, 1, 0, 4, m, bias=m + 3)
    with APyFloatQuantizationContext(QuantizationMode.STOCH_WEIGHTED, seed=13):
        assert (tiny * tiny).to_bits() == 0
        # A quarter of the minimum subnormal can still round up.
        assert {(x * x).to_bits() for _ in range(128)} == {0, 1}


@pytest.mark.parametrize("m", [30, 31, 61])
def test_stoch_equal_product(m: int) -> None:
    one = APyFloat(0, 7, 0, 4, m)
    x = APyFloat(0, 7, 1, 4, m)
    values = APyFloatArray.from_bits([1, x.to_bits()] * 64, 4, m)
    with APyFloatQuantizationContext(QuantizationMode.STOCH_EQUAL, seed=13):
        assert (values * one).is_identical(values)
        assert all((x * one).is_identical(x) for _ in range(64))
        # The very last product bit makes this square inexact.
        assert {(x * x).man for _ in range(128)} == {2, 3}


def test_stoch_equal_division() -> None:
    x = APyFloatArray.from_float([1.5] * 2048, 4, 2)
    y = APyFloat.from_float(1.25, 4, 2)
    with APyFloatQuantizationContext(QuantizationMode.STOCH_EQUAL, seed=13):
        assert (x / x).is_identical(APyFloatArray.from_float([1] * 2048, 4, 2))
        # 1.2 lies closer to 1.25, but both neighbors are equally likely.
        rounded = (x / y).to_bits()
        upper = y.to_bits()
        assert set(rounded) == {upper - 1, upper}
        assert abs(rounded.count(upper) - 1024) < 100
        assert {float(x[0] / y) for _ in range(128)} == {1.0, 1.25}
        tiny = APyFloat(0, 1, 0, 11, 3)
        huge = APyFloat(0, 1500, 0, 11, 3)
        assert {(tiny / huge).to_bits() for _ in range(128)} == {0, 1}


@pytest.mark.parametrize(("src_m", "shift"), [(2, 3), (3, 3), (5, 3), (61, 3), (61, 4)])
@pytest.mark.parametrize("dst_m", [0, 3])
def test_stoch_weighted_cast_underflow(src_m: int, shift: int, dst_m: int) -> None:
    # 2**-shift times the minimum positive value. With 61 fraction bits
    # this discards exactly 64 or 65 bits, respectively.
    value = -(2.0 ** (-6 - dst_m - shift))
    x = APyFloatArray.from_float([value] * 2048, 6, src_m)
    zero = 1 << (4 + dst_m)
    with APyFloatQuantizationContext(QuantizationMode.STOCH_WEIGHTED, seed=13):
        rounded = x.cast(4, dst_m).to_bits()
        assert set(rounded) == {zero, zero + 1}
        assert abs(rounded.count(zero + 1) - (2048 >> shift)) < 75
        assert {x[0].cast(4, dst_m).to_bits() for _ in range(128)} == {zero, zero + 1}


@pytest.mark.parametrize("m", [3, 30, 31, 61])
def test_stoch_weighted_product_underflow(m: int) -> None:
    # The exact product is 1/8 of the minimum subnormal.
    x = APyFloatArray.from_bits([1 << m] * 2048, 8, m, bias=m + 4)
    with APyFloatQuantizationContext(QuantizationMode.STOCH_WEIGHTED, seed=13):
        rounded = (x * x).to_bits()
        assert set(rounded) == {0, 1}
        assert abs(sum(rounded) - 256) < 75


@pytest.mark.parametrize("m", [3, 31, 61])
def test_stochastic_cube(m: int) -> None:
    x = APyFloat(0, 127, 1, 8, m)
    with APyFloatQuantizationContext(QuantizationMode.STOCH_EQUAL, seed=13):
        assert {(x**3).man for _ in range(128)} == {3, 4}
    tiny = APyFloat(0, 1, 0, 8, m, bias=(m + 5) // 2)
    with APyFloatQuantizationContext(QuantizationMode.STOCH_WEIGHTED, seed=13):
        assert {(tiny**3).to_bits() for _ in range(128)} == {0, 1}


def test_stoch_weighted_product_preserves_tail() -> None:
    # 1.5 * 2**-4 times 1.5 * 2**-3 is 9/16 of the minimum subnormal.
    # Replacing the discarded tail by a sticky bit would give 5/8 instead.
    x = APyFloatArray.from_float([1.5 * 2**-4] * 8192, 4, 1, bias=5)
    y = APyFloat.from_float(1.5 * 2**-3, 4, 1, bias=5)
    with APyFloatQuantizationContext(QuantizationMode.STOCH_WEIGHTED, seed=13):
        rounded = (x * y).to_bits()
    assert set(rounded) == {0, 1}
    assert abs(sum(rounded) - 4608) < 200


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


@pytest.mark.parametrize("mode", [QuantizationMode.JAM, QuantizationMode.JAM_UNBIASED])
def test_no_mantissa_jamming(mode: QuantizationMode) -> None:
    one = APyFloat.from_float(1, 4, 0)
    quarter = APyFloat.from_float(0.25, 4, 0)
    minimum = APyFloat(0, 1, 0, 4, 0)
    wider = APyFloatArray.from_float([1.0, -1.75, 2**-8], 5, 3)
    expected = APyFloatArray.from_float([1.0, -1.0, 2**-6], 4, 0)
    with APyFloatQuantizationContext(mode):
        # The implicit leading one already makes a normal significand odd.
        assert (one * one).is_identical(one)
        assert (one + quarter).is_identical(one)
        assert (one - quarter).is_identical(APyFloat(0, 6, 0, 4, 0))
        assert wider.cast(4, 0).is_identical(expected)
        assert wider[1].cast(4, 0).is_identical(-one)
        # Below the first normal, setting the retained bit promotes zero.
        assert (minimum * quarter).is_identical(minimum)


@pytest.mark.parametrize("mode", [QuantizationMode.JAM, QuantizationMode.JAM_UNBIASED])
def test_no_mantissa_cancellation(mode: QuantizationMode) -> None:
    x = APyFloatArray.from_float([1, 0], 4, 0)
    y = APyFloatArray.from_float([1, 0], 5, 0)
    exp = int(mode == QuantizationMode.JAM)
    with APyFloatQuantizationContext(mode):
        for result in (x - x, x - y):
            expected = APyFloat(0, exp, 0, result.exp_bits, 0, result.bias)
            assert result[0].is_identical(expected)
            assert result[1].is_identical(expected)


def test_no_mantissa_trn_mag_power() -> None:
    x = APyFloat.from_float(-1, 4, 0)
    with APyFloatQuantizationContext(QuantizationMode.TRN_MAG):
        assert (x**3).is_identical(x * -x)
        assert float(x**3) == -2
        assert float(x**65) == -2
        assert float(x**4) == 1
        assert (APyFloat.from_float(-2, 4, 0) ** 7).is_inf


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
