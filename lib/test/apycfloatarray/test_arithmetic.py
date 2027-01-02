import operator

import pytest

from apytypes import (
    APyCFloat,
    APyCFloatArray,
    APyFloat,
    APyFloatAccumulatorContext,
    APyFloatArray,
    APyFloatQuantizationContext,
    QuantizationMode,
)


@pytest.mark.parametrize("op", [operator.add, operator.sub])
@pytest.mark.parametrize("mode", list(QuantizationMode))
@pytest.mark.parametrize("m", [7, 29, 30, 52, 61])
def test_complex_add_sub_repeated_pair(op, mode, m):
    # Distinct signs, exponents and mantissas in the two broadcast lanes.
    # Include a special-value block and an odd final element for scalar cleanup.
    half = 2.0 ** (-m - 1)
    z = complex(half, -3 * half)
    values = [1 + 1j, -1.5 + 2j, z, -z, complex(-0.0, 0.0)] * 7
    values[16] = complex(float("inf"), -1.25)
    row = APyCFloatArray.from_complex(values, 8, m)
    column = APyCFloatArray.from_complex([[z], [-2.5 + 1.75j]], 8, m)
    scalar = column[0, 0]
    for reverse in (False, True):

        def apply(a, b):
            return op(b, a) if reverse else op(a, b)

        with APyFloatQuantizationContext(mode, seed=42):
            actual = apply(row, scalar)
        # Scalar operations draw for all real parts, then all imaginary parts.
        with APyFloatQuantizationContext(mode, seed=42):
            real = [apply(x.real, scalar.real).to_bits() for x in row]
            imag = [apply(x.imag, scalar.imag).to_bits() for x in row]
        assert actual.to_bits() == list(zip(real, imag, strict=True))

        with APyFloatQuantizationContext(mode, seed=42):
            actual = apply(row, column)
        # Array broadcasting instead draws in interleaved order.
        with APyFloatQuantizationContext(mode, seed=42):
            expected = [
                [apply(x, column[i, 0]).to_bits() for x in row] for i in range(2)
            ]
        assert actual.to_bits() == expected


@pytest.mark.parametrize("mode", list(QuantizationMode))
@pytest.mark.parametrize("scalar_rhs", [False, True])
def test_short_complex_products(mode, scalar_rhs):
    a = APyCFloatArray.from_complex(
        [1.375 - 0.875j, -0.8125 + 2.25j, 0.03125j, complex(-0.0, 0.0)], 5, 4
    )
    b = APyCFloatArray.from_complex([0.875 + 1.75j, -2.25j, 1.5 - 2j, 0.5j], 4, 3)
    with APyFloatQuantizationContext(mode, seed=42):
        actual = a * (b[0] if scalar_rhs else b)
    with APyFloatQuantizationContext(mode, seed=42):
        expected = []
        for i, x in enumerate(a):
            y = b[0] if scalar_rhs else b[i]
            ac, ad = x.real * y.real, x.real * y.imag
            bc, bd = x.imag * y.real, x.imag * y.imag
            expected.append(((ac - bd).to_bits(), (ad + bc).to_bits()))
    assert actual.to_bits() == expected


@pytest.mark.parametrize("mode", list(QuantizationMode))
@pytest.mark.parametrize("m", [0, 7, 15, 16, 31, 32, 52, 61])
def test_complex_product_interleaved(mode, m):
    # Distinct lanes, cancellation, subnormals, exceptional blocks and a short tail.
    values = [
        1.3 - 0.9j,
        -1.7 + 2.1j,
        1 + 1j,
        complex(-0.0, 0.0),
        complex(2.0**-130, -(2.0**-129)),
    ] * 7
    values[16] = complex(float("inf"), -1.25)
    values[25] = complex(2.0**127, 2.0**127)
    row = APyCFloatArray.from_complex(values, 8, m)
    other = APyCFloatArray.from_complex(values[::-1], 8, m)
    column = APyCFloatArray.from_complex([[1.1 + 1.1j], [-2.7 + 1.9j]], 8, m)
    factor = column[0, 0]
    with APyFloatQuantizationContext(mode, seed=42):
        pairwise = row * other
        scaled = row * factor
        reflected = factor * row
        right = row * column
        left = column * row
    with APyFloatQuantizationContext(mode, seed=42):
        assert pairwise.to_bits() == [
            (x * y).to_bits() for x, y in zip(row, other, strict=True)
        ]
        assert scaled.to_bits() == [(x * factor).to_bits() for x in row]
        assert reflected.to_bits() == [(x * factor).to_bits() for x in row]
        assert right.to_bits() == [
            [(x * column[i, 0]).to_bits() for x in row] for i in range(2)
        ]
        assert left.to_bits() == [
            [(column[i, 0] * x).to_bits() for x in row] for i in range(2)
        ]


@pytest.mark.parametrize("mode", list(QuantizationMode))
@pytest.mark.parametrize(
    "factor",
    [-3, -1.3, APyFloat.from_float(-1.3, 8, 23), APyFloat.from_float(-1.3, 6, 25)],
)
def test_complex_array_real_multiplier(mode, factor):
    values = [1.3 - 0.9j, -1.7 + 2.1j, complex(-0.0, 0.0), 2**-130, -2j] * 7
    values[16] = complex(float("inf"), 1.25)
    values[17] = complex(-1.5, float("nan"))
    row = APyCFloatArray.from_complex(values, 8, 23)
    for reverse in (False, True):
        with APyFloatQuantizationContext(mode, seed=42):
            actual = factor * row if reverse else row * factor
        with APyFloatQuantizationContext(mode, seed=42):
            expected = [
                ((x.real * factor).to_bits(), (x.imag * factor).to_bits()) for x in row
            ]
        assert actual.to_bits() == expected


@pytest.mark.parametrize("acc_man_bits", [6, 12])
def test_short_complex_product_wide_accumulator(acc_man_bits):
    # Two 2-bit mantissas give a 6-bit intermediate, so the product either
    # keeps that precision or widens without discarding any mantissa bits.
    x = APyCFloatArray.from_complex([1.25 + 1.5j, 0.5j], 5, 2)
    y = APyCFloatArray.from_complex([0.75 - 0.5j, 1.25], 5, 2)
    with APyFloatAccumulatorContext(exp_bits=5, man_bits=acc_man_bits):
        result = x @ y
    assert result.is_identical(APyCFloat.from_complex(1.6875 + 1.125j, 5, acc_man_bits))


@pytest.mark.parametrize("mode", list(QuantizationMode))
@pytest.mark.parametrize("rhs_spec", [(5, 6, 15), (4, 5, 6)])
@pytest.mark.parametrize(
    "divisor",
    [
        0.75 - 0.25j,
        0.25 - 0.75j,
        -0.5 + 0.5j,
        complex(-0.0, 0.0),
        complex(float("inf"), 1),
        complex(1, float("nan")),
    ],
)
def test_array_divided_by_scalar(mode, rhs_spec, divisor):
    values = [complex(-0.0, 0.0), 0.03125j, 1.375 - 0.625j, complex(float("inf"), -2)]
    lhs = APyCFloatArray.from_complex(values, 5, 6, 15)
    rhs = APyCFloat.from_complex(divisor, *rhs_spec)
    repeated = APyCFloatArray.from_complex([divisor] * len(values), *rhs_spec)
    with APyFloatQuantizationContext(mode, seed=42):
        actual = lhs / rhs
    with APyFloatQuantizationContext(mode, seed=42):
        expected = lhs / repeated
    assert actual.to_bits() == expected.to_bits()


def test_arithmetic_with_apyfloat():
    a = APyCFloatArray.from_complex([1 + 2j, -4, 3.5 - 2j], exp_bits=7, man_bits=4)
    b = APyFloat.from_float(3.0, exp_bits=5, man_bits=10)
    assert (a + b).is_identical(
        APyCFloatArray.from_complex([4 + 2j, -1, 6.5 - 2j], exp_bits=7, man_bits=10)
    )
    assert (a - b).is_identical(
        APyCFloatArray.from_complex([-2 + 2j, -7, 0.5 - 2j], exp_bits=7, man_bits=10)
    )
    assert (a * b).is_identical(
        APyCFloatArray.from_complex([3 + 6j, -12, 10.5 - 6j], exp_bits=7, man_bits=10)
    )
    assert (a / b).is_identical(
        APyCFloatArray(
            [(0, 0), (1, 0), (0, 1)],
            [(61, 62), (63, 0), (63, 62)],
            [(341, 341), (341, 0), (171, 341)],
            exp_bits=7,
            man_bits=10,
        )
    )
    assert (b + a).is_identical(a + b)
    assert (b * a).is_identical(a * b)
    assert (b - a).is_identical(
        (-(a - b)).cast(exp_bits=7, man_bits=10), ignore_zero_sign=True
    )
    assert (b / a).is_identical(
        APyCFloatArray(
            [(0, 1), (1, 1), (0, 0)],
            [(62, 63), (62, 0), (62, 61)],
            [(205, 205), (512, 0), (300, 489)],
            exp_bits=7,
            man_bits=10,
        )
    )

    np = pytest.importorskip("numpy")
    assert np.all(a != b)
    assert np.all(b != a)
    assert not (np.all(a == b))
    assert not (np.all(b == a))


def test_arithmetic_with_apyfloatarray():
    a = APyCFloatArray.from_complex([1 + 2j, -4, 3.5 - 2j], exp_bits=7, man_bits=7)
    b = APyFloatArray.from_float([3.0, 0, 4.0], exp_bits=5, man_bits=10)
    assert (a + b).is_identical(
        APyCFloatArray.from_complex([4 + 2j, -4, 7.5 - 2j], exp_bits=7, man_bits=10)
    )
    assert (a - b).is_identical(
        APyCFloatArray.from_complex([-2 + 2j, -4, -0.5 - 2j], exp_bits=7, man_bits=10)
    )
    assert (a * b).is_identical(
        APyCFloatArray.from_complex([3 + 6j, 0, 14 - 8j], exp_bits=7, man_bits=10),
        ignore_zero_sign=True,
    )
    assert (a / b).is_identical(
        APyCFloatArray(
            [(0, 0), (1, 0), (0, 1)],
            [(61, 62), (127, 127), (62, 62)],
            [(341, 341), (0, 1), (768, 0)],
            exp_bits=7,
            man_bits=10,
        ),
        ignore_zero_sign=True,
    )
    assert (b + a).is_identical(a + b)
    assert (b * a).is_identical(a * b)
    assert (b - a).is_identical(-(a - b), ignore_zero_sign=True)
    assert (b / a).is_identical(
        APyCFloatArray(
            [(0, 1), (1, 1), (0, 0)],
            [(62, 63), (0, 0), (62, 61)],
            [(205, 205), (0, 0), (741, 993)],
            exp_bits=7,
            man_bits=10,
        )
    )

    np = pytest.importorskip("numpy")
    assert np.all(a != b)
    assert np.all(b != a)
    assert not (np.all(a == b))
    assert not (np.all(b == a))


def test_arrays_dont_crash_on_zero_div():
    """
    In APyTypes, array division-by-zero results in an undefined values. However,
    APyTypes should not crash when such a division occurs
    """
    a = APyCFloatArray.from_complex([0.0, 1.0, 2.0], exp_bits=10, man_bits=7)
    b = APyCFloatArray.from_complex([0.0, 0.0, 1.0], exp_bits=10, man_bits=7)
    _ = a / b
    _ = b / a

    a = APyCFloatArray.from_complex([0.0, 1.0, 2.0], exp_bits=10, man_bits=7)
    b = APyFloatArray.from_float([0.0, 1.0, 0.0], exp_bits=10, man_bits=7)
    _ = a / b
    _ = b / a

    a = APyCFloatArray.from_complex([0.0, 1.0, 2.0], exp_bits=10, man_bits=7)
    b = APyCFloat.from_complex(0.0, exp_bits=10, man_bits=7)
    _ = a / b
    _ = b / a

    a = APyCFloatArray.from_complex([0.0, 1.0, 2.0], exp_bits=10, man_bits=7)
    b = APyFloat.from_float(0.0, exp_bits=10, man_bits=7)
    _ = a / b
    _ = b / a
