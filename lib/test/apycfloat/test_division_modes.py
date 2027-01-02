from fractions import Fraction

import pytest

from apytypes import (
    APyCFloat,
    APyCFloatArray,
    APyCFloatDivisionContext,
    APyFloatQuantizationContext,
    ComplexDivisionMode,
    QuantizationMode,
    get_complex_division_mode,
    set_complex_division_mode,
)

pytestmark = pytest.mark.float_div


def test_division_mode_scope():
    assert get_complex_division_mode() == ComplexDivisionMode.SMITH
    ctx = APyCFloatDivisionContext(ComplexDivisionMode.EXACT)
    try:
        set_complex_division_mode(ComplexDivisionMode.GCC)
        with ctx:
            assert get_complex_division_mode() == ComplexDivisionMode.EXACT
            with APyCFloatDivisionContext(ComplexDivisionMode.LLVM):
                with ctx:
                    assert get_complex_division_mode() == ComplexDivisionMode.EXACT
                assert get_complex_division_mode() == ComplexDivisionMode.LLVM
            assert get_complex_division_mode() == ComplexDivisionMode.EXACT
        assert get_complex_division_mode() == ComplexDivisionMode.GCC
        with pytest.raises(ArithmeticError), ctx:
            raise ArithmeticError
        assert get_complex_division_mode() == ComplexDivisionMode.GCC
        with pytest.raises(TypeError):
            set_complex_division_mode("invalid")
        assert get_complex_division_mode() == ComplexDivisionMode.GCC
    finally:
        set_complex_division_mode(ComplexDivisionMode.SMITH)


@pytest.mark.parametrize("mode", list(ComplexDivisionMode))
def test_array_division_modes(mode):
    lhs = APyCFloatArray.from_complex([[1 + 2j], [1 + 1j]], 4, 3)
    rhs = APyCFloatArray.from_complex([[3 + 4j, 1.25 + 0.5j]], 4, 3)
    with APyCFloatDivisionContext(mode):
        result = lhs / rhs
        for i in range(2):
            for j in range(2):
                x, y = lhs[i, 0], rhs[0, j]
                expected = x / y
                assert result[i, j].is_identical(expected)
                assert (lhs / y)[i, 0].is_identical(expected)
                assert (x / rhs)[0, j].is_identical(expected)
        assert (lhs / lhs)[0, 0].is_identical(lhs[0, 0] / lhs[0, 0])
        assert complex(result[0, 0]) == (
            0.4375 + 0.078125j
            if mode == ComplexDivisionMode.EXACT
            else 0.46875 + 0.0859375j
        )
        assert complex(result[1, 1]) == (
            1 + 0.4375j
            if mode in (ComplexDivisionMode.DIRECT, ComplexDivisionMode.LLVM)
            else 0.9375 + 0.40625j
        )


@pytest.mark.parametrize("mode", list(ComplexDivisionMode))
@pytest.mark.parametrize(
    "quantization",
    [
        QuantizationMode.RND_CONV,
        QuantizationMode.STOCH_EQUAL,
        QuantizationMode.STOCH_WEIGHTED,
    ],
)
def test_repeated_divisor_with_special_numerators(mode, quantization):
    a = APyCFloatArray.from_complex(
        [1.375 - 0.875j, complex(float("inf"), 1), -0.75j, -2.25 + 1.5j], 5, 4, bias=12
    )
    b = APyCFloatArray.from_complex([0.75 + 1.625j, -1.875 + 0.25j], 4, 3, bias=8)
    with APyCFloatDivisionContext(mode):
        with APyFloatQuantizationContext(quantization, seed=42):
            actual = a / b.reshape((2, 1))
            following = a / b[0]
        with APyFloatQuantizationContext(quantization, seed=42):
            expected = a.broadcast_to((2, 4)) / b.reshape((2, 1)).broadcast_to((2, 4))
            assert actual.is_identical(expected)
            assert following.is_identical(a / b[:1].broadcast_to((4,)))


def test_ratio_tie_signed_zero():
    x = APyCFloat.from_complex(1 + 1j, 5, 10)
    y = APyCFloat.from_complex(-1 + 1j, 5, 10)
    assert (x / y).real.sign
    with APyCFloatDivisionContext(ComplexDivisionMode.MSVC):
        assert not (x / y).real.sign


def test_divisor_scaling():
    one = APyCFloat.from_float(1, 5, 10)
    z = APyCFloat.from_complex(32768 + 32768j, 5, 10)
    assert (one / z).is_zero
    for mode in (
        ComplexDivisionMode.GCC,
        ComplexDivisionMode.LLVM,
        ComplexDivisionMode.EXACT,
    ):
        with APyCFloatDivisionContext(mode):
            assert complex(one / z) == complex(2**-16, -(2**-16))
            if mode != ComplexDivisionMode.LLVM:
                assert complex(z / z) == 1
    tiny = APyCFloat.from_complex(complex(2**-18, 2**-18), 5, 10)
    with APyCFloatDivisionContext(ComplexDivisionMode.DIRECT):
        assert (tiny / tiny).real.is_nan
    with APyCFloatDivisionContext(ComplexDivisionMode.LLVM):
        assert complex(tiny / tiny) == 1


def test_gcc_tiny_ratios():
    # In E4M3, tiny/4 rounds to zero. Reordering the calculation retains
    # the contribution from the smaller component in either ratio branch.
    tiny = 2**-9
    x = APyCFloat.from_float(128, 4, 3)
    y = APyCFloat.from_complex(complex(4, tiny), 4, 3)
    z = APyCFloat.from_complex(complex(tiny, 4), 4, 3)
    assert complex(x / y) == 32
    with APyCFloatDivisionContext(ComplexDivisionMode.GCC):
        assert complex(x / y) == complex(32, -(2**-6))
        assert complex(x / z) == complex(2**-6, -32)
        # A tiny divisor instead triggers common power-of-two scaling.
        a = APyCFloat.from_float(tiny, 4, 3)
        b = APyCFloat.from_complex(complex(tiny, 2 * tiny), 4, 3)
        assert complex(a / b) == 0.203125 - 0.40625j


@pytest.mark.parametrize("mode", list(ComplexDivisionMode))
def test_mixed_bias_and_special_values(mode):
    x = APyCFloat.from_float(2**-11, 4, 3, bias=9)
    y = APyCFloat.from_float(2**-4, 4, 3, bias=5)
    zero = APyCFloat.from_float(0, 4, 3)
    nan = APyCFloat.from_float(float("nan"), 4, 3)
    with APyCFloatDivisionContext(mode):
        assert complex(x / y) == 2**-7
        assert (x / zero).real.is_inf
        assert (x / zero).imag.is_nan
        assert (x / nan).real.is_nan
        assert (x / nan).imag.is_nan


@pytest.mark.parametrize("bits", [0, 3, 10, 52, 61])
def test_exact_rational(bits):
    # numerator = (1 + u) + i; denominator = 1 + i(1 + u).
    # At high precision the imaginary part would vanish in binary64.
    x = APyCFloat((0, 0), (127, 127), (int(bits > 0), 0), 8, bits)
    y = APyCFloat((0, 0), (127, 127), (0, int(bits > 0)), 8, bits)
    a = 1 + Fraction(int(bits > 0), 1 << bits)
    with APyCFloatDivisionContext(ComplexDivisionMode.EXACT):
        z = x / y
    for part, exact in (
        (z.real, 2 * a / (1 + a * a)),
        (z.imag, (1 - a * a) / (1 + a * a)),
    ):
        if not exact:
            assert part.is_zero
            continue
        exponent = abs(exact).numerator.bit_length() - exact.denominator.bit_length()
        if abs(exact) < Fraction(2) ** exponent:
            exponent -= 1
        ulp = Fraction(2) ** (exponent - bits)
        assert part.sign == (exact < 0)
        assert ((1 << bits) + part.man) * Fraction(2) ** (
            part.exp - 127 - bits
        ) == round(abs(exact) / ulp) * ulp


def test_exact_extreme_exponent_gaps():
    bias = (1 << 29) - 1
    one = APyCFloat(0, bias, 0, 30, 61)
    z = APyCFloat((0, 0), (bias, 1), (0, 0), 30, 61)
    with APyCFloatDivisionContext(ComplexDivisionMode.EXACT):
        assert (z / z).is_identical(one)
        # Both magnitudes are infinitesimally below a representable value.
        with APyFloatQuantizationContext(QuantizationMode.TRN_ZERO):
            result = one / z
        assert result.is_identical(
            APyCFloat((0, 1), (bias - 1, 0), (2**61 - 1, 2**61 - 1), 30, 61)
        )


@pytest.mark.parametrize(
    ("mode", "expected"),
    [
        (QuantizationMode.RND_CONV, 2),
        (QuantizationMode.RND_CONV_ODD, 1),
        (QuantizationMode.TRN_ZERO, 1),
        (QuantizationMode.TRN_AWAY, 2),
    ],
)
def test_exact_subnormal_tie(mode, expected):
    x = APyCFloat((0, 1), (0, 0), (3, 3), 4, 3)
    y = APyCFloat.from_float(2, 4, 3)
    with (
        APyCFloatDivisionContext(ComplexDivisionMode.EXACT),
        APyFloatQuantizationContext(mode),
    ):
        assert (x / y).is_identical(
            APyCFloat((0, 1), (0, 0), (expected, expected), 4, 3)
        )


@pytest.mark.parametrize(
    "mode", [QuantizationMode.STOCH_EQUAL, QuantizationMode.STOCH_WEIGHTED]
)
def test_exact_stochastic(mode):
    x = APyCFloatArray.from_complex([1 + 2j] * 64, 4, 3)
    y = APyCFloat.from_complex(3 + 4j, 4, 3)
    with APyCFloatDivisionContext(ComplexDivisionMode.EXACT):
        with APyFloatQuantizationContext(mode, seed=13):
            actual = x / y
        with APyFloatQuantizationContext(mode, seed=13):
            for i in range(64):
                assert actual[i].is_identical(x[i] / y)
        assert {float(v.real) for v in actual} == {0.4375, 0.46875}
        assert {float(v.imag) for v in actual} == {0.078125, 0.0859375}
