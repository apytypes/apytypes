import math
import operator
from fractions import Fraction
from itertools import permutations as perm

import pytest

from apytypes import (
    APyCFloat,
    APyFloat,
    APyFloatArray,
    APyFloatQuantizationContext,
    QuantizationMode,
)
from apytypes._apytypes import _mul


@pytest.mark.parametrize(
    "op", [operator.add, operator.sub, operator.mul, operator.truediv]
)
def test_fp8_scalar_pairs(op):
    # Compare against the array kernels, including signed zeros, subnormals,
    # infinities and every NaN payload.
    values = [APyFloat.from_bits(i, 4, 3) for i in range(256)]
    row = APyFloatArray.from_bits(range(256), 4, 3)
    expected = op(row.reshape((256, 1)), row).to_bits()
    for x, answers in zip(values, expected, strict=True):
        assert [op(x, y).to_bits() for y in values] == answers


@pytest.mark.parametrize("m", [30, 31, 32, 59, 60, 61])
def test_scalar_kernel_boundaries(m):
    # Multiplication switches after 30 fraction bits, division after 31, addition after 59.
    one = 1 << m
    x = APyFloat(0, 12, one - 1, 5, m, bias=12)
    y = APyFloat(1, 13, one // 2, 5, m, bias=12)
    pair = APyFloatArray.from_bits([x.to_bits(), y.to_bits()], 5, m, bias=12)
    for op in (operator.add, operator.sub, operator.mul, operator.truediv):
        assert op(x, y).is_identical(op(pair, pair[::-1])[0])


def test_scalar_rounding_switch():
    x = APyFloat.from_float(1.0, 4, 3)
    y = APyFloat.from_float(0.0625, 4, 3)
    assert (x + y).is_identical(x)
    with APyFloatQuantizationContext(QuantizationMode.TO_POS):
        assert x + y == 1.125
    with APyFloatQuantizationContext(QuantizationMode.STOCH_EQUAL, seed=42):
        assert {float(x + y) for _ in range(64)} == {1.0, 1.125}
    assert (x + y).is_identical(x)


@pytest.mark.parametrize(
    "op", [operator.add, operator.sub, operator.mul, operator.truediv]
)
@pytest.mark.parametrize("z", [2 + 0j, 0.3 - 1.1j])
def test_real_scalar_python_complex(op, z):
    a = APyFloat.from_float(-1.25, exp_bits=5, man_bits=3, bias=12)
    b = APyCFloat.from_complex(z, spec=a)
    assert op(a, z).is_identical(op(a, b))
    assert op(z, a).is_identical(op(b, a))


def test_scalar_subclass_dispatch():
    class Derived(APyFloat):
        def __radd__(self, other):
            return "reflected"

        def __add__(self, other):
            return NotImplemented

    x = APyFloat.from_float(1.0, 4, 3)
    y = Derived(0, 7, 0, 4, 3)
    assert x + y == "reflected"
    with pytest.raises(TypeError):
        _ = y + x
    assert (x - y).is_zero
    assert x.__add__(object()) is NotImplemented


@pytest.mark.parametrize("sign", [-1, 1])
@pytest.mark.parametrize("offset", [-1, 0, 1])
def test_scalar_exact_integer_boundary(sign, offset):
    n = sign * ((1 << 53) + offset)
    zero = APyFloat.zero(11, 60)
    assert int(APyFloat.from_float(n, 11, 60)) == n
    assert int(zero + n) == n
    assert int(n - zero) == n


def real_is_nan(fp: APyFloat | APyCFloat) -> bool:
    """
    Test if an `APyFloat` is NaN, or if the real part of an `APyCFloat` is NaN.

    Parameters
    ----------
    fp : :class:`APyFloat` or :class:`APyCFloat`
        The APyTypes floating-point number.
    """
    return fp.real.is_nan if isinstance(fp, APyCFloat) else fp.is_nan


def real_is_inf(fp: APyFloat | APyCFloat) -> bool:
    """
    Test if an `APyFloat` is inf, or if the real part of an `APyCFloat` is inf.

    Parameters
    ----------
    fp : :class:`APyFloat` or :class:`APyCFloat`
        The APyTypes floating-point number.
    """
    return fp.real.is_inf if isinstance(fp, APyCFloat) else fp.is_inf


# Negation
@pytest.mark.parametrize(
    ("apyfloat", "py_type"), [(APyFloat, float), (APyCFloat, complex)]
)
@pytest.mark.parametrize("val", [0.0, -0.0, -13.0, 13.0, float("inf"), float("-inf")])
def test_negation(apyfloat: type[APyCFloat], py_type: type[complex], val: float):
    assert py_type(-apyfloat.from_float(val, 5, 5)) == -val


# Abs
@pytest.mark.parametrize("val", [0.0, -0.0, -13.0, 13.0, float("inf"), float("-inf")])
def test_abs(val: float):
    assert float(abs(APyFloat.from_float(val, 5, 5))) == abs(float(val))


# Addition
@pytest.mark.float_add
@pytest.mark.parametrize(
    ("apyfloat", "py_type"), [(APyFloat, float), (APyCFloat, complex)]
)
@pytest.mark.parametrize("exp_bits", list(perm([5, 6, 21], 2)))
@pytest.mark.parametrize("man_bits", list(perm([5, 6, 61], 2)))
@pytest.mark.parametrize(
    ("lhs", "rhs"), list(perm([-2.75, 2.75, -2.5, 2.5, 16.5, 0], 2))
)
def test_add_representable(
    apyfloat: type[APyCFloat],
    py_type: type[complex],
    exp_bits: list[int],
    man_bits: list[int],
    lhs: float,
    rhs: float,
):
    """
    Test additions where the operands and the result is exactly representable by the
    formats.
    """
    apy_lhs = apyfloat.from_float(lhs, exp_bits=exp_bits[0], man_bits=man_bits[0])
    apy_rhs = apyfloat.from_float(rhs, exp_bits=exp_bits[1], man_bits=man_bits[1])
    assert py_type(apy_lhs + apy_rhs) == py_type(lhs + rhs)
    assert (apy_lhs + apy_rhs).exp_bits == max(exp_bits[0], exp_bits[1])
    assert (apy_lhs + apy_rhs).man_bits == max(man_bits[0], man_bits[1])


@pytest.mark.float_add
@pytest.mark.parametrize(
    "rhs",
    [
        pytest.param(APyFloat.from_float(2.5, exp_bits=5, man_bits=5), id="apyfloat"),
        pytest.param(2.5, id="python-float"),
    ],
)
def test_add_inplace(rhs: APyFloat | float):
    lhs = APyFloat.from_float(1.25, exp_bits=5, man_bits=5)
    lhs += rhs
    assert float(lhs) == 3.75


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_add_overflow(apyfloat: type[APyCFloat]):
    """Test that an addition can overflow."""
    res = apyfloat(0, 30, 3, 5, 2) + apyfloat(0, 30, 3, 5, 2)
    assert res == apyfloat(0, 31, 0, 5, 2)

    # To negative infinity
    res = apyfloat(1, 30, 3, 5, 2) + apyfloat(1, 30, 3, 5, 2)
    assert res == apyfloat(1, 31, 0, 5, 2)

    # Overflow to infinity after quantization
    res = apyfloat(0, 30, 3, 5, 2) + apyfloat(0, 27, 0, 5, 2)
    assert res == apyfloat(0, 31, 0, 5, 2)


@pytest.mark.float_add
def test_add_wide_overflow():
    # Doubling 2**15 overflows the exponent without discarding any mantissa bits.
    x = APyFloat(0, 30, 0, 5, 61)
    with APyFloatQuantizationContext(QuantizationMode.TO_ZERO):
        assert (x + x).is_identical(APyFloat(0, 30, (1 << 61) - 1, 5, 61))

    for mode in (QuantizationMode.STOCH_EQUAL, QuantizationMode.STOCH_WEIGHTED):
        with APyFloatQuantizationContext(mode):
            assert (x + x).is_identical(APyFloat(0, 31, 0, 5, 61))


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_add_subnormals(apyfloat: type[APyCFloat]):
    # Add two subnormal numbers
    res = apyfloat(0, 0, 1, 5, 3) + apyfloat(0, 0, 2, 5, 3)
    assert res.is_identical(apyfloat(0, 0, 3, 5, 3))

    # Addition of subnormal numbers resulting in normal number
    res = apyfloat(0, 0, 7, 5, 3) + apyfloat(0, 0, 1, 5, 3)
    assert res.is_identical(apyfloat(0, 1, 0, 5, 3))

    # Add subnormal to normal number
    res = apyfloat(0, 0, 1, 4, 3) + apyfloat(0, 1, 0, 4, 3)
    assert res.is_identical(apyfloat(0, 1, 1, 4, 3))

    # Add subnormal to big normal number
    res = apyfloat(0, 0, 1, 4, 3) + apyfloat(0, 7, 0, 4, 3)
    assert res.is_identical(apyfloat(0, 7, 0, 4, 3))


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("man_bits", [5, 61])
def test_add_subnormal_widening_same_bias(
    apyfloat: type[APyFloat | APyCFloat], man_bits: int
):
    lhs = apyfloat(0, 0, 1, exp_bits=5, man_bits=3)
    rhs = apyfloat(0, 0, 0, exp_bits=5, man_bits=man_bits)
    expected = apyfloat(0, 0, 1 << (man_bits - 3), exp_bits=5, man_bits=man_bits)

    assert (lhs + rhs).is_identical(expected)
    assert (rhs + lhs).is_identical(expected)


@pytest.mark.float_add
def test_add_negative_exponent_delta_short():
    for apyfloat in (APyFloat, APyCFloat):
        lhs = apyfloat(0, 2, 0, 5, 17, bias=16)
        rhs = apyfloat(0, 0, 1, 5, 17, bias=14)
        expected = apyfloat(0, 1, 2, 5, 17, bias=15)

        assert (lhs + rhs).is_identical(expected)
        assert (rhs + lhs).is_identical(expected)


@pytest.mark.float_sub
def test_sub_negative_exponent_delta_short():
    for apyfloat in (APyFloat, APyCFloat):
        lhs = apyfloat(0, 2, 0, 5, 17, bias=16)
        rhs = apyfloat(0, 0, 1, 5, 17, bias=14)
        expected = apyfloat(0, 0, (1 << 17) - 2, 5, 17, bias=15)

        assert (lhs - rhs).is_identical(expected)
        assert (rhs - lhs).is_identical(apyfloat(1, 0, (1 << 17) - 2, 5, 17, bias=15))


@pytest.mark.float_add
def test_add_negative_exponent_delta_general():
    for apyfloat in (APyFloat, APyCFloat):
        lhs = apyfloat(0, 2, 0, 5, 61, bias=16)
        rhs = apyfloat(0, 0, 1, 5, 61, bias=14)
        expected = apyfloat(0, 1, 2, 5, 61, bias=15)

        assert (lhs + rhs).is_identical(expected)
        assert (rhs + lhs).is_identical(expected)


@pytest.mark.float_sub
def test_sub_negative_exponent_delta_general():
    for apyfloat in (APyFloat, APyCFloat):
        lhs = apyfloat(0, 2, 0, 5, 61, bias=16)
        rhs = apyfloat(0, 0, 1, 5, 61, bias=14)
        expected = apyfloat(0, 0, (1 << 61) - 2, 5, 61, bias=15)
        reverse = apyfloat(1, 0, (1 << 61) - 2, 5, 61, bias=15)

        assert (lhs - rhs).is_identical(expected)
        assert (rhs - lhs).is_identical(reverse)


@pytest.mark.float_add
def test_add_larger_negative_exponent_delta():
    for apyfloat in (APyFloat, APyCFloat):
        for man_bits in (17, 61):
            lhs = apyfloat(0, 3, 0, 5, man_bits, bias=16)
            rhs = apyfloat(0, 0, 1, 5, man_bits, bias=12)
            expected = apyfloat(0, 1, 4, 5, man_bits, bias=14)

            assert (lhs + rhs).is_identical(expected)
            assert (rhs + lhs).is_identical(expected)


@pytest.mark.float_add
def test_add_nonpositive_tentative_exponent_carry():
    for apyfloat in (APyFloat, APyCFloat):
        for man_bits in (17, 61):
            lhs = apyfloat(0, 1, 1 << (man_bits - 1), 5, man_bits, bias=18)
            rhs = apyfloat(0, 0, 3 << (man_bits - 3), 5, man_bits, bias=16)
            expected = apyfloat(0, 1, 1 << (man_bits - 1), 5, man_bits, bias=17)

            assert (lhs + rhs).is_identical(expected)
            assert (rhs + lhs).is_identical(expected)


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("man_bits", [17, 61])
@pytest.mark.parametrize(
    ("lhs_bias", "rhs_bias", "result_bias"), [(14, 15, 14), (10, 15, 12)]
)
def test_add_general_aligned_cancellation_both_subnormal(
    apyfloat: type[APyFloat | APyCFloat],
    man_bits: int,
    lhs_bias: int,
    rhs_bias: int,
    result_bias: int,
):
    bias_delta = rhs_bias - lhs_bias
    lhs = apyfloat(0, 0, 1 << (man_bits - 1 - bias_delta), 5, man_bits, bias=lhs_bias)
    rhs = apyfloat(1, 0, 1 << (man_bits - 1), 5, man_bits, bias=rhs_bias)
    zero = apyfloat(0, 0, 0, 5, man_bits, bias=result_bias)

    assert (lhs + rhs).is_identical(zero)
    assert (rhs + lhs).is_identical(zero)


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("man_bits", [17, 61])
@pytest.mark.parametrize(
    ("lhs_bias", "rhs_bias", "result_bias"), [(14, 15, 14), (10, 15, 12)]
)
def test_add_general_aligned_cancellation_one_subnormal(
    apyfloat: type[APyFloat | APyCFloat],
    man_bits: int,
    lhs_bias: int,
    rhs_bias: int,
    result_bias: int,
):
    bias_delta = rhs_bias - lhs_bias
    lhs = apyfloat(0, 0, 1 << (man_bits - bias_delta), 5, man_bits, bias=lhs_bias)
    rhs = apyfloat(1, 1, 0, 5, man_bits, bias=rhs_bias)
    zero = apyfloat(0, 0, 0, 5, man_bits, bias=result_bias)

    assert (lhs + rhs).is_identical(zero)
    assert (rhs + lhs).is_identical(zero)


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("man_bits", [17, 61])
@pytest.mark.parametrize(
    ("lhs_bias", "rhs_bias", "result_bias"), [(14, 15, 14), (10, 15, 12)]
)
def test_add_general_aligned_cancellation_both_normal(
    apyfloat: type[APyFloat | APyCFloat],
    man_bits: int,
    lhs_bias: int,
    rhs_bias: int,
    result_bias: int,
):
    bias_delta = rhs_bias - lhs_bias
    lhs = apyfloat(0, 1, 1 << (man_bits - 1), 5, man_bits, bias=lhs_bias)
    rhs = apyfloat(1, 1 + bias_delta, 1 << (man_bits - 1), 5, man_bits, bias=rhs_bias)
    zero = apyfloat(0, 0, 0, 5, man_bits, bias=result_bias)

    assert (lhs + rhs).is_identical(zero)
    assert (rhs + lhs).is_identical(zero)


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("exp", [0, 3, 14, 17])
@pytest.mark.parametrize("man", [0, 14, 123])
def test_add_zero(apyfloat: type[APyCFloat], exp: int, man: int):
    num = apyfloat(0, exp, man, exp_bits=5, man_bits=7)
    zero = apyfloat(0, 0, 0, 5, 7)
    assert (_ := num + zero).is_identical(num)
    assert (_ := zero + num).is_identical(num)


@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("man", [0, 24, 123])
@pytest.mark.parametrize("exp", [0, 3, 14])
@pytest.mark.parametrize("sign", [False, True])
def test_add_inf(apyfloat: type[APyCFloat], man: int, exp: int, sign: bool):
    num = apyfloat(sign, exp, man, exp_bits=5, man_bits=7)
    inf = apyfloat(0, 0x1F, 0, exp_bits=5, man_bits=7)
    min_inf = apyfloat(0, 0x1F, 0, exp_bits=5, man_bits=7)
    assert (_ := num + inf).is_identical(inf)
    assert (_ := inf + num).is_identical(inf)
    assert (_ := min_inf + num).is_identical(min_inf)
    assert (_ := num + min_inf).is_identical(min_inf)


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("man", [0, 24, 123])
@pytest.mark.parametrize("exp", [0, 3, 14])
@pytest.mark.parametrize("sign", [False, True])
def test_add_nan(apyfloat: type[APyCFloat], man: int, exp: int, sign: bool):
    num = apyfloat(sign, exp, man, exp_bits=5, man_bits=7)
    nan = apyfloat(sign, 0x1F, 1, exp_bits=5, man_bits=7)
    assert real_is_nan(_ := num + nan)
    assert real_is_nan(_ := nan + num)


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_add_inf_nan(apyfloat: type[APyCFloat]):
    # Infinity with NaN
    for s1, s2 in ((0, 0), (0, 1), (1, 0), (1, 1)):
        assert real_is_nan(apyfloat(s1, 0x1F, 0, 5, 7) + apyfloat(s2, 0x1F, 1, 5, 7))
        assert real_is_nan(apyfloat(s1, 0x1F, 1, 5, 7) + apyfloat(s2, 0x1F, 0, 5, 7))

    # Infinity with infinity
    inf = apyfloat(0, 0x1F, 0, 5, 7)
    assert (inf + inf).is_identical(inf)
    assert real_is_nan(inf + -inf)
    assert real_is_nan(-inf + inf)
    assert (-inf + -inf).is_identical(-inf)

    # NaN with NaN
    nan = apyfloat(0, 0x1F, 1, 5, 7)
    assert real_is_nan(nan + nan)


@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_sub_mixed_bias(apyfloat: type[APyCFloat]):
    # Test that the implementation doesn't do "x.cast() - y.cast()"
    x = apyfloat(sign=0, exp=30, man=0, exp_bits=5, man_bits=2, bias=14)
    y = apyfloat(sign=0, exp=30, man=0, exp_bits=5, man_bits=2, bias=16)
    assert (_ := x - y).is_identical(
        apyfloat(sign=0, exp=30, man=2, exp_bits=5, man_bits=2, bias=15)
    )

    # Test subtraction when two numbers are equal but with different formats
    x = apyfloat(sign=0, exp=14, man=0, exp_bits=5, man_bits=2, bias=14)
    y = apyfloat(sign=0, exp=21, man=0, exp_bits=5, man_bits=2, bias=21)
    assert (_ := x - y).is_identical(
        apyfloat(sign=0, exp=0, man=0, exp_bits=5, man_bits=2, bias=17)
    )


@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("reverse_operands", [False, True])
def test_sub_mixed_bias_subnormal_residual(
    apyfloat: type[APyCFloat], reverse_operands: bool
):
    lhs = apyfloat(0, 0, 1 << 58, 5, 61, bias=14)
    rhs = apyfloat(0, 0, (1 << 60) - 2, 5, 61, bias=16)
    if reverse_operands:
        lhs, rhs = rhs, lhs

    expected = apyfloat(reverse_operands, 0, 1, 5, 61, bias=15)
    assert (lhs - rhs).is_identical(expected)


@pytest.mark.float_add
@pytest.mark.float_sub
@pytest.mark.parametrize("op", [operator.add, operator.sub])
@pytest.mark.parametrize("m", [3, 60, 61])
def test_rebias_to_exact_subnormal(op, m: int):
    x = APyFloat(0, 1, 0, 4, m, bias=9)  # 2**-8
    zero = APyFloat(0, 0, 0, 4, 2, bias=5)
    expected = APyFloat(0, 0, 1 << (m - 2), 4, m, bias=7)
    assert op(x, zero).is_identical(expected)
    xs = APyFloatArray.from_bits([x.to_bits()], 4, m, bias=9)
    assert op(xs, zero)[0].is_identical(expected)


@pytest.mark.float_add
@pytest.mark.float_sub
@pytest.mark.parametrize("op", [operator.add, operator.sub])
@pytest.mark.parametrize("m", [3, 61])
@pytest.mark.parametrize("sign", [0, 1])
def test_directed_mixed_bias_overflow(op, m: int, sign: int):
    x = APyFloat(sign, 6, 0, 3, m, bias=1)  # +/-32
    zero = APyFloat(0, 0, 0, 3, 2, bias=5)
    largest = APyFloat(sign, 6, (1 << m) - 1, 3, m, bias=3)
    toward_zero = QuantizationMode.TO_POS if sign else QuantizationMode.TO_NEG
    for mode in (QuantizationMode.TO_ZERO, toward_zero):
        with APyFloatQuantizationContext(mode):
            assert op(x, zero).is_identical(largest)


@pytest.mark.float_add
@pytest.mark.parametrize("m", [3, 60, 61])
def test_normalize_before_rebias_overflow(m: int):
    # A subnormal 1/4 at bias 0 becomes a normal value at bias 7. Its
    # unnormalized exponent would already be beyond the destination range.
    x = APyFloat(0, 0, 1 << (m - 3), 3, m, bias=0)
    zero = APyFloat(0, 0, 0, 3, m, bias=14)
    assert (x + zero).is_identical(APyFloat(0, 5, 0, 3, m, bias=7))


@pytest.mark.float_add
@pytest.mark.float_sub
@pytest.mark.parametrize("m", [6, 61])
def test_add_nonzero_rebiased_subnormals(m: int):
    # Both terms are exactly representable after aligning to the result bias.
    x = APyFloat(0, 1, 0, 4, 3, bias=9)  # 2**-8
    y = APyFloat(0, 0, 1 << (m - 6), 4, m, bias=5)  # 2**-10
    assert (x + y).is_identical(APyFloat(0, 0, 5 << (m - 4), 4, m, bias=7))
    assert (y - x).is_identical(APyFloat(1, 0, 3 << (m - 4), 4, m, bias=7))


@pytest.mark.float_add
def test_bias_intermediate_overflow():
    x = APyFloat.from_bits(0, 2, 2, bias=15)
    y = APyFloat.from_bits(0, 30, 2, bias=(1 << 29) - 1)
    assert (x + y).bias == ((16 << 28) + (1 << 29)) // 2 - 1
    with pytest.raises(OverflowError, match="exponent bias overflow"):
        _ = APyFloat.from_bits(0, 2, 2, bias=31) + y


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("man_bits", [2, 61])
def test_add_mixed_bias_overflow(apyfloat: type[APyCFloat], man_bits: int):
    """Test that a result can overflow to infinity due to a change in bias."""
    x = apyfloat(sign=0, exp=21, man=0, exp_bits=5, man_bits=man_bits, bias=5)
    y = apyfloat(sign=0, exp=0, man=0, exp_bits=5, man_bits=man_bits, bias=25)

    # Add with zero
    assert (_ := x + y).is_identical(
        apyfloat(sign=0, exp=31, man=0, exp_bits=5, man_bits=man_bits, bias=15)
    )

    # Add with zero but with larger bias difference
    y = apyfloat(sign=0, exp=0, man=0, exp_bits=5, man_bits=man_bits, bias=27)
    assert (_ := x + y).is_identical(
        apyfloat(sign=0, exp=31, man=0, exp_bits=5, man_bits=man_bits, bias=16)
    )

    # Add with small normal number
    y = apyfloat(sign=0, exp=1, man=1, exp_bits=5, man_bits=man_bits, bias=28)
    assert (_ := x + y).is_identical(
        apyfloat(sign=0, exp=31, man=0, exp_bits=5, man_bits=man_bits, bias=16)
    )

    # Add with subnormal number
    y = apyfloat(sign=0, exp=0, man=1, exp_bits=5, man_bits=man_bits, bias=28)
    assert (_ := x + y).is_identical(
        apyfloat(sign=0, exp=31, man=0, exp_bits=5, man_bits=man_bits, bias=16)
    )


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_add_double(apyfloat: type[APyCFloat]):
    """
    Some tests for sanity checking addition with binary64. This uses the faster path.
    """

    # 2.5 + 24.5 = 27.0
    x = apyfloat(sign=0, exp=1024, man=0x4000000000000, exp_bits=11, man_bits=52)
    y = apyfloat(sign=0, exp=1027, man=0x8400000000000, exp_bits=11, man_bits=52)
    res = x + y
    assert res.is_identical(
        apyfloat(sign=0, exp=1027, man=0xAC00000000000, exp_bits=11, man_bits=52)
    )

    # Add two subnormals
    x = apyfloat(sign=0, exp=0, man=23, exp_bits=11, man_bits=61)
    y = apyfloat(sign=0, exp=0, man=71, exp_bits=11, man_bits=61)
    res = x + y
    assert res.is_identical(apyfloat(sign=0, exp=0, man=94, exp_bits=11, man_bits=61))

    # Mixed formats. 1.75 + (-5) = -3.25
    x = apyfloat(sign=0, exp=7, man=6, exp_bits=4, man_bits=3)
    y = apyfloat(sign=1, exp=1025, man=0x4000000000000, exp_bits=11, man_bits=52)
    res = x + y
    assert res.is_identical(
        apyfloat(sign=1, exp=1024, man=0xA000000000000, exp_bits=11, man_bits=52)
    )

    # 1.234324 + 5.21343 = 6.447754
    # These numbers cannot be represented exactly but should be performed as the
    # following
    x = apyfloat(0, 1023, 0x3BFCA85CAAFBC, 11, 52)
    y = apyfloat(0, 1025, 0x4DA8D64D7F0ED, 11, 52)
    res = x + y
    assert res.is_identical(apyfloat(0, 1025, 0x9CA80064A9CDC, 11, 52))


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_long_add(apyfloat: type[APyCFloat]):
    """Some tests for sanity checking addition with longer formats."""
    # 2.5 + 24.5 = 27.0
    x = apyfloat(sign=0, exp=1024, man=0x4000000000000 << 8, exp_bits=11, man_bits=60)
    y = apyfloat(sign=0, exp=1027, man=0x8400000000000 << 8, exp_bits=11, man_bits=60)
    res = x + y
    assert res.is_identical(
        apyfloat(sign=0, exp=1027, man=0xAC00000000000 << 8, exp_bits=11, man_bits=60)
    )

    # Add two subnormals
    x = apyfloat(sign=0, exp=0, man=23, exp_bits=11, man_bits=61)
    y = apyfloat(sign=0, exp=0, man=71, exp_bits=11, man_bits=61)
    res = x + y
    assert res.is_identical(apyfloat(sign=0, exp=0, man=94, exp_bits=11, man_bits=61))

    # Add two subnormals that becomes a normal number
    x = apyfloat(sign=0, exp=0, man=(1 << 61) - 1, exp_bits=11, man_bits=61)
    y = apyfloat(sign=0, exp=0, man=1, exp_bits=11, man_bits=61)
    res = x + y
    assert res.is_identical(apyfloat(sign=0, exp=1, man=0, exp_bits=11, man_bits=61))

    # Mixed formats. 1.75 + (-5) = -3.25
    x = apyfloat(sign=0, exp=7, man=6, exp_bits=4, man_bits=3)
    y = apyfloat(sign=1, exp=1025, man=0x4000000000000 << 8, exp_bits=11, man_bits=60)
    res = x + y
    assert res.is_identical(
        apyfloat(sign=1, exp=1024, man=0xA000000000000 << 8, exp_bits=11, man_bits=60)
    )

    # 1.234324 + 5.21343 = 6.447754
    # These numbers cannot be represented exactly but should be performed as the following
    x = apyfloat(0, 1023, 0x3BFCA85CAAFBC << 8, 11, 60)
    y = apyfloat(0, 1025, 0x4DA8D64D7F0ED << 8, 11, 60)
    res = x + y
    assert res.is_identical(apyfloat(0, 1025, 0x9CA80064A9CDC << 8, 11, 60))

    # Test carry from addition of mantissas
    x = apyfloat(0, 1023, 1 << 59, 11, 60)
    res = x + x
    assert res.is_identical(apyfloat(0, 1024, 1 << 59, 11, 60))

    # Test carry from addition of mantissas can overflow to infinity
    x = apyfloat(0, 2046, 1 << 59, 11, 60)
    y = apyfloat(0, 2046, 1 << 59, 11, 60)
    res = x + y
    assert res.is_identical(apyfloat(0, 2047, 0, 11, 60))

    # Test carry from quantization
    x = apyfloat(0, 1023, (1 << 60) - 1, 11, 60)
    y = apyfloat(0, 1023 - 61, 0, 11, 60)  # Tie break
    res = x + y
    assert res.is_identical(apyfloat(0, 1024, 0, 11, 60))

    # Test carry from quantization can overflow to infinity
    x = apyfloat(0, 2046, (1 << 60) - 1, 11, 60)
    y = apyfloat(0, 2046 - 61, 0, 11, 60)  # Tie break
    res = x + y
    assert res.is_identical(apyfloat(0, 2047, 0, 11, 60))

    # Test subtracting infinities
    x = apyfloat(0, 2047, 0, 11, 60)
    y = apyfloat(1, 2047, 0, 11, 60)
    res = x + y
    assert real_is_nan(res)

    # Test subtracting two equal numbers
    x = apyfloat(0, 1046, 1232143, 11, 60)
    y = apyfloat(1, 1046, 1232143, 11, 60)
    res = x + y
    assert res.is_identical(apyfloat(0, 0, 0, 11, 60))


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("man", [0, 1 << 60])
def test_add_61_bit_hidden_carry(apyfloat: type[APyCFloat], man: int):
    value = apyfloat(0, 15, man, 5, 61)
    expected = apyfloat(0, 16, man, 5, 61)

    assert (value + value).is_identical(expected)


@pytest.mark.float_sub
@pytest.mark.parametrize("man_bits", [60, 61])
def test_sub_wide_sticky_below_power_of_two(man_bits: int):
    one = APyFloat(0, 127, 0, 8, man_bits)
    half_ulp = APyFloat(0, 127 - man_bits - 2, 0, 8, man_bits)
    just_above_half = APyFloat(0, half_ulp.exp, 1, 8, man_bits)
    predecessor = APyFloat(0, 126, (1 << man_bits) - 1, 8, man_bits)

    assert (one - half_ulp).is_identical(one)
    assert (one - just_above_half).is_identical(predecessor)


@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize(
    ("lhs_exp", "lhs_man", "rhs_exp", "rhs_man", "expected_exp", "expected_man"),
    [
        (16, 0, 15, (1 << 61) - 1, 0, 1 << 14),
        (1, 1, 0, 1, 1, 0),
        (1, 1, 1, 0, 0, 1),
    ],
)
def test_sub_long_normalization(
    apyfloat: type[APyCFloat],
    lhs_exp: int,
    lhs_man: int,
    rhs_exp: int,
    rhs_man: int,
    expected_exp: int,
    expected_man: int,
):
    lhs = apyfloat(0, lhs_exp, lhs_man, 5, 61)
    rhs = apyfloat(0, rhs_exp, rhs_man, 5, 61)
    expected = apyfloat(0, expected_exp, expected_man, 5, 61)

    assert (lhs - rhs).is_identical(expected)


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_add_general_zero_exponent_scaling(apyfloat: type[APyCFloat]):
    value = apyfloat(0, 1, 0, 5, 61, bias=16)
    zero = apyfloat(0, 0, 0, 5, 61, bias=14)
    expected = apyfloat(0, 0, 1 << 60, 5, 61, bias=15)

    assert (value + zero).is_identical(expected)


@pytest.mark.float_add
@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("operation", ["add", "sub"])
@pytest.mark.parametrize("exp_gap", [63, 64, 65])
def test_add_subtract_sticky_alignment_boundaries(
    apyfloat: type[APyCFloat], operation: str, exp_gap: int
):
    lhs = apyfloat(0, 100, 0, exp_bits=8, man_bits=61)
    rhs = apyfloat(0, 100 - exp_gap, 0, exp_bits=8, man_bits=61)

    result = lhs + rhs if operation == "add" else lhs - rhs
    assert result.is_identical(lhs)


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("reverse_operands", [False, True])
@pytest.mark.parametrize(
    ("lhs_man_bits", "rhs_sign", "rhs_man", "expected_man"),
    [
        (61, 0, 1 << 60, 1 << 60),
        (60, 0, 1 << 60, 1 << 60),
        (60, 1, (1 << 60) - 2, 1),
    ],
)
def test_add_subnormals_with_different_bias(
    apyfloat: type[APyCFloat],
    reverse_operands: bool,
    lhs_man_bits: int,
    rhs_sign: int,
    rhs_man: int,
    expected_man: int,
):
    lhs = apyfloat(0, 0, 1 << (lhs_man_bits - 3), 5, lhs_man_bits, bias=14)
    rhs = apyfloat(rhs_sign, 0, rhs_man, 5, 61, bias=16)
    if reverse_operands:
        lhs, rhs = rhs, lhs

    expected = apyfloat(0, 0, expected_man, 5, 61, bias=15)
    assert (lhs + rhs).is_identical(expected)


# Subtraction
# Because subtraction is implemented as 'a+(-b)', the tests for addition will also cover
# subtraction, but we still do some tests using the subtraction operator to make sure
# it's not broken.
@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("val1", [0, 1.0, -1.0, 3.75, -3.75])
@pytest.mark.parametrize("val2", [0, 1.0, -1.0, 3.75, -3.75])
def test_sub_same_exp(apyfloat: type[APyCFloat], val1: float, val2: float):
    fp1 = apyfloat.from_float(val1, 6, 5)
    fp2 = apyfloat.from_float(val2, 5, 7)
    assert (fp1 - fp2).is_identical(apyfloat.from_float(val1 - val2, 6, 7))
    assert (fp2 - fp1).is_identical(apyfloat.from_float(val2 - val1, 6, 7))


@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("val1", [0, 1.0, -1.0, 3.75, -3.75])
@pytest.mark.parametrize("val2", [0, 1.0, -1.0, 3.75, -3.75])
def test_sub_diff_exp(apyfloat: type[APyCFloat], val1: float, val2: float):
    fp1 = apyfloat.from_float(val1, 9, 5)
    fp2 = apyfloat.from_float(val2, 5, 12)
    assert (fp1 - fp2).is_identical(apyfloat.from_float(val1 - val2, 9, 12))
    assert (fp2 - fp1).is_identical(apyfloat.from_float(val2 - val1, 9, 12))


@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("t", [0, 2])
def test_sub_large_exponent_diff(apyfloat: type[APyCFloat], t: int):
    # 't' is used to test the case where the word lengths don't match

    # Exponent difference larger than 64
    b = 127
    lhs = apyfloat(sign=0, exp=2, man=6193994, exp_bits=8, man_bits=23)
    rhs = apyfloat(sign=1, exp=142 + t, man=65471, exp_bits=8, man_bits=23, bias=b + t)
    ref = apyfloat(
        sign=1, exp=142 + t // 2, man=65471, exp_bits=8, man_bits=23, bias=b + t // 2
    )
    res = lhs + rhs
    assert res.is_identical(ref)

    # Exponent difference equal to 64
    lhs = apyfloat(sign=1, exp=191, man=983040, exp_bits=8, man_bits=23)
    rhs = apyfloat(sign=1, exp=127 + t, man=57343, exp_bits=8, man_bits=23, bias=b + t)
    ref = apyfloat(
        sign=1, exp=191 + t // 2, man=983040, exp_bits=8, man_bits=23, bias=b + t // 2
    )
    res = lhs + rhs
    assert res.is_identical(ref)


@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_sub_diff_sign(apyfloat: type[APyCFloat]):
    # Subtract two numbers that have different sign
    # 12 - -4
    res = apyfloat(0, 258, 8, 9, 4) - apyfloat(1, 17, 0, 5, 14)
    assert res.is_identical(apyfloat(0, 259, 0, 9, 14))

    # -4 - 12
    res = apyfloat(1, 17, 0, 5, 14) - apyfloat(0, 258, 8, 9, 4)
    assert res.is_identical(apyfloat(1, 259, 0, 9, 14))


@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_sub_res_zero(apyfloat: type[APyCFloat]):
    # 12 - 12, same format
    res = apyfloat(0, 258, 8, 9, 4) - apyfloat(0, 258, 8, 9, 4)
    assert res.is_identical(apyfloat(0, 0, 0, 9, 4))

    # 12 - 12, different format
    res = apyfloat(0, 258, 4, 9, 3) - apyfloat(0, 258, 8, 9, 4)
    assert res.is_identical(apyfloat(0, 0, 0, 9, 4))


@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_sub_overflow(apyfloat: type[APyCFloat]):
    """Test that a subtraction can overflow."""
    assert real_is_inf(apyfloat(1, 0b11110, 1, 5, 2) - apyfloat(0, 0b11110, 3, 5, 3))


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_sub_subnormals(apyfloat: type[APyCFloat]):
    # Subtract two subnormal numbers
    res = apyfloat(0, 0, 1, 5, 3) - apyfloat(0, 0, 2, 5, 3)
    assert res.is_identical(apyfloat(1, 0, 1, 5, 3))

    # Subtraction of subnormal numbers resulting in normal number
    res = apyfloat(1, 0, 7, 5, 3) - apyfloat(0, 0, 1, 5, 3)
    assert res.is_identical(apyfloat(1, 1, 0, 5, 3))

    # Subtract subnormal from normal number
    res = apyfloat(0, 1, 0, 4, 3) - apyfloat(0, 0, 1, 4, 3)
    assert res.is_identical(apyfloat(0, 0, 7, 4, 3))

    # Subtract subnormal from big normal number
    res = apyfloat(0, 7, 0, 4, 3) - apyfloat(0, 0, 1, 4, 3)
    assert res.is_identical(apyfloat(0, 7, 0, 4, 3))


@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("exp", [0, 17])
def test_sub_zero(apyfloat: type[APyCFloat], exp: int):
    num = apyfloat(0, exp, 123, 5, 7)
    zero = apyfloat(0, 0, 0, 5, 7)
    assert (num - zero) == num
    assert (zero - num) == -num


@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("sign", [False, True])
@pytest.mark.parametrize("exp", [0, 17])
@pytest.mark.parametrize("man", [0, 123])
@pytest.mark.parametrize("exp_bits", [5, 4])
@pytest.mark.parametrize("man_bits", [6, 7])
@pytest.mark.float_sub
def test_sub_inf(
    apyfloat: type[APyCFloat],
    sign: bool,
    exp: int,
    man: int,
    exp_bits: int,
    man_bits: int,
):
    num = apyfloat(sign, exp, man, exp_bits=exp_bits, man_bits=man_bits)
    inf = apyfloat(0, 0x1F, 0, exp_bits=5, man_bits=7)
    assert (num - inf) == -inf
    assert (inf - num).is_identical(inf)
    assert (num - -inf).is_identical(inf)
    assert (-inf - num).is_identical(-inf)


@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.parametrize("sign", [False, True])
@pytest.mark.parametrize("exp", [0, 17])
@pytest.mark.parametrize("man", [0, 123])
@pytest.mark.parametrize("exp_bits", [5, 4])
@pytest.mark.parametrize("man_bits", [6, 7])
def test_sub_nan(
    apyfloat: type[APyCFloat],
    sign: bool,
    exp: int,
    man: int,
    exp_bits: int,
    man_bits: int,
):
    num = apyfloat(sign, exp, man, exp_bits=exp_bits, man_bits=man_bits)
    nan = apyfloat(0, 0x1F, 1, exp_bits=5, man_bits=7)
    assert real_is_nan(num - nan)
    assert real_is_nan(nan - num)


@pytest.mark.float_sub
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_sub_inf_nan(apyfloat: type[APyCFloat]):
    # Infinity with NaN
    assert real_is_nan(apyfloat(0, 0x1F, 0, 5, 7) - apyfloat(0, 0x1F, 1, 5, 7))
    assert real_is_nan(apyfloat(0, 0x1F, 1, 5, 7) - apyfloat(0, 0x1F, 0, 5, 7))
    assert real_is_nan(apyfloat(0, 0x1F, 1, 5, 8) - apyfloat(0, 0x1F, 0, 5, 7))

    # Infinity with infinity
    assert real_is_nan(apyfloat(0, 0x1F, 0, 5, 7) - apyfloat(0, 0x1F, 0, 5, 7))
    assert real_is_nan(apyfloat(0, 0x1F, 0, 5, 5) - apyfloat(0, 0x1F, 0, 5, 7))

    # NaN with NaN
    assert real_is_nan(apyfloat(0, 0x1F, 1, 5, 7) - apyfloat(0, 0x1F, 1, 5, 7))
    assert real_is_nan(apyfloat(0, 0x1F, 1, 5, 8) - apyfloat(0, 0x1F, 1, 5, 7))


# Multiplication
@pytest.mark.float_mul
@pytest.mark.parametrize(
    ("apyfloat", "py_type"), [(APyFloat, float), (APyCFloat, complex)]
)
@pytest.mark.parametrize("exp_bits", list(perm([6, 10, 29], 2)))
@pytest.mark.parametrize("man_bits", list(perm([8, 23, 50], 2)))
@pytest.mark.parametrize(
    ("lhs", "rhs"), list(perm([-2.75, 2.75, -2.5, 2.5, 11.5, 0], 2))
)
def test_mul_mixed(
    apyfloat: type[APyCFloat],
    py_type: type[complex],
    exp_bits: list[int],
    man_bits: list[int],
    lhs: float,
    rhs: float,
):
    """
    Test multiplications where the operands and the result is exactly representable by
    the formats.
    """
    apy_lhs = apyfloat.from_float(lhs, exp_bits=exp_bits[0], man_bits=man_bits[0])
    apy_rhs = apyfloat.from_float(rhs, exp_bits=exp_bits[1], man_bits=man_bits[1])
    apy_product = apy_lhs * apy_rhs
    assert py_type(apy_product) == py_type(lhs * rhs)
    assert apy_product.exp_bits == max(exp_bits[0], exp_bits[1])
    assert apy_product.man_bits == max(man_bits[0], man_bits[1])


@pytest.mark.float_mul
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_mul_overflow(apyfloat: type[APyCFloat]):
    """Test that a multiplication can overflow to infinity."""
    res = apyfloat(0, 0b11110, 1, 5, 2) * apyfloat(0, 0b11110, 3, 5, 3)
    assert real_is_inf(res)


@pytest.mark.float_mul
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_mul_underflow(apyfloat: type[APyCFloat]):
    """Test that a multiplication can underflow to zero."""
    assert (apyfloat(0, 1, 1, 5, 2) * apyfloat(0, 1, 3, 5, 3)).is_zero
    assert (apyfloat(0, 0, 31, 4, 5) * apyfloat(0, 0, 5, 4, 5)).is_zero
    assert (apyfloat(0, 0, 31, 4, 5) * apyfloat(0, 1, 1, 4, 5)).is_zero

    # From GH#406
    assert (apyfloat(0, 53, 32895, 8, 23) * apyfloat(1, 1, 1999049, 8, 23)).is_zero


@pytest.mark.float_mul
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_mul_with_one(apyfloat: type[APyCFloat]):
    """Test multiplication with one."""
    a = apyfloat(0, 7, 0, 4, 4)  # One
    for exp in reversed(range(15)):  # Skip nan/inf
        for man in reversed(range(16)):
            b = apyfloat(0, exp, man, 4, 4)
            res = a * b
            assert res.is_identical(b)
            res = b * a
            assert res.is_identical(b)


@pytest.mark.float_mul
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_long_mul_with_one(apyfloat: type[APyCFloat]):
    """Test long multiplication with one."""
    a = apyfloat.from_float(1.0, 10, 50)  # One
    for exp in reversed(range(1023)):  # Skip nan/inf
        for man in reversed(range(4)):  # Try subset
            b = apyfloat(0, exp, man, 10, 50)
            res = a * b
            assert res.is_identical(b)
            res = b * a
            assert res.is_identical(b)


@pytest.mark.float_mul
@pytest.mark.parametrize("man_bits", [6, 8])
def test_short_product_widening(man_bits: int) -> None:
    # Two 2-bit fractions plus two guard bits: exact fit at 6, widening at 8.
    # Rounding to the input format first would lose the low bits of the product.
    x = APyFloat.from_float(1.25, 4, 2)
    y = APyFloat.from_float(-1.75, 4, 2)
    dst = APyFloat.zero(5, man_bits)
    assert _mul(x, y, dst).is_identical(APyFloat.from_float(-2.1875, 5, man_bits))


@pytest.mark.float_mul
def test_mul_subnormal_sticky_bit():
    x = APyFloat(0, 1, (1 << 31) + 1, 8, 40)
    y = APyFloat(0, 95, 0, 8, 5)
    # Exact product in subnormal units: 256 + 1/2 + 2**-32.
    assert (x * y).to_bits() == 257
    xs = APyFloatArray.from_bits([x.to_bits()], 8, 40)
    assert (xs * y).to_bits() == [257]


@pytest.mark.float_mul
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_mul_mixed_bias(apyfloat: type[APyCFloat]):
    # Test that the implementation doesn't do "x.cast() * y.cast()"
    x = apyfloat(sign=0, exp=30, man=0, exp_bits=5, man_bits=2, bias=14)
    y = apyfloat(sign=0, exp=15, man=0, exp_bits=5, man_bits=2, bias=16)
    assert (_ := x * y).is_identical(
        apyfloat(sign=0, exp=30, man=0, exp_bits=5, man_bits=2, bias=15)
    )

    # Multiply two ones but with different formats
    x = apyfloat(sign=0, exp=14, man=0, exp_bits=5, man_bits=2, bias=14)
    y = apyfloat(sign=0, exp=21, man=0, exp_bits=5, man_bits=2, bias=21)
    assert (_ := x * y).is_identical(
        apyfloat(sign=0, exp=17, man=0, exp_bits=5, man_bits=2, bias=17)
    )


@pytest.mark.float_mul
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_mul_mixed_bias_overflow(apyfloat: type[APyCFloat]):
    """Test that a result can overflow to infinity due to a change in bias."""
    x = apyfloat(sign=0, exp=21, man=0, exp_bits=5, man_bits=2, bias=5)
    y = apyfloat(sign=0, exp=25, man=0, exp_bits=5, man_bits=2, bias=25)

    # Multiply with one
    assert (_ := x * y).is_identical(
        apyfloat(sign=0, exp=31, man=0, exp_bits=5, man_bits=2, bias=15)
    )

    # Multiply with one but with larger bias difference
    y = apyfloat(sign=0, exp=27, man=0, exp_bits=5, man_bits=2, bias=27)
    assert (_ := x * y).is_identical(
        apyfloat(sign=0, exp=31, man=0, exp_bits=5, man_bits=2, bias=16)
    )

    # Should become one
    x = apyfloat(sign=0, exp=30, man=0, exp_bits=5, man_bits=2, bias=3)
    y = apyfloat(sign=0, exp=1, man=0, exp_bits=5, man_bits=2, bias=28)
    assert (_ := x * y).is_identical(
        apyfloat(sign=0, exp=15, man=0, exp_bits=5, man_bits=2)
    )


@pytest.mark.float_mul
def test_mul_subnormal_bias_overflow():
    x = APyFloat(sign=0, exp=0, man=1, exp_bits=2, man_bits=61, bias=(1 << 32) - 1)
    y = APyFloat(sign=0, exp=1, man=0, exp_bits=2, man_bits=1, bias=0)

    with pytest.raises(OverflowError, match=r"normalize\(\): exponent bias overflow"):
        x * y


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_add_mixed_bias_underflow(apyfloat: type[APyCFloat]):
    """Test that a result can become zero due to a change in bias."""
    x = apyfloat(sign=0, exp=0, man=0, exp_bits=5, man_bits=2, bias=5)
    y = apyfloat(sign=0, exp=1, man=1, exp_bits=5, man_bits=2, bias=25)

    # Add with zero
    assert (_ := x + y).is_identical(
        apyfloat(sign=0, exp=0, man=0, exp_bits=5, man_bits=2, bias=15)
    )

    # Add with zero but with larger bias difference
    y = apyfloat(sign=0, exp=1, man=1, exp_bits=5, man_bits=2, bias=27)
    assert (_ := x + y).is_identical(
        apyfloat(sign=0, exp=0, man=0, exp_bits=5, man_bits=2, bias=16)
    )

    # Add with subnormal number
    y = apyfloat(sign=0, exp=0, man=1, exp_bits=5, man_bits=2, bias=28)
    assert (_ := x + y).is_identical(
        apyfloat(sign=0, exp=0, man=0, exp_bits=5, man_bits=2, bias=16)
    )


@pytest.mark.float_mul
@pytest.mark.parametrize(
    ("apyfloat", "py_type"), [(APyFloat, float), (APyCFloat, complex)]
)
@pytest.mark.parametrize("exp_bits", [4, 30])
@pytest.mark.parametrize("man_bits", [10, 60])
@pytest.mark.parametrize("x", [0.0, 1.0, float("inf"), float("nan")])
@pytest.mark.parametrize("y", [0.0, 1.0, float("inf"), float("nan")])
@pytest.mark.parametrize("sign_x", [1, -1])
@pytest.mark.parametrize("sign_y", [1, -1])
def test_mul_special_cases(
    apyfloat: type[APyCFloat],
    py_type: type[complex],
    exp_bits: int,
    man_bits: int,
    x: float,
    y: float,
    sign_x: int,
    sign_y: int,
):
    """
    Test the special cases for multiplication. String assertions make sure that
    'nan' == 'nan'
    holds true, which is not the case for floating-points in general.
    """
    signed_x = sign_x * x
    signed_y = sign_y * y
    a = apyfloat.from_float(signed_x, exp_bits=exp_bits, man_bits=man_bits)
    b = apyfloat.from_float(signed_y, exp_bits=exp_bits, man_bits=man_bits)
    assert str(py_type(a * b)) == str(py_type(signed_x) * py_type(signed_y))


@pytest.mark.float_mul
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_mul_short_subnormal(apyfloat: type[APyCFloat]):
    x = apyfloat(sign=0, exp=0, man=11, exp_bits=4, man_bits=9)
    y = apyfloat(sign=0, exp=5, man=50, exp_bits=5, man_bits=10)
    res = x * y
    assert res.is_identical(apyfloat(sign=0, exp=0, man=6, exp_bits=5, man_bits=10))

    x = apyfloat(sign=0, exp=1, man=10, exp_bits=4, man_bits=10)
    y = apyfloat(sign=0, exp=1, man=20, exp_bits=4, man_bits=10)
    res = x * y
    assert res.is_identical(apyfloat(sign=0, exp=0, man=16, exp_bits=4, man_bits=10))

    x = apyfloat(sign=0, exp=1, man=10, exp_bits=5, man_bits=15)
    y = apyfloat(sign=0, exp=1, man=20, exp_bits=5, man_bits=15)
    res = x * y
    assert res.is_identical(apyfloat(sign=0, exp=0, man=2, exp_bits=5, man_bits=15))

    x = apyfloat(0, 3, 10, 4, 10)
    y = apyfloat(0, 4, 10, 4, 10)
    res = x * y
    assert res.is_identical(apyfloat(sign=0, exp=0, man=522, exp_bits=4, man_bits=10))

    # 2.0 x subn
    res = apyfloat(0, 8, 0, 4, 3) * apyfloat(0, 0, 1, 4, 3)
    assert res.is_identical(apyfloat(0, 0, 2, 4, 3))

    res = apyfloat(0, 8, 0, 4, 3) * apyfloat(0, 0, 2, 4, 3)
    assert res.is_identical(apyfloat(0, 0, 4, 4, 3))

    # 4.0 x subn
    res = apyfloat(0, 9, 0, 4, 3) * apyfloat(0, 0, 1, 4, 3)
    assert res.is_identical(apyfloat(0, 0, 4, 4, 3))

    # subnormal becoming normal
    res = apyfloat(0, 10, 0, 4, 3) * apyfloat(0, 0, 1, 4, 3)
    assert res.is_identical(apyfloat(0, 1, 0, 4, 3))

    # 0.5 x subn
    res = apyfloat(0, 6, 0, 4, 3) * apyfloat(0, 0, 4, 4, 3)
    assert res.is_identical(apyfloat(0, 0, 2, 4, 3))

    # 0.25 x subn
    res = apyfloat(0, 5, 0, 4, 3) * apyfloat(0, 0, 4, 4, 3)
    assert res.is_identical(apyfloat(0, 0, 1, 4, 3))

    # 0.125 x subn
    res = apyfloat(0, 4, 0, 4, 3) * apyfloat(0, 0, 4, 4, 3)
    assert res.is_identical(apyfloat(0, 0, 0, 4, 3))

    # Two normal numbers that generate carry, but with subnormal result
    a = apyfloat(sign=1, exp=2, man=957, exp_bits=5, man_bits=10)
    b = apyfloat(sign=0, exp=12, man=1015, exp_bits=5, man_bits=10)
    res = a * b
    assert res.is_identical(apyfloat(sign=1, exp=0, man=986, exp_bits=5, man_bits=10))


@pytest.mark.float_mul
@pytest.mark.parametrize(
    ("apyfloat", "py_type"), [(APyFloat, float), (APyCFloat, complex)]
)
def test_long_mul(apyfloat: type[APyCFloat], py_type: type[complex]):
    x = apyfloat(sign=0, exp=3, man=22, exp_bits=4, man_bits=7)
    y = apyfloat(sign=1, exp=32763, man=813782734503116, exp_bits=16, man_bits=52)
    assert x * y == apyfloat.from_float(
        py_type(x) * py_type(y), exp_bits=16, man_bits=52
    )

    x = apyfloat.from_float(5200, exp_bits=17, man_bits=52)
    assert x * y == apyfloat.from_float(
        py_type(x) * py_type(y), exp_bits=17, man_bits=52
    )
    x = apyfloat(sign=0, exp=3, man=122, exp_bits=4, man_bits=7)
    res = x * y
    assert res.is_identical(
        apyfloat(sign=1, exp=32760, man=689156585396703, exp_bits=16, man_bits=52)
    )
    x = apyfloat(sign=0, exp=3, man=2**20 - 1, exp_bits=4, man_bits=20)
    y = apyfloat(sign=0, exp=32760, man=2**50 - 1, exp_bits=16, man_bits=50)
    res = x * y
    assert res.is_identical(
        apyfloat(sign=0, exp=32757, man=1125898833100799, exp_bits=16, man_bits=50)
    )
    x = apyfloat(sign=0, exp=0, man=11, exp_bits=4, man_bits=9)
    y = apyfloat(sign=0, exp=5, man=50, exp_bits=16, man_bits=50)
    res = x * y
    assert res.is_identical(
        apyfloat(sign=0, exp=0, man=6047313952768, exp_bits=16, man_bits=50)
    )
    x = apyfloat(sign=0, exp=0, man=11, exp_bits=4, man_bits=20)
    y = apyfloat(sign=0, exp=5, man=50, exp_bits=16, man_bits=50)
    res = x * y
    assert res.is_identical(
        apyfloat(sign=0, exp=0, man=2952790016, exp_bits=16, man_bits=50)
    )

    x = apyfloat(sign=0, exp=1020, man=11, exp_bits=10, man_bits=9)
    y = apyfloat(sign=0, exp=4090, man=50, exp_bits=12, man_bits=50)
    res = x * y
    assert res.is_identical(apyfloat(sign=0, exp=4095, man=0, exp_bits=12, man_bits=50))
    x = apyfloat(sign=0, exp=1, man=10, exp_bits=4, man_bits=40)
    y = apyfloat(sign=0, exp=1, man=20, exp_bits=4, man_bits=40)
    res = x * y
    assert res.is_identical(
        apyfloat(sign=0, exp=0, man=17179869184, exp_bits=4, man_bits=40)
    )

    # Test that quantization can generate carry
    # The mantissa product will be very close to 2 and thus round up
    x = apyfloat(sign=0, exp=1023, man=4503599627370494, exp_bits=11, man_bits=52)
    y = apyfloat(sign=0, exp=1023, man=1, exp_bits=11, man_bits=52)
    res = x * y
    assert res.is_identical(apyfloat(sign=0, exp=1024, man=0, exp_bits=11, man_bits=52))

    # Check that multiplication can overflow
    x = apyfloat(sign=0, exp=2000, man=4503599627370494, exp_bits=11, man_bits=60)
    y = apyfloat(sign=0, exp=2000, man=66454545455555, exp_bits=11, man_bits=60)
    res = x * y
    assert res.is_identical(apyfloat(sign=0, exp=2047, man=0, exp_bits=11, man_bits=60))

    # Subnormal becoming normal after quantization
    x = apyfloat(
        sign=0, exp=0, man=4503599627370495, exp_bits=11, man_bits=52
    )  # (2.22507e-308)
    y = apyfloat(
        sign=0, exp=1023, man=1, exp_bits=11, man_bits=52
    )  # Slightly larger than 1
    res = x * y
    assert res.is_identical(apyfloat(sign=0, exp=1, man=0, exp_bits=11, man_bits=52))


@pytest.mark.float_div
@pytest.mark.parametrize(
    ("apyfloat", "py_type"), [(APyFloat, float), (APyCFloat, complex)]
)
@pytest.mark.parametrize("exp_bits", list(perm([5, 8, 29], 2)))
@pytest.mark.parametrize("man_bits", list(perm([5, 8, 50], 2)))
@pytest.mark.parametrize(("lhs", "rhs"), list(perm([4.5, -4.5, 1.125, -1.125], 2)))
def test_div_mixed_formats(
    apyfloat: type[APyCFloat],
    py_type: type[complex],
    exp_bits: list[int],
    man_bits: list[int],
    lhs: float,
    rhs: float,
):
    """
    Test division where the operands and the result is exactly representable by the
    formats.
    """
    a = apyfloat.from_float(lhs, exp_bits=exp_bits[0], man_bits=man_bits[0])
    b = apyfloat.from_float(rhs, exp_bits=exp_bits[1], man_bits=man_bits[1])
    div_res = a / b
    assert py_type(div_res) == py_type(lhs) / py_type(rhs)
    assert div_res.exp_bits == max(exp_bits[0], exp_bits[1])
    assert div_res.man_bits == max(man_bits[0], man_bits[1])


@pytest.mark.float_div
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_div_overflow(apyfloat: type[APyCFloat]):
    """Test that a division can overflow to infinity."""
    assert real_is_inf(apyfloat(0, 30, 1, 5, 2) / apyfloat(0, 1, 3, 5, 2))
    assert real_is_inf(apyfloat(0, 30, 1, 5, 2) / apyfloat(0, 0, 3, 5, 2))


@pytest.mark.float_div
def test_div_overflow_rounding():
    x = APyFloat(1, 14, 0, 4, 3)  # -128
    half = APyFloat(0, 6, 0, 4, 3)
    with APyFloatQuantizationContext(QuantizationMode.STOCH_WEIGHTED):
        assert (x / half).is_identical(APyFloat(1, 15, 0, 4, 3))
    with APyFloatQuantizationContext(QuantizationMode.TO_ZERO):
        assert (x / half).is_identical(APyFloat(1, 14, 7, 4, 3))


@pytest.mark.float_div
def test_div_stoch_weighted_subnormal_promotion():
    # The quotient is halfway between the largest subnormal and smallest normal.
    x = APyFloat(0, 1, 7, 4, 3)
    two = APyFloat(0, 8, 0, 4, 3)
    with APyFloatQuantizationContext(QuantizationMode.STOCH_WEIGHTED, seed=42):
        assert {(x / two).to_bits() for _ in range(64)} == {0x07, 0x08}


@pytest.mark.float_div
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_div_underflow(apyfloat: type[APyCFloat]):
    """Test that a division can underflow to zero."""
    assert (apyfloat(0, 1, 3, 5, 2) / apyfloat(1, 30, 3, 5, 2)) == 0
    assert (apyfloat(0, 0, 3, 5, 2) / apyfloat(1, 30, 3, 5, 2)) == 0


@pytest.mark.float_div
@pytest.mark.parametrize(("apyfloat", "py_type"), [(APyFloat, float)])
@pytest.mark.parametrize("x", [0.0, 1.0, float("inf"), float("nan")])
@pytest.mark.parametrize("y", [0.0, 1.0, float("inf"), float("nan")])
@pytest.mark.parametrize("sign_x", [1, -1])
@pytest.mark.parametrize("sign_y", [1, -1])
def test_div_special_cases(
    apyfloat: type[APyCFloat],
    py_type: type[complex],
    x: float,
    y: float,
    sign_x: int,
    sign_y: int,
):
    """
    Test the special cases for division.

    Complex-valued floating-point numbers need special treatment and are tested in:
    'lib/apycfloat/test_arithmetic.py'
    """
    signed_x = sign_x * x
    signed_y = sign_y * y
    num = apyfloat.from_float(signed_x, exp_bits=4, man_bits=4)
    den = apyfloat.from_float(signed_y, exp_bits=4, man_bits=4)
    s = str(num / den)
    try:
        assert s == str(
            apyfloat.from_float(py_type(signed_x) / py_type(signed_y), 4, 4)
        )
    except ZeroDivisionError:
        if signed_x == 0 or math.isnan(signed_x):
            ref = "nan"
        else:
            result_sign = math.copysign(1.0, signed_x) * math.copysign(1.0, signed_y)
            ref = str(math.copysign(float("inf"), result_sign))
        assert s == ref


@pytest.mark.float_div
@pytest.mark.parametrize("m", [3, 10, 31, 32, 52, 61])
def test_div_normal_rounding(m):
    one = 1 << m
    # 1 / 1.5 normalizes before division. The rounding direction alternates
    # with precision, and the shifted numerator occupies 64 bits at m = 31.
    x = APyFloat(1, 12, 0, 5, m, bias=12)
    y = APyFloat(0, 12, one // 2, 5, m, bias=12)
    expected = APyFloat(1, 11, (4 * one + 1) // 3 - one, 5, m, bias=12)
    assert (x / y).is_identical(expected)

    # Normal inputs can still produce halfway subnormals. Round to even in
    # both directions, including a carry into the smallest normal.
    two = APyFloat(0, 13, 0, 5, m, bias=12)
    for man, exp, rounded in [(1, 0, one // 2), (3, 0, one // 2 + 2), (one - 1, 1, 0)]:
        x = APyFloat(0, 1, man, 5, m, bias=12)
        assert (x / two).is_identical(APyFloat(0, exp, rounded, 5, m, bias=12))


@pytest.mark.float_div
@pytest.mark.parametrize(
    ("numerator_bits", "denominator_bits"),
    [(31, 31), (32, 31), (32, 32), (33, 31), (61, 2), (52, 52), (61, 61)],
)
def test_div_scaled_numerator_word_boundary(numerator_bits: int, denominator_bits: int):
    # Exercise scaled numerators from one full word up to the 124-bit maximum.
    # Pick x one ulp below y so the quotient must be normalized to just below 1.
    y = APyFloat(0, 7, (1 << denominator_bits) - 1, 4, denominator_bits)
    x_man = (y.man << (numerator_bits - denominator_bits)) - 1
    x = APyFloat(0, 7, x_man, 4, numerator_bits)
    assert (x / y).is_identical(
        APyFloat(0, 6, (1 << numerator_bits) - 1, 4, numerator_bits)
    )


@pytest.mark.float_div
@pytest.mark.parametrize("numerator_bits", [59, 58, 57, 0])
def test_div_wide_numerator_shift(numerator_bits: int):
    # 1 / 1.5 with a scaled-numerator shift of 63, 64, 65, or 122.
    x = APyFloat(0, 7, 0, 4, numerator_bits)
    y = APyFloat(0, 7, 1 << 60, 4, 61)
    significand = ((4 << 61) + 1) // 3  # round (4/3) * 2**61 to nearest
    assert (x / y).is_identical(APyFloat(0, 6, significand - (1 << 61), 4, 61))


@pytest.mark.float_div
def test_div_mixed_width_sticky_bit():
    x = APyFloat.from_float(1, 4, 2)
    y = APyFloat.from_float(101 / 64, 4, 61)
    # 64/101 has unbiased exponent -1.
    expected = round(Fraction(64, 101) * (1 << 62)) - (1 << 61)
    assert (x / y).is_identical(APyFloat(0, 6, expected, 4, 61))
    ys = APyFloatArray.from_bits([y.to_bits()] * 2, 4, 61)
    assert (x / ys).to_bits() == [(6 << 61) + expected] * 2


@pytest.mark.float_div
def test_div_wide_denominator_rounding():
    # In result units this is 2**62 - 2 + 2/(2**61 + 1). The tail rounds up.
    x = APyFloat(0, 7, 0, 4, 2)
    y = APyFloat(0, 7, 1, 4, 61)
    with APyFloatQuantizationContext(QuantizationMode.TO_POS):
        assert (x / y).is_identical(APyFloat(0, 6, (1 << 61) - 1, 4, 61))


@pytest.mark.float_div
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_div_with_one(apyfloat: type[APyCFloat]):
    """Test division with one."""
    a = apyfloat(0, 7, 0, 4, 4)  # One
    for exp in reversed(range(15)):  # Skip nan/inf
        for man in reversed(range(16)):
            b = apyfloat(0, exp, man, 4, 4)
            res = b / a
            assert res.is_identical(b)


@pytest.mark.float_mul
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_long_div_with_one(apyfloat: type[APyCFloat]):
    """Test long division with one."""
    a = apyfloat.from_float(1.0, 10, 50)  # One
    for exp in reversed(range(1023)):  # Skip nan/inf
        for man in reversed(range(4)):  # Try subset
            b = apyfloat(0, exp, man, 10, 50)
            res = b / a
            assert res.is_identical(b)


@pytest.mark.float_div
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_subnormal_div(apyfloat: type[APyCFloat]):
    # Subnormal divided by 1
    # Related to https://github.com/apytypes/apytypes/issues/235
    x = apyfloat(sign=0, exp=0, man=1, exp_bits=4, man_bits=7)
    y = apyfloat(sign=0, exp=7, man=0, exp_bits=4, man_bits=7)
    res = x / y
    assert res.is_identical(x)

    x = apyfloat(sign=0, exp=0, man=1, exp_bits=11, man_bits=60)
    res = x / y
    assert res.is_identical(x)

    # More test cases to be added


@pytest.mark.float_div
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_subnormal_quant_div(apyfloat: type[APyFloat]):
    """Subnormal becoming normal after quantization."""
    res = apyfloat(sign=0, exp=1, man=1023, exp_bits=5, man_bits=10) / apyfloat(
        sign=0, exp=16, man=0, exp_bits=5, man_bits=10
    )
    assert res.is_identical(apyfloat(sign=0, exp=1, man=0, exp_bits=5, man_bits=10))

    # -2 / -8.98847e+307
    res = apyfloat(
        sign=1, exp=1023, man=4503599627370495, exp_bits=11, man_bits=52
    ) / apyfloat(sign=1, exp=2046, man=0, exp_bits=11, man_bits=52)
    assert res == apyfloat(sign=0, exp=1, man=0, exp_bits=11, man_bits=52)


@pytest.mark.float_div
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_long_div(apyfloat: type[APyCFloat]):
    # Division between two long formats
    x = apyfloat(sign=0, exp=1036, man=1123081534184704, exp_bits=11, man_bits=52)
    y = apyfloat(sign=1, exp=1031, man=178161345727614, exp_bits=11, man_bits=52)
    res = x / y
    assert res == apyfloat(
        sign=1, exp=1028, man=908961869920955, exp_bits=11, man_bits=52
    )

    # Test that division can underflow
    x = apyfloat(sign=0, exp=1, man=1123081534184704, exp_bits=11, man_bits=52)
    y = apyfloat(sign=1, exp=1078, man=178161345727614, exp_bits=11, man_bits=52)
    res = x / y
    assert res == apyfloat(sign=1, exp=0, man=0, exp_bits=11, man_bits=52)

    # Test that division can overflow
    x = apyfloat(sign=0, exp=1, man=1123081534184704, exp_bits=11, man_bits=52)
    y = apyfloat(sign=1, exp=1078, man=178161345727614, exp_bits=11, man_bits=52)
    res = y / x
    assert res == apyfloat(sign=1, exp=2047, man=0, exp_bits=11, man_bits=52)

    # Test division with mixed formats
    x = apyfloat(sign=0, exp=7, man=2, exp_bits=4, man_bits=3)
    y = apyfloat(sign=1, exp=1025, man=1970324836974592, exp_bits=11, man_bits=52)
    res = x / y
    assert res == apyfloat(
        sign=1, exp=1020, man=3328747550665149, exp_bits=11, man_bits=52
    )

    # Test division with 1
    x = apyfloat(sign=0, exp=0, man=1, exp_bits=14, man_bits=59)
    y = apyfloat(sign=0, exp=1023, man=0, exp_bits=11, man_bits=59)
    res = x / y
    assert res.is_identical(x)

    # Quantization should round x.man to 2 with division with 2
    x = apyfloat(sign=0, exp=0, man=3, exp_bits=14, man_bits=59)
    y = apyfloat(sign=0, exp=1024, man=0, exp_bits=11, man_bits=59)
    res = x / y
    assert res.is_identical(apyfloat(sign=0, exp=0, man=2, exp_bits=14, man_bits=59))


@pytest.mark.float_div
@pytest.mark.parametrize("apyfloat", [APyFloat])
def test_div_mixed_bias(apyfloat: type[APyFloat]):
    """
    Test that the implementation doesn't do `x.cast() / y.cast()`
    NOTE: For now, this does not hold true for `APyCFloat` which does exactly that...
    """
    x = apyfloat(sign=0, exp=30, man=0, exp_bits=5, man_bits=2, bias=4)
    y = apyfloat(sign=0, exp=30, man=0, exp_bits=5, man_bits=2, bias=8)
    assert (_ := x / y).is_identical(
        apyfloat(sign=0, exp=10, man=0, exp_bits=5, man_bits=2, bias=6)
    )


@pytest.mark.float_mul
@pytest.mark.parametrize("apyfloat", [APyFloat])
def test_div_mixed_bias_overflow(apyfloat: type[APyCFloat]):
    """
    Test that a result can overflow to infinity due to a change in bias.
    NOTE: For now, this does not hold true for `APyCFloat` since: `x.cast() / y.cast()`
    """
    x = apyfloat(sign=0, exp=21, man=0, exp_bits=5, man_bits=2, bias=5)
    y = apyfloat(sign=0, exp=25, man=0, exp_bits=5, man_bits=2, bias=25)

    # Divide with one
    assert (_ := x / y).is_identical(
        apyfloat(sign=0, exp=31, man=0, exp_bits=5, man_bits=2, bias=15)
    )

    # Divide with one but with larger bias difference
    y = apyfloat(sign=0, exp=27, man=0, exp_bits=5, man_bits=2, bias=27)
    assert (_ := x / y).is_identical(
        apyfloat(sign=0, exp=31, man=0, exp_bits=5, man_bits=2, bias=16)
    )


@pytest.mark.float_add
@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_div_mixed_bias_underflow(apyfloat: type[APyCFloat]):
    """Test that a result can become zero due to a change in bias."""
    x = apyfloat(sign=0, exp=1, man=1, exp_bits=5, man_bits=2, bias=25)
    y = apyfloat(sign=0, exp=5, man=0, exp_bits=5, man_bits=2, bias=5)

    # Divide with one
    assert (_ := x / y).is_identical(
        apyfloat(sign=0, exp=0, man=0, exp_bits=5, man_bits=2, bias=15)
    )

    # Divide with one but with larger bias difference
    x = apyfloat(sign=0, exp=1, man=1, exp_bits=5, man_bits=2, bias=30)
    assert (_ := x / y).is_identical(
        apyfloat(sign=0, exp=0, man=0, exp_bits=5, man_bits=2, bias=17)
    )


# Power
@pytest.mark.float_pow
def test_issue_253():
    # Smoke test for carry not being handled correctly in fast path
    # https://github.com/apytypes/apytypes/issues/253
    a = APyFloat(0, 510, 2**16 - 1, 10, 16)
    res = a**2
    ref = a * a
    assert res.is_identical(ref)

    # Test a larger normalization
    a = APyFloat(0, 15, 3, 5, 2)
    res = a**6
    assert res.is_identical(APyFloat(sign=0, exp=19, man=3, exp_bits=5, man_bits=2))


def test_not_implemented_yet_power_apyfloat():
    with pytest.raises(ValueError, match="Not implemented"):
        APyFloat(0, 5, 4, 4, 7) ** APyFloat(0, 5, 4, 4, 7)


@pytest.mark.float_pow
def test_power():
    """General tests of the power function."""
    assert APyFloat.from_float(4.5, 8, 10) ** 2 == APyFloat.from_float(4.5**2, 8, 10)
    assert APyFloat.from_float(-4.5, 8, 10) ** 3 == APyFloat.from_float(
        (-4.5) ** 3, 8, 10
    )
    assert APyFloat.from_float(-8.125, 8, 10) ** 4 == APyFloat.from_float(
        (-8.125) ** 4, 8, 10
    )
    # 1/sqrt(2)
    a = APyFloat(sign=0, exp=510, man=27146, exp_bits=10, man_bits=16)
    res = a**2
    assert res.is_identical(APyFloat(sign=0, exp=510, man=0, exp_bits=10, man_bits=16))
    res = a**4
    assert res.is_identical(APyFloat(sign=0, exp=509, man=0, exp_bits=10, man_bits=16))

    # sqrt(2)
    a = APyFloat(sign=0, exp=511, man=1865452045155277, exp_bits=10, man_bits=52)
    res = a**2
    assert res.is_identical(APyFloat(sign=0, exp=512, man=1, exp_bits=10, man_bits=52))

    # Cube root of three
    a = APyFloat(sign=0, exp=511, man=1116352409, exp_bits=10, man_bits=32)
    res = a**3
    assert res.is_identical(APyFloat(sign=0, exp=512, man=0, exp_bits=10, man_bits=32))

    # Test identity
    a = APyFloat(sign=0, exp=511, man=1116352409, exp_bits=10, man_bits=32)
    res = a**1
    assert res.is_identical(a)


@pytest.mark.float_pow
def test_power_subnormal_res():
    """Test that the result can become a subnormal number."""
    a = APyFloat(0, 7, 0, 5, 2)  # 2**-8
    res = a**2
    assert res.is_identical(APyFloat(0, 0, 1, 5, 2))

    # Same test but with many mantissa bits in relation to exponent bits
    a = APyFloat(0, 7, 0, 5, 20)  # 2**-8
    res = a**2
    assert res.is_identical(APyFloat(0, 0, 1 << 18, 5, 20))

    # Similar test but with long format
    a = APyFloat(0, 486, 0, 11, 52)
    res = a**2
    assert res.is_identical(APyFloat(0, 0, 1, 11, 52))

    a = APyFloat(0, 488, 0, 11, 52)
    res = a**2
    assert res.is_identical(APyFloat(0, 0, 16, 11, 52))


@pytest.mark.xfail
@pytest.mark.float_pow
def test_negative_power():
    """Test the power function with negative exponent."""
    assert APyFloat.from_float(4.5, 8, 10) ** -2 == APyFloat.from_float(4.5**-2, 8, 10)
    assert APyFloat.from_float(-4.5, 8, 10) ** -3 == APyFloat.from_float(
        (-4.5) ** -3, 8, 10
    )
    assert APyFloat.from_float(-8.125, 8, 10) ** -4 == APyFloat.from_float(
        (-8.125) ** -4, 8, 10
    )


@pytest.mark.float_pow
def test_long_power():
    """Test the power function with long format."""
    res = APyFloat.from_float(4.5, 11, 52) ** 2
    assert res.is_identical(APyFloat.from_float(4.5**2, 11, 52))

    res = APyFloat.from_float(-4.5, 11, 52) ** 3
    assert res.is_identical(APyFloat.from_float((-4.5) ** 3, 11, 52))

    res = APyFloat.from_float(-8.125, 11, 52) ** 4
    assert res.is_identical(APyFloat.from_float((-8.125) ** 4, 11, 52))

    # Test carry
    res = APyFloat.from_float(1.75, 11, 52) ** 3
    assert res.is_identical(APyFloat.from_float(1.75**3, 11, 52))

    # Test carry from quantization
    res = (
        APyFloat(
            sign=0, exp=1023, man=(932726022577638 << 2) | 1, exp_bits=11, man_bits=53
        )
        ** 2
    )
    assert res.is_identical(APyFloat(0, 1024, 0, 11, 53))

    # Test overflow
    # Related to https://github.com/apytypes/apytypes/issues/288
    res = APyFloat(0, 30, 1, 5, 60) ** 2
    assert res.is_identical(APyFloat(0, 31, 0, 5, 60))
    res = APyFloat(0, 30, 1, 5, 60) ** 1000
    assert res.is_identical(APyFloat(0, 31, 0, 5, 60))

    # Test underflow
    res = APyFloat(1, 0, 1, 5, 60) ** 1000
    assert res.is_identical(APyFloat(0, 0, 0, 5, 60))

    # Test identity
    a = APyFloat(sign=0, exp=511, man=1116352409, exp_bits=20, man_bits=61)
    res = a**1
    assert res.is_identical(a)


@pytest.mark.xfail
@pytest.mark.float_pow
def test_negative_long_power():
    """Test the power function with long format and negative exponent."""
    assert APyFloat.from_float(4.5, 11, 52) ** -2 == APyFloat.from_float(
        4.5**-2, 11, 52
    )
    assert APyFloat.from_float(-4.5, 11, 52) ** -3 == APyFloat.from_float(
        (-4.5) ** -3, 11, 52
    )
    assert APyFloat.from_float(-8.125, 11, 52) ** -4 == APyFloat.from_float(
        (-8.125) ** -4, 11, 52
    )


@pytest.mark.float_pow
def test_power_overflow():
    """Test that the power function can overflow to infinity."""
    res = APyFloat(0, 30, 1, 5, 4) ** 2
    assert res.is_identical(APyFloat(0, 31, 0, 5, 4))
    # Related to https://github.com/apytypes/apytypes/issues/288
    res = APyFloat(1, 30, 1, 5, 4) ** 1001
    assert res.is_identical(APyFloat(1, 31, 0, 5, 4))


@pytest.mark.float_pow
def test_power_underflow():
    """Test that the power function can underflow to zero."""
    res = APyFloat(1, 1, 1, 5, 2) ** 3
    assert res.is_identical(APyFloat(1, 0, 0, 5, 2))
    res = APyFloat(0, 0, 1, 5, 2) ** 2
    assert res.is_identical(APyFloat(0, 0, 0, 5, 2))


@pytest.mark.float_pow
@pytest.mark.parametrize(
    ("x", "n", "test_exp"),
    [
        # 1 if x is not a signaling NaN
        ("'inf'", "0", 1.0),
        ("'-inf'", "0", 1.0),
        ("0.0", "0", 1.0),
        ("-0.0", "0", 1.0),
        ("'nan'", "0", float("nan")),
        # pown (+-0, n) is +-inf for odd n < 0
        ("0.0", "-1", float("inf")),
        ("-0.0", "-3", float("-inf")),
        # pown (+-0, n) is +inf for even n < 0
        ("0.0", "-2", float("inf")),
        ("-0.0", "-4", float("inf")),
        # pown (+-0, n) is +0 for even n > 0
        ("0.0", "2", 0.0),
        ("-0.0", "4", 0.0),
        # pown (+-0, n) is +-0 for odd n > 0
        ("0.0", "3", 0.0),
        ("-0.0", "1", -0.0),
        # pown (+inf, n) is +inf for n > 0
        ("'inf'", "3", float("inf")),
        # pown (-inf, n) is -inf for odd n > 0
        ("'-inf'", "3", float("-inf")),
        # pown (-inf, n) is +inf for even n > 0
        ("'-inf'", "2", float("inf")),
        # pown (+inf, n) is +0 for n < 0
        ("'inf'", "-2", 0.0),
        # pown (-inf, n) is -0 for odd n < 0
        ("'-inf'", "-3", -0.0),
        # pown (-inf, n) is +0 for even n < 0
        ("'-inf'", "-4", 0.0),
    ],
)
def test_power_special_cases(x, n, test_exp):
    """Test the special cases for the power function."""
    if n[0] == "-":
        pytest.skip(
            "Skip tests with negative powers as the function currently throws, see https://github.com/apytypes/apytypes/issues/191."
        )

    if str(test_exp) == "nan":
        assert eval(f"(APyFloat.from_float(float({x}), 9, 7)**{n}).is_nan")
    else:
        assert eval(f"float(APyFloat.from_float(float({x}), 9, 7)**{n})") == test_exp


@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.float_add
def test_sum(apyfloat: type[APyCFloat]):
    s = [apyfloat.from_float(0.3, 2, 5), apyfloat.from_float(0.7, 4, 7)]
    assert sum(s).is_identical(s[0] + s[1])


@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
@pytest.mark.float_mul
def test_prod(apyfloat: type[APyCFloat]):
    s = [apyfloat.from_float(0.3, 2, 5), apyfloat.from_float(0.7, 4, 7)]
    assert math.prod(s).is_identical(s[0] * s[1])


def test_binary_logic():
    a = APyFloat(1, 3, 7, 3, 4)
    b = APyFloat(1, 5, 9, 3, 4)
    c = APyFloat(0, 7, 19, 4, 5)
    d = APyFloat.from_float(float("nan"), 5, 6)

    assert (a & b).is_identical(APyFloat(1, 1, 1, 3, 4))
    assert (a | b).is_identical(APyFloat(1, 7, 15, 3, 4))
    assert (a ^ b).is_identical(APyFloat(0, 6, 14, 3, 4))
    assert (~a).is_identical(APyFloat(0, 4, 8, 3, 4))
    assert (a & c).is_identical(APyFloat(0, 7, 2, 4, 5))
    assert (a | c).is_identical(APyFloat(1, 7, 31, 4, 5))
    assert (a ^ c).is_identical(APyFloat(1, 0, 29, 4, 5))
    assert (a & d).is_identical(APyFloat(0, 15, 0, 5, 6))
    assert (a | d).is_identical(APyFloat(1, 31, 29, 5, 6))
    assert (a ^ d).is_identical(APyFloat(1, 16, 29, 5, 6))
    assert (~d).is_identical(APyFloat(1, 0, 62, 5, 6))


@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_operation_with_numbers(apyfloat: type[APyCFloat]):
    a = apyfloat(0, 15, 2, 5, 2)  # 1.75

    # Integer identities
    assert (a + 0).is_identical(a)
    assert (0 + a).is_identical(a)
    assert (a - 0).is_identical(a)
    assert (0 - a) == -a
    assert (a * 1).is_identical(a)
    assert (1 * a).is_identical(a)
    assert (a / 1).is_identical(a)

    # Operations with floats
    q_eight = 9  # Should quantize to eight
    eight = apyfloat(0, 18, 0, 5, 2)
    assert (_ := a + q_eight).is_identical(a + eight)
    assert (_ := q_eight + a).is_identical(eight + a)
    assert (_ := a - q_eight).is_identical(a - eight)
    assert (_ := q_eight - a).is_identical(eight - a)
    assert (_ := a * q_eight).is_identical(a * eight)
    assert (_ := q_eight * a).is_identical(eight * a)
    assert (_ := a / q_eight).is_identical(a / eight)
    assert (_ := q_eight / a).is_identical(eight / a)

    # Operations with floats
    q_one = 1.125  # Should quantize to one
    q_zero = 0.125  # Should quantize to zero
    assert (_ := a + q_zero).is_identical(a)
    assert (_ := q_zero + a).is_identical(a)
    assert (_ := a - q_zero).is_identical(a)
    assert (_ := q_zero - a) == -a
    assert (_ := a * q_one).is_identical(a)
    assert (_ := q_one * a).is_identical(a)
    assert (_ := a / q_one).is_identical(a)
    assert (_ := q_one / a).is_identical(apyfloat(0, 14, 1, 5, 2))


@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_mantissa_full_range(apyfloat: type[APyCFloat]):
    """
    Support for utilizing the full mantissa range during addition/subtraction was added
    in #440
    """
    a = apyfloat(sign=0, exp=1023, man=0, exp_bits=11, man_bits=61)
    b = apyfloat(sign=0, exp=1023 - 61, man=0, exp_bits=11, man_bits=61)
    assert (a + b) == apyfloat(sign=0, exp=1023, man=1, exp_bits=11, man_bits=61)
    assert (a - b) == apyfloat(
        sign=0, exp=1022, man=(1 << 61) - 2, exp_bits=11, man_bits=61
    )


@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_rdiv_int(apyfloat: type[APyCFloat]):
    """
    R-division with an integer. As long as the integer fits into a float, Python chooses
    to promote the integer to float first, and only performs `__rtruediv__` with the
    integer if it does not fit into a float.
    """
    a = apyfloat.from_float(2**1000, exp_bits=30, man_bits=50)
    assert (2**2000 / a).is_identical(
        apyfloat.from_float(2**1000, exp_bits=30, man_bits=50)
    )


@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_unary_arith(apyfloat: type[APyCFloat]):
    a = apyfloat(0, 7, 13, 4, 4)  # One
    assert -a == apyfloat(1, 7, 13, 4, 4)
    assert (-a).man_bits == 4
    assert (-a).exp_bits == 4
    assert (+a).is_identical(a)


@pytest.mark.parametrize("apyfloat", [APyFloat, APyCFloat])
def test_add_zero_with_zero(apyfloat: type[APyCFloat]):
    # Same WL
    assert apyfloat.from_float(0.0, 13, 10) + apyfloat.from_float(0.0, 13, 10) == 0
    assert apyfloat.from_float(0.0, 13, 10) + apyfloat.from_float(0.0, 13, 10) == 0

    # Different WL, short
    assert apyfloat.from_float(0.0, 6, 5) + apyfloat.from_float(0.0, 10, 6) == 0
    assert apyfloat.from_float(0.0, 10, 6) + apyfloat.from_float(0.0, 6, 5) == 0

    # Different WL, long
    assert apyfloat.from_float(0.0, 30, 61) + apyfloat.from_float(0.0, 28, 55) == 0
    assert apyfloat.from_float(0.0, 28, 55) + apyfloat.from_float(0.0, 30, 61) == 0
