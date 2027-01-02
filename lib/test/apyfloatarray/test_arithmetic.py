import operator

import pytest

from apytypes import (
    APyCFloat,
    APyCFloatArray,
    APyFloat,
    APyFloatArray,
    APyFloatQuantizationContext,
    QuantizationMode,
)


@pytest.mark.float_array
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_array_raises(float_array: type[APyCFloatArray]):
    a = float_array.from_float([1, 2, 3], exp_bits=10, man_bits=10)
    b = float_array.from_float([1, 2], exp_bits=10, man_bits=10)
    with pytest.raises(ValueError, match=r"APyC?FloatArray\.__add__: shape mismatch"):
        _ = a + b
    with pytest.raises(ValueError, match=r"APyC?FloatArray\.__sub__: shape mismatch"):
        _ = a - b
    with pytest.raises(ValueError, match=r"APyC?FloatArray\.__mul__: shape mismatch"):
        _ = a * b
    with pytest.raises(
        ValueError, match=r"APyC?FloatArray\.__truediv__: shape mismatch"
    ):
        _ = a / b


@pytest.mark.float_array
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_array_add(float_array: type[APyCFloatArray]):
    a = float_array.from_float([0, 0.125, 2.5, 12], 5, 7)
    b = float_array.from_float([3, -0.75, -5, 8], 6, 5)
    answer = float_array.from_float([3, -0.625, -2.5, 20], 6, 7)
    assert (a + b).is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_array.from_float(
        [[1.0, 2.0, 3.0], [-4.0, -5.0, -6.0]], exp_bits=8, man_bits=8
    )
    b = float_array.from_float([[6, 2.5, 7.5], [-4.0, 20, 6.0]], exp_bits=8, man_bits=8)
    answer = float_array.from_float(
        [[7.0, 4.5, 10.5], [-8.0, 15.0, 0.0]],
        exp_bits=8,
        man_bits=8,
    )
    assert (a + b).is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_array.from_float(
        [
            [0.0, float("nan"), float("inf"), 25.0, 255.0],
            [-float("inf"), 2.0**127, 2.0**-130, 2.0**127, float("inf")],
        ],
        exp_bits=8,
        man_bits=8,
    )
    b = float_array.from_float(
        [
            [6, 2.5, 7.5, -24.0, -3],
            [-4.0, 2.0**127 - 2.0**118, 2.0**-132, 1, -float("inf")],
        ],
        exp_bits=8,
        man_bits=8,
    )
    answer = float_array.from_float(
        [
            [6.0, float("nan"), float("inf"), 1.0, 252],
            [
                -float("inf"),
                float("inf"),
                2.0**-130 + 2.0**-132,
                2.0**127,
                float("nan"),
            ],
        ],
        exp_bits=8,
        man_bits=8,
    )
    assert (a + b).is_identical(answer)
    # Different sign of final nan
    answer = float_array.from_float(
        [
            [6.0, float("nan"), float("inf"), 1.0, 252],
            [
                -float("inf"),
                float("inf"),
                2.0**-130 + 2.0**-132,
                2.0**127,
                -float("nan"),
            ],
        ],
        exp_bits=8,
        man_bits=8,
    )
    assert (b + a).is_identical(answer)

    a = float_array([1], [2], [1], 4, 4)
    b = float_array([0], [0], [15], 4, 4)
    answer = float_array([1], [1], [3], 4, 4)
    res = a + b
    assert res.is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_array([0, 0], [0, 14], [3, 15], 4, 4)
    b = float_array([0, 0], [0, 14], [5, 2], 4, 4)
    answer = float_array([0, 0], [0, 15], [8, 0], 4, 4)
    res = a + b
    assert res.is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_array([1], [2], [1], 4, 4)
    b = float_array([0], [1], [15], 4, 4)
    answer = float_array([1], [0], [3], 4, 4)
    res = a + b
    assert res.is_identical(answer)
    assert (b + a).is_identical(answer)


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_add_scalar(
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    a = float_array.from_float([12, 23, 34], 8, 10)
    b = float_scalar.from_float(8, 9, 8)
    assert (a + b).is_identical(float_array.from_float([20, 31, 42], 9, 10))
    assert (b + a).is_identical(float_array.from_float([20, 31, 42], 9, 10))

    z810 = float_scalar.from_float(0, 8, 10)
    z98 = float_scalar.from_float(0, 9, 8)
    assert (a + z810).is_identical(a)
    assert (a + z98).is_identical(float_array.from_float([12, 23, 34], 9, 10))
    assert (z810 + a).is_identical(a)
    assert (z98 + a).is_identical(float_array.from_float([12, 23, 34], 9, 10))

    a = float_array.from_float([12, -23, 34], 8, 8)
    b = float_scalar.from_float(8, 8, 8)
    answer = float_array.from_float([20, -15, 42], 8, 8)
    assert (a + b).is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_array.from_float([12, -23, 34], 8, 60)
    b = float_scalar.from_float(0, 8, 60)
    answer = float_array.from_float([12, -23, 34], 8, 60)
    assert (a + b).is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_array.from_float(
        [2.0**127, 1 + 2**-8, 2, 0, float("inf"), float("nan"), 1, 2**-7, 1 - 2**-7],
        8,
        8,
    )
    b = float_scalar.from_float(-1, 8, 8)
    answer = float_array.from_float(
        [2.0**127, 2**-8, 1, -1, float("inf"), float("nan"), 0, 2**-7 - 1, -(2**-7)],
        8,
        8,
    )
    assert (a + b).is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_array.from_float([12, -23, 34], 8, 8)
    b = float_scalar.from_float(float("nan"), 8, 8)
    answer = float_array.from_float([float("nan"), -float("nan"), float("nan")], 8, 8)
    assert (a + b).is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_array.from_float([-float("inf"), float("nan"), float("inf"), 0, 5], 8, 8)
    b = float_scalar.from_float(float("inf"), 8, 8)
    answer = float_array.from_float(
        [-float("nan"), float("nan"), float("inf"), float("inf"), float("inf")], 8, 8
    )
    assert (a + b).is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_scalar(1, 2, 1, 4, 4)
    b = float_array([0], [0], [15], 4, 4)
    answer = float_array([1], [1], [3], 4, 4)
    res = a + b
    assert res.is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_array([0], [0], [3], 4, 4)
    b = float_scalar(0, 0, 5, 4, 4)
    answer = float_array([0], [0], [8], 4, 4)
    res = a + b
    assert res.is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_array([0], [14], [15], 4, 4)
    b = float_scalar(0, 14, 2, 4, 4)
    answer = float_array([0], [15], [0], 4, 4)
    res = a + b
    assert res.is_identical(answer)
    assert (b + a).is_identical(answer)

    a = float_array([1], [2], [1], 4, 4)
    b = float_scalar(0, 1, 15, 4, 4)
    answer = float_array([1], [0], [3], 4, 4)
    res = a + b
    assert res.is_identical(answer)
    assert (b + a).is_identical(answer)


@pytest.mark.float_array
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_array_sub(float_array: type[APyCFloatArray]):
    a = float_array.from_float([0, 0.125, 2.5, 12], 5, 7)
    b = float_array.from_float([3, -0.75, -5, 8], 6, 5)
    answer = float_array.from_float([-3, 0.875, 7.5, 4], 6, 7)
    assert (a - b).is_identical(answer)

    a = float_array.from_float(
        [
            [1.0, 2.0, 3.0],
            [-4.0, -5.0, -6.0],
        ],
        exp_bits=8,
        man_bits=8,
    )
    b = float_array.from_float(
        [
            [6, 2.5, 7.5],
            [-4.0, 20, 6.0],
        ],
        exp_bits=8,
        man_bits=8,
    )
    answer = float_array.from_float(
        [
            [-5, -0.5, -4.5],
            [0.0, -25.0, -12.0],
        ],
        exp_bits=8,
        man_bits=8,
    )
    assert (a - b).is_identical(answer)


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_sub_scalar(
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    a = float_array.from_float([12, 23, 34], 8, 10)
    b = float_scalar.from_float(8, 9, 8)
    assert (a - b).is_identical(float_array.from_float([4, 15, 26], 9, 10))
    assert (b - a).is_identical(float_array.from_float([-4, -15, -26], 9, 10))

    z810 = float_scalar.from_float(0, 8, 10)
    z98 = float_scalar.from_float(0, 9, 8)
    assert (a - z810).is_identical(a)
    assert (a - z98).is_identical(float_array.from_float([12, 23, 34], 9, 10))


@pytest.mark.float_array
@pytest.mark.parametrize("op", [operator.add, operator.sub, operator.mul])
@pytest.mark.parametrize("mode", list(QuantizationMode))
@pytest.mark.parametrize(("e", "m"), [(4, 3), (5, 2)])
def test_short_scalar_and_broadcast_rounding(op, mode, e, m):
    # Include cancellation, halfway cases, subnormals, overflow and signed zero.
    row = APyFloatArray.from_float([1.5, -1.5, 0.0625, 2**-9, 240, -0.0], 4, 3)
    col = APyFloatArray.from_float([[1.5], [-0.875]], e, m)
    scalar = col[0, 0]
    with APyFloatQuantizationContext(mode, seed=42):
        actual = [
            op(row, scalar),
            op(scalar, row),
            op(row, col),
            op(col, row),
        ]
    # Use the same row-major order so stochastic modes draw the same random bits.
    with APyFloatQuantizationContext(mode, seed=42):
        expected = [
            [op(x, scalar).to_bits() for x in row],
            [op(scalar, x).to_bits() for x in row],
            [[op(x, y).to_bits() for x in row] for y in col.flatten()],
            [[op(y, x).to_bits() for x in row] for y in col.flatten()],
        ]
    assert [a.to_bits() for a in actual] == expected


@pytest.mark.float_array
@pytest.mark.parametrize(
    "op", [operator.add, operator.sub, operator.mul, operator.truediv]
)
@pytest.mark.parametrize(("e", "m", "bias"), [(4, 3, 7), (5, 2, 12), (5, 15, 17)])
def test_scalar_and_broadcast_specialization(op, e, m, bias):
    # Compare zero-stride operands against a full array with identical values.
    # Each row changes the scalar, including powers of two and fallback cases.
    x = APyFloatArray.from_bits(range(256), 4, 3)
    bits = [
        0,
        1,
        (bias - 1) << m,
        (bias + 1) << m,
        (bias << m) + 1,
        ((1 << e) - 1) << m,
        (((1 << e) - 1) << m) + 1,
    ]
    bits += [v | (1 << (e + m)) for v in bits]
    col = APyFloatArray.from_bits([[v] for v in bits], e, m, bias)
    rows = []
    reverse = []
    for i, v in enumerate(bits):
        repeated = APyFloatArray.from_bits([v] * len(x), e, m, bias)
        rows.append(op(x, repeated).to_bits())
        reverse.append(op(repeated, x).to_bits())
        assert op(x, col[i, 0]).to_bits() == rows[-1]
        # Reflected addition calls array + scalar, including for NaN signs.
        reflected = rows if op is operator.add else reverse
        assert op(col[i, 0], x).to_bits() == reflected[-1]
    assert op(x, col).to_bits() == rows
    assert op(col, x).to_bits() == reverse


@pytest.mark.float_array
def test_weighted_rounding_subnormal_cancellation():
    # These adjacent E4M3 normals straddle an exponent boundary. Their
    # difference is exactly the smallest subnormal, regardless of rounding.
    x = APyFloatArray.from_bits([0x10, 0x0F], 4, 3)
    y = APyFloatArray.from_bits([0x0F, 0x10], 4, 3)
    with APyFloatQuantizationContext(QuantizationMode.STOCH_WEIGHTED, seed=42):
        assert (x - y).to_bits() == [0x01, 0x81]
        assert (x + (-y)).to_bits() == [0x01, 0x81]


@pytest.mark.float_array
def test_mixed_subnormal_alignment():
    # The larger operand is subnormal in E4M3, but normal in the E5M3 result.
    # The smaller operand contributes 7/8 ulp at the result precision.
    a = APyFloatArray.from_float([-3 / 512], 4, 3)
    b = APyFloatArray.from_float([-7 / 16384], 5, 2)
    for op, lhs, rhs, expected in [
        (operator.add, a, b, -13 / 2048),
        (operator.add, b, a, -13 / 2048),
        (operator.sub, a, b, -11 / 2048),
        (operator.sub, b, a, 11 / 2048),
    ]:
        result = APyFloat.from_float(expected, 5, 3)
        assert op(lhs[0], rhs[0]).is_identical(result)
        assert op(lhs, rhs)[0].is_identical(result)


@pytest.mark.float_array
@pytest.mark.parametrize("op", [operator.add, operator.sub])
def test_mixed_fp8_add_sub(op):
    # Every finite E4M3/E5M2 pair sums exactly in binary64, so round only once
    # to E5M3 without using either of the APyFloat addition kernels as an oracle.
    def finite_values(e, m):
        inf = ((1 << e) - 1) << m
        bits = [sign | i for sign in (0, 128) for i in range(inf)]
        return APyFloatArray.from_bits(bits, e, m)

    a = finite_values(4, 3)
    b = finite_values(5, 2)
    for lhs, rhs in [(a, b), (b, a)]:
        x = [float(v) for v in lhs]
        y = [float(v) for v in rhs]
        expected = APyFloatArray.from_float([[op(i, j) for j in y] for i in x], 5, 3)
        assert op(lhs.reshape((len(lhs), 1)), rhs).is_identical(expected)


@pytest.mark.float_array
@pytest.mark.parametrize("op", [operator.add, operator.sub])
def test_mixed_packed_custom_bias(op):
    # Both biases change in the E5M3 result. Include a normal which becomes
    # subnormal when rebased, halfway cases, cancellation, and signed zero.
    a = APyFloatArray.from_float([1, 1.125, -1, 0.0, -0.0, 2**-16], 5, 3, 17)
    b = APyFloatArray.from_float([0.0625, -0.0625, 1, -0.0, 0.0, 1], 4, 2, 6)
    for lhs, rhs in [(a, b), (b, a)]:
        pairs = list(zip(lhs, rhs, strict=True))
        expected = [op(float(x), float(y)) for x, y in pairs]
        assert op(lhs, rhs).is_identical(APyFloatArray.from_float(expected, 5, 3, 15))
        scalar = rhs[0]
        expected = [op(float(x), float(scalar)) for x in lhs]
        assert op(lhs, scalar).is_identical(
            APyFloatArray.from_float(expected, 5, 3, 15)
        )
        expected = [op(float(scalar), float(x)) for x in lhs]
        assert op(scalar, lhs).is_identical(
            APyFloatArray.from_float(expected, 5, 3, 15)
        )


@pytest.mark.float_array
@pytest.mark.parametrize("op", [operator.add, operator.sub])
@pytest.mark.parametrize(
    ("e", "m"),
    [
        (5, 27),
        (4, 28),
        (8, 24),
        (8, 25),
        (30, 2),
        (11, 52),
        (11, 53),
        (11, 54),
        (5, 59),
        (11, 59),  # Short significand, but the magnitude cannot be packed.
        (4, 60),
        (11, 61),
    ],
)
def test_packed_add_sub_boundaries(op, e, m):
    # Exercise both word sizes, their m + 5 and e + m limits, and large shifts.
    one = 1 << m
    sign = 1 << (e + m)
    inf = sign - one
    bias = (1 << (e - 1)) - 2
    unit = bias << m
    bits = [
        0,
        1,
        one - 1,  # Largest subnormal
        one,  # Smallest normal
        unit,
        unit + 1,
        inf - 1,
        inf,
        inf + 1,
    ]
    if bias > m + 1:
        bits.append((bias - m - 1) << m)  # Half an ulp at 1
    bits += [sign | x for x in bits]
    row = APyFloatArray.from_bits(bits, e, m, bias)
    result = op(row.reshape((len(bits), 1)), row)
    expected = [[op(x, y).to_bits() for y in row] for x in row]
    assert result.to_bits() == expected
    assert op(row, row[::-1]).to_bits() == [
        values[-i - 1] for i, values in enumerate(expected)
    ]
    for i, scalar in enumerate(row):
        column = [values[i] for values in expected]
        assert op(row, scalar).to_bits() == column
        # Reflected addition uses array + scalar, including for NaN signs.
        reflected = column if op is operator.add else expected[i]
        assert op(scalar, row).to_bits() == reflected


@pytest.mark.float_array
@pytest.mark.parametrize("op", [operator.add, operator.sub])
@pytest.mark.parametrize("mode", list(QuantizationMode))
@pytest.mark.parametrize("m", [0, 7, 23, 28, 29, 30, 52, 59, 60, 61])
def test_same_format_vector_add_sub(op, mode, m):
    # Keep specials in a separate block so finite lanes also exercise SIMD.
    # Include the 32/64-bit carry boundaries and shifts wider than a lane.
    e, bias = 8, 120
    sign = 1 << (e + m)
    one = 1 << m
    unit = bias << m
    inf = sign - one
    half = (bias - m - 1) << m
    pairs = [
        (0, 0),
        (unit, unit),
        (one, one - 1),
        (one - 1, 1),
        (unit, half),
        (unit + 1, half),
        (unit, half + 1),
        (unit - 1, half - 1),
        (unit, 1),
        (unit + 1, unit - 1),
        (inf - 1, inf - 1),
        (inf - 1, 1),
        (inf - 1, (254 - m - 1) << m),
    ]
    pairs = [(x | a, y | b) for a in (0, sign) for b in (0, sign) for x, y in pairs]
    pairs += [(inf, inf), (inf | sign, unit), (unit, half), *pairs[:16]]
    lhs = APyFloatArray.from_bits([x for x, _ in pairs], e, m, bias)
    rhs = APyFloatArray.from_bits([y for _, y in pairs], e, m, bias)
    scalar = APyFloat.from_bits(half, e, m, bias)
    with APyFloatQuantizationContext(mode, seed=42):
        actual = [op(lhs, rhs), op(lhs, scalar), op(scalar, lhs)]
    with APyFloatQuantizationContext(mode, seed=42):
        expected = [
            [op(x, y).to_bits() for x, y in zip(lhs, rhs, strict=True)],
            [op(x, scalar).to_bits() for x in lhs],
            [op(scalar, x).to_bits() for x in lhs],
        ]
    assert [a.to_bits() for a in actual] == expected


@pytest.mark.float_array
@pytest.mark.parametrize("mode", list(QuantizationMode))
@pytest.mark.parametrize("m", [0, 1, 7, 15, 16, 23, 30, 31, 32, 33, 52, 60, 61])
def test_same_format_vector_multiply(mode, m):
    # Exact products, ties, normalization carries and both sides of the
    # normal/subnormal boundary. Keep specials out of the first SIMD blocks.
    e, bias = 8, 120
    sign = 1 << (e + m)
    hidden = 1 << m
    one = bias << m
    half = one - hidden
    inf = sign - hidden
    factor = one + hidden // 2
    pairs = [
        (one, one),
        (one + 1, factor),
        (one + 3, factor),
        (one + hidden - 1, one + hidden - 1),
        (one + hidden - 1, one + 1),
        (hidden, half),
        (hidden + 1, half),
        (2 * hidden - 1, half),
        (hidden - 1, factor),
        (1, half),
        (1, one + hidden),
        (0, one),
        (inf - 1, factor),
        (inf - 1, one),
    ]
    if m >= 32:
        # Carry between 32-bit digits, a zero low word, and products either
        # side of a tie that differ only in the discarded low bits.
        pairs += [
            (one + 0xFFFFFFFF, one + 0xFFFFFFFF),
            (one + 0x80000000, one + 0x80000000),
            (one, one + hidden // 4),
            (one + 1, factor - 1),
            (one + 1, factor + 1),
            (1, (bias + m) << m),
            (hidden - 1, one + hidden),
            (hidden, (bias + m - 63) << m),
        ]
    pairs = [(x | a, y | b) for a in (0, sign) for b in (0, sign) for x, y in pairs]
    pairs += [(1, 1), (inf, 0), (0, inf), (inf, one), (one, half)]
    lhs = APyFloatArray.from_bits([x for x, _ in pairs], e, m, bias)
    rhs = APyFloatArray.from_bits([y for _, y in pairs], e, m, bias)
    scalar = APyFloat.from_bits(sign | factor, e, m, bias)
    with APyFloatQuantizationContext(mode, seed=42):
        actual = [lhs * rhs, lhs * scalar, scalar * lhs]
    with APyFloatQuantizationContext(mode, seed=42):
        expected = [
            [(x * y).to_bits() for x, y in zip(lhs, rhs, strict=True)],
            [(x * scalar).to_bits() for x in lhs],
            [(scalar * x).to_bits() for x in lhs],
        ]
    assert [a.to_bits() for a in actual] == expected


@pytest.mark.float_array
@pytest.mark.parametrize("m", [15, 16, 31, 32, 52, 61])
@pytest.mark.parametrize("mode", list(QuantizationMode))
def test_vector_multiply_broadcast(m, mode):
    row = APyFloatArray.from_float([1.25, -1.75, 0.0, 0.125, 1.375] * 5, 8, m)
    col = APyFloatArray.from_float([[-1.3125], [2.0], [2.0**-130]], 8, m)
    for lhs, rhs in [(row, col), (col, row)]:
        with APyFloatQuantizationContext(mode, seed=42):
            actual = lhs * rhs
        with APyFloatQuantizationContext(mode, seed=42):
            expected = lhs.broadcast_to((3, 25)) * rhs.broadcast_to((3, 25))
        assert actual.is_identical(expected)


@pytest.mark.float_array
def test_add_sub_jam_without_finite_nonzero_values():
    zeros = APyFloatArray.from_bits([0, 2] * 16, 1, 0)
    with APyFloatQuantizationContext(QuantizationMode.JAM):
        for op in (operator.add, operator.sub):
            expected = [op(x, zeros[0]).to_bits() for x in zeros]
            assert op(zeros, zeros[0]).to_bits() == expected


@pytest.mark.float_array
@pytest.mark.parametrize("m", [0, 59, 60, 61])
def test_unpacked_add_sub_half_ulp(m):
    # At zero fraction bits the implicit one is the odd retained bit.
    unit = 1023 << m
    half_ulp = (1023 - m - 1) << m
    x = APyFloatArray.from_bits([unit, unit + 1], 11, m)
    step = APyFloat.from_bits(half_ulp, 11, m)
    expected = [unit + 1, unit + 1] if m == 0 else [unit, unit + 2]
    assert (x + step).to_bits() == expected
    assert (x - (-step)).to_bits() == expected
    assert (step - (-x)).to_bits() == expected


@pytest.mark.float_array
@pytest.mark.parametrize("op", [operator.add, operator.sub])
def test_packed_add_sub_wide_mixed(op):
    # Widen by more than 32 bits and rebias before comparing magnitudes.
    a = APyFloatArray.from_float([1.5, -1.5, 2.25, 0.0, -0.0], 5, 3, 14)
    b = APyFloatArray.from_float([2**-53, 1.5, -2.25, -0.0, 2**-100], 11, 52)
    for lhs, rhs in [(a, b), (b, a)]:
        expected = [[op(x, y).to_bits() for y in rhs] for x in lhs]
        assert op(lhs.reshape((len(lhs), 1)), rhs).to_bits() == expected
        assert op(lhs, rhs).to_bits() == [row[i] for i, row in enumerate(expected)]
        assert op(lhs, rhs[0]).to_bits() == [row[0] for row in expected]


@pytest.mark.float_array
@pytest.mark.parametrize("m", [4, 10, 15, 16, 23, 30, 31, 32, 52, 61])
def test_normal_mul_rounding(m):
    # At 15 and 31 fraction bits the largest product nearly fills its word.
    # The first two products are halfway cases with odd and even retained bits.
    one = 1 << m
    half = one // 2
    signs = [0, 1, 0, 0, 1]
    a = APyFloatArray(signs, [12, 12, 12, 30, 12], [1, 3, 1, 1, one - 1], 5, m, 12)
    b = APyFloatArray(
        [0] * 5, [12] * 5, [half, half, one - 2, one - 2, one - 1], 5, m, 12
    )
    # Rounding just below 2.0 carries into the exponent, possibly to infinity.
    expected = APyFloatArray(
        signs, [12, 12, 13, 31, 13], [half + 2, half + 4, 0, 0, one - 2], 5, m, 12
    )
    assert (a * b).is_identical(expected)
    assert (a[:2] * b[0]).is_identical(expected[:2])


@pytest.mark.float_array
@pytest.mark.parametrize("m", [7, 16, 31, 32, 52, 61])
def test_normal_mul_boundaries(m):
    # Include underflow, overflow, normalized products with a carry, signed
    # zeros and 0 * infinity in the same row. Compare every bit, including signs.
    one = 1 << m
    bits = [
        0,
        1,
        one - 1,
        one,
        12 * one + 1,
        13 * one - 1,
        31 * one - 1,
        31 * one,
        31 * one + 1,
    ]
    bits += [v | (1 << (5 + m)) for v in bits]
    a = APyFloatArray.from_bits(bits, 5, m, bias=12)
    expected = [[(x * y).to_bits() for y in a] for x in a]
    assert (a.reshape((len(a), 1)) * a).to_bits() == expected
    for i, x in enumerate(a):
        repeated = APyFloatArray.from_bits([bits[i]] * len(a), 5, m, bias=12)
        assert (repeated * a).to_bits() == expected[i]
        assert (a * x).to_bits() == expected[i]


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("m", "n"),
    [
        (0, 0),
        (0, 61),
        (3, 2),
        (23, 7),  # Last 32-bit product
        (23, 8),
        (23, 23),  # Different exponents and biases only
        (31, 30),  # Last short fallback
        (52, 10),  # Last 64-bit product
        (52, 11),
        (52, 23),
        (61, 60),
    ],
)
def test_mixed_mul_boundaries(m, n):
    def values(e, m, bias):
        one = 1 << m
        unit = bias * one
        inf = ((1 << e) - 1) * one
        bits = [
            0,
            1,
            one - 1,
            one,
            unit,
            unit + 1,
            unit + 3,
            unit + one // 2,
            unit + one - 1,
            inf - 1,
            inf,
            inf + int(m > 0),
        ]
        bits += [x | (1 << (e + m)) for x in bits]
        return APyFloatArray.from_bits(bits, e, m, bias)

    a = values(5, m, 12)
    b = values(6, n, 33)
    for lhs, rhs in [(a, b), (b, a)]:
        expected = [[(x * y).to_bits() for y in rhs] for x in lhs]
        assert (lhs.reshape((len(lhs), 1)) * rhs).to_bits() == expected
        for i, x in enumerate(lhs):
            repeated = APyFloatArray.from_bits(
                [x.to_bits()] * len(rhs), lhs.exp_bits, lhs.man_bits, lhs.bias
            )
            assert (repeated * rhs).to_bits() == expected[i]
            assert (x * rhs).to_bits() == expected[i]
            assert (rhs * x).to_bits() == expected[i]


@pytest.mark.float_array
@pytest.mark.parametrize("m", [10, 23, 31, 32, 52, 61])
def test_mul_extreme_exponents(m):
    one = 1 << m
    half = one // 2
    sign = 1 << (8 + m)
    inf = 255 * one
    # Multiplying the smallest normal by this factor gives exactly half
    # the smallest subnormal. Test both sides of that tie and a carry into it.
    tie = (100 - m - 1) * one
    x = APyFloatArray.from_bits(
        [2 * one - 1, one, one + 1, one + half, 254 * one, 254 * one + half],
        8,
        m,
        100,
    )
    factors = [tie - one, tie, tie, tie - one + half, 101 * one, 100 * one + half]
    y = APyFloatArray.from_bits([sign | f for f in factors], 8, m, 100)
    assert (x * y).to_bits() == [sign, sign, sign | 1, sign | 1, sign | inf, sign | inf]
    assert (x[:3] * y[1]).to_bits() == [sign | 1, sign, sign | 1]
    assert (y[0] * x[:3]).to_bits() == [sign] * 3
    assert (x[-2:] * y[4]).to_bits() == [sign | inf] * 2


@pytest.mark.float_array
@pytest.mark.parametrize(("m", "n"), [(0, 61), (23, 23), (10, 52), (52, 10), (61, 60)])
def test_mul_power_of_two_broadcast(m, n):
    one = 1 << m
    inf = 255 * one
    bits = [0, 1, one, 100 * one + one // 2, inf - 1, inf, inf + int(m > 0)]
    bits += [x | (1 << (8 + m)) for x in bits]
    x = APyFloatArray.from_bits(bits, 8, m, 100)
    factors = APyFloatArray.from_float([1.0, -1.0, -0.5, 2.0], 7, n, 60)
    expected = [[(v * f).to_bits() for v in x] for f in factors]
    column = factors.reshape((len(factors), 1))
    assert (column * x).to_bits() == expected
    assert (x * column).to_bits() == expected
    for f, row in zip(factors, expected):
        assert (f * x).to_bits() == row
        assert (x * f).to_bits() == row


@pytest.mark.float_array
@pytest.mark.parametrize("mode", list(QuantizationMode))
def test_short_array_mul_quantization(mode: QuantizationMode):
    a = APyFloatArray.from_bits(range(256), exp_bits=4, man_bits=3)
    b = APyFloatArray.from_float([-1.5] * len(a), exp_bits=3, man_bits=2)
    with APyFloatQuantizationContext(mode, seed=42):
        result = a * b
    with APyFloatQuantizationContext(mode, seed=42):
        expected = a * b[0]
    assert result.is_identical(expected)


@pytest.mark.float_array
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_array_mul(float_array: type[APyCFloatArray]):
    a = float_array.from_float([0, 0.125, 2.5, 12], 5, 7)
    b = float_array.from_float([3, -0.75, -5, 8], 6, 5)
    answer = float_array.from_float([0, -0.09375, -12.5, 96], 6, 7)
    res = a * b
    assert res.is_identical(answer)
    assert (a * b).is_identical(answer)

    a = float_array.from_float(
        [
            [1.0, 2.0, 3.0],
            [-4.0, -5.0, -6.0],
        ],
        exp_bits=8,
        man_bits=8,
    )
    b = float_array.from_float(
        [
            [6, 2.5, 7.5],
            [-4.0, 20, 6.0],
        ],
        exp_bits=8,
        man_bits=8,
    )
    answer = float_array.from_float(
        [
            [6, 5, 22.5],
            [16, -100, -36],
        ],
        exp_bits=8,
        man_bits=8,
    )
    res = a * b
    assert res.is_identical(answer, ignore_zero_sign=True)
    assert (b * a).is_identical(answer, ignore_zero_sign=True)

    a = float_array.from_float(
        [
            [1.0, 2.0, 3.0],
            [-4.0, -5.0, -6.0],
        ],
        exp_bits=12,
        man_bits=40,
    )
    b = float_array.from_float(
        [
            [6, 2.5, 7.5],
            [-4.0, 20, 6.0],
        ],
        exp_bits=12,
        man_bits=40,
    )
    answer = float_array.from_float(
        [
            [6, 5, 22.5],
            [16, -100, -36],
        ],
        exp_bits=12,
        man_bits=40,
    )
    res = a * b
    assert res.is_identical(answer, ignore_zero_sign=True)
    assert (b * a).is_identical(answer, ignore_zero_sign=True)

    a = float_array([False, True, True], [60, 127, 0], [10, 192, 10], 8, 20)
    b = float_array([True, False, True], [60, 127, 0], [192, 192, 15], 8, 20)
    answer = float_array(
        [1, 1, 0], [0, 127, 0], [4097, 384, 0], exp_bits=8, man_bits=20
    )
    res = a * b
    assert res.is_identical(answer, ignore_zero_sign=True)
    assert (b * a).is_identical(answer, ignore_zero_sign=True)

    a = float_array([0, 1, 0], [6, 7, 0], [7, 14, 0], 4, 5)
    b = float_array([0, 1, 0], [1, 0, 0], [7, 14, 0], 4, 5)
    answer = float_array(
        [0, 0, 0], [0, 0, 0], [24, 20, 0], exp_bits=4, man_bits=5, bias=7
    )
    res = a * b
    assert res.is_identical(answer, ignore_zero_sign=True)
    assert (b * a).is_identical(answer, ignore_zero_sign=True)

    a = float_array([0, 1, 0], [7, 12, 0], [30, 14, 0], 4, 5)
    b = float_array([0, 1, 0], [7, 12, 0], [1, 14, 0], 4, 5)
    answer = float_array(
        [0, 0, 0], [8, 15, 0], [0, 0, 0], exp_bits=4, man_bits=5, bias=7
    )
    res = a * b
    assert res.is_identical(answer, ignore_zero_sign=True)
    assert (b * a).is_identical(answer, ignore_zero_sign=True)

    # Subnormals
    x = float_array([0], [0], [11], exp_bits=4, man_bits=9)
    y = float_array([0], [5], [50], exp_bits=5, man_bits=10)
    res = x * y
    assert res.is_identical(float_array([0], [0], [6], exp_bits=5, man_bits=10))

    x = float_array([0], [1], [10], exp_bits=4, man_bits=10)
    y = float_array([0], [1], [20], exp_bits=4, man_bits=10)
    res = x * y
    assert res.is_identical(float_array([0], [0], [16], exp_bits=4, man_bits=10))

    x = float_array([0], [1], [10], exp_bits=5, man_bits=15)
    y = float_array([0], [1], [20], exp_bits=5, man_bits=15)
    res = x * y
    assert res.is_identical(float_array([0], [0], [2], exp_bits=5, man_bits=15))

    x = float_array([0], [3], [10], 4, 10)
    y = float_array([0], [4], [10], 4, 10)
    res = x * y
    assert res.is_identical(float_array([0], [0], [522], exp_bits=4, man_bits=10))

    # 1.0 x subn
    res = float_array([0], [7], [0], 4, 3) * float_array([0], [0], [1], 4, 3)
    assert res.is_identical(float_array([0], [0], [1], 4, 3))

    res = float_array([0], [7], [0], 4, 3) * float_array([0], [0], [2], 4, 3)
    assert res.is_identical(float_array([0], [0], [2], 4, 3))

    # 2.0 x subn
    res = float_array([0], [8], [0], 4, 3) * float_array([0], [0], [1], 4, 3)
    assert res.is_identical(float_array([0], [0], [2], 4, 3))

    res = float_array([0], [8], [0], 4, 3) * float_array([0], [0], [2], 4, 3)
    assert res.is_identical(float_array([0], [0], [4], 4, 3))

    # 4.0 x subn
    res = float_array([0], [9], [0], 4, 3) * float_array([0], [0], [1], 4, 3)
    assert res.is_identical(float_array([0], [0], [4], 4, 3))

    # subnormal becoming normal
    res = float_array([0], [10], [0], 4, 3) * float_array([0], [0], [1], 4, 3)
    assert res.is_identical(float_array([0], [1], [0], 4, 3))

    # 0.5 x subn
    res = float_array([0], [6], [0], 4, 3) * float_array([0], [0], [4], 4, 3)
    assert res.is_identical(float_array([0], [0], [2], 4, 3))

    # 0.25 x subn
    res = float_array([0], [5], [0], 4, 3) * float_array([0], [0], [4], 4, 3)
    assert res.is_identical(float_array([0], [0], [1], 4, 3))

    # 0.125 x subn
    res = float_array([0], [4], [0], 4, 3) * float_array([0], [0], [4], 4, 3)
    assert res.is_identical(float_array([0], [0], [0], 4, 3))

    # Two normal numbers that generate carry, but with subnormal result
    a = float_array([1], [2], [957], exp_bits=5, man_bits=10)
    b = float_array([0], [12], [1015], 5, 10)
    res = a * b
    assert res.is_identical(float_array([1], [0], [986], 5, 10))

    # Subnormal becoming normal after quantization
    x = float_array(
        [0], [0], [4503599627370495], exp_bits=11, man_bits=52
    )  # (2.22507e-308)
    y = float_array(
        [0], [1023], [1], exp_bits=11, man_bits=52
    )  # Slightly larger than 1
    res = x * y
    assert res.is_identical(float_array([0], [1], [0], exp_bits=11, man_bits=52))


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_mul_scalar(
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    a = float_array.from_float([0.5, 1.5, 5], 8, 10)
    b = float_scalar.from_float(8, 9, 8)
    assert (a * b).is_identical(float_array.from_float([4, 12, 40], 9, 10))
    assert (b * a).is_identical(float_array.from_float([4, 12, 40], 9, 10))

    a = float_array.from_float([0, 1.75, -7.75], 8, 10)
    b = float_scalar.from_float(7.5, 9, 8)
    assert (a * b).is_identical(
        float_array([0, 0, 1], [0, 258, 260], [0, 656, 836], exp_bits=9, man_bits=10)
    )
    assert (b * a).is_identical(
        float_array([0, 0, 1], [0, 258, 260], [0, 656, 836], exp_bits=9, man_bits=10)
    )

    a = float_array.from_float([0.5, 1.5, 5], 10, 35)
    b = float_scalar.from_float(8, 10, 35)
    res = a * b
    assert res.is_identical(float_array.from_float([4, 12, 40], 10, 35))
    assert (b * a).is_identical(float_array.from_float([4, 12, 40], 10, 35))

    a = float_array.from_float([0.5, 1.5, 5], 8, 10)
    b = float_scalar.from_float(0, 9, 8)
    res = a * b
    assert res.is_identical(float_array.from_float([0, 0, 0], 9, 10))
    assert (b * a).is_identical(float_array.from_float([0, 0, 0], 9, 10))

    if float_array is APyFloatArray:
        a = float_array.from_float([0.5, 0, -5], 8, 10)
        b = float_scalar.from_float(float("inf"), 9, 8)
        res = a * b
        assert res.is_identical(
            float_array.from_float([float("inf"), float("nan"), -float("inf")], 9, 10)
        )
        assert (b * a).is_identical(
            float_array.from_float([float("inf"), float("nan"), -float("inf")], 9, 10)
        )

        a = float_array.from_float([0.5, 0, -5], 8, 10)
        b = float_scalar.from_float(float("nan"), 9, 8)
        res = a * b
        assert res.is_identical(
            float_array.from_float([float("nan"), float("nan"), -float("nan")], 9, 10)
        )
        assert (b * a).is_identical(
            float_array.from_float([float("nan"), float("nan"), -float("nan")], 9, 10)
        )

        a = float_array.from_float([float("inf"), float("nan"), -float("inf")], 8, 10)
        b = float_scalar.from_float(0, 9, 8)
        res = a * b
        assert res.is_identical(
            float_array.from_float([float("nan"), float("nan"), -float("nan")], 9, 10)
        )
        assert (b * a).is_identical(
            float_array.from_float([float("nan"), float("nan"), -float("nan")], 9, 10)
        )

        a = float_array.from_float([float("inf"), float("nan"), -float("inf")], 8, 10)
        b = float_scalar(0, 3, 27, 9, 8)
        res = a * b
        assert res.is_identical(
            float_array.from_float([float("inf"), float("nan"), -float("inf")], 9, 10)
        )
        assert (b * a).is_identical(
            float_array.from_float([float("inf"), float("nan"), -float("inf")], 9, 10)
        )

        a = float_array([0, 1], [7, 6], [0, 31], 4, 5)
        b = float_scalar(0, 0, 5, 4, 5)
        answer = float_array([0, 1], [0, 0], [5, 5], 4, 5)
        res = a * b
        assert res.is_identical(answer)
        assert (b * a).is_identical(answer)

        a = float_array([0, 1], [4, 0], [0, 31], 4, 5)
        b = float_scalar(0, 0, 5, 4, 5)
        answer = float_array([0, 1], [0, 0], [1, 0], 4, 5)
        res = a * b
        assert res.is_identical(answer)
        assert (b * a).is_identical(answer)

        a = float_array([0, 1], [6, 7], [31, 0], 4, 5)
        b = float_scalar(0, 7, 31, 4, 5)
        answer = float_array([0, 1], [7, 7], [30, 31], 4, 5)
        res = a * b
        assert res.is_identical(answer)
        assert (b * a).is_identical(answer)

    a = float_array([0, 1], [7, 12], [30, 14], 4, 5)
    b = float_scalar(0, 7, 1, 4, 5)
    answer = float_array([0, 1], [8, 12], [0, 15], exp_bits=4, man_bits=5, bias=7)
    res = a * b
    assert res.is_identical(answer)
    assert (b * a).is_identical(answer)

    a = float_array([0, 1], [7, 12], [30, 14], 4, 5)
    b = float_scalar(1, 12, 14, 4, 5)
    answer = float_array([1, 0], [13, 15], [13, 0], exp_bits=4, man_bits=5, bias=7)
    res = a * b
    assert res.is_identical(answer)
    assert (b * a).is_identical(answer)

    # 1.0 x subn
    res = float_scalar(0, 7, 0, 4, 3) * float_array([0], [0], [1], 4, 3)
    assert res.is_identical(float_array([0], [0], [1], 4, 3))

    res = float_scalar(0, 7, 0, 4, 3) * float_array([0], [0], [2], 4, 3)
    assert res.is_identical(float_array([0], [0], [2], 4, 3))

    # 2.0 x subn
    res = float_scalar(0, 8, 0, 4, 3) * float_array([0], [0], [1], 4, 3)
    assert res.is_identical(float_array([0], [0], [2], 4, 3))

    res = float_scalar(0, 8, 0, 4, 3) * float_array([0], [0], [2], 4, 3)
    assert res.is_identical(float_array([0], [0], [4], 4, 3))

    # 4.0 x subn
    res = float_scalar(0, 9, 0, 4, 3) * float_array([0], [0], [1], 4, 3)
    assert res.is_identical(float_array([0], [0], [4], 4, 3))

    # subnormal becoming normal
    res = float_scalar(0, 10, 0, 4, 3) * float_array([0], [0], [1], 4, 3)
    assert res.is_identical(float_array([0], [1], [0], 4, 3))

    # 0.5 x subn
    res = float_scalar(0, 6, 0, 4, 3) * float_array([0], [0], [4], 4, 3)
    assert res.is_identical(float_array([0], [0], [2], 4, 3))

    # 0.25 x subn
    res = float_scalar(0, 5, 0, 4, 3) * float_array([0], [0], [4], 4, 3)
    assert res.is_identical(float_array([0], [0], [1], 4, 3))

    # 0.125 x subn
    res = float_scalar(0, 4, 0, 4, 3) * float_array([0], [0], [4], 4, 3)
    assert res.is_identical(float_array([0], [0], [0], 4, 3))

    # Two normal numbers that generate carry, but with subnormal result
    a = float_array([1], [2], [957], 5, 10)
    b = float_array([0], [12], [1015], 5, 10)
    res = a * b
    assert res.is_identical(float_array([1], [0], [986], 5, 10))

    # Subnormal becoming normal after quantization
    x = float_array(
        [0], [0], [4503599627370495], exp_bits=11, man_bits=52
    )  # (2.22507e-308)
    y = float_scalar(0, 1023, 1, exp_bits=11, man_bits=52)  # Slightly larger than 1
    res = x * y
    assert res.is_identical(float_array([0], [1], [0], exp_bits=11, man_bits=52))


@pytest.mark.float_array
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_array_div(float_array: type[APyCFloatArray]):
    a = float_array.from_float([3, -0.09375, -12.5, 96], 6, 6)
    b = float_array.from_float([1, 0.125, 2.5, 12], 5, 7)
    answer = float_array.from_float([3, -0.75, -5, 8], 6, 7)
    assert (a / b).is_identical(answer)

    a = float_array.from_float(
        [
            [6, 5, 22.5],
            [16, -100, -36],
        ],
        exp_bits=8,
        man_bits=8,
    )
    b = float_array.from_float(
        [
            [6, 2.5, 7.5],
            [-4.0, 20, 6.0],
        ],
        exp_bits=8,
        man_bits=8,
    )
    answer = float_array.from_float(
        [
            [1.0, 2.0, 3.0],
            [-4.0, -5.0, -6.0],
        ],
        exp_bits=8,
        man_bits=8,
    )
    assert (a / b).is_identical(answer, ignore_zero_sign=True)

    res = float_array([0], [1], [1023], exp_bits=5, man_bits=10) / float_array(
        [0], [16], [0], exp_bits=5, man_bits=10
    )
    assert res.is_identical(float_array([0], [1], [0], exp_bits=5, man_bits=10))

    # -2 / -8.98847e+307
    res = float_array(
        [1], [1023], [4503599627370495], exp_bits=11, man_bits=52
    ) / float_array([1], [2046], [0], exp_bits=11, man_bits=52)
    assert res.is_identical(
        float_array([0], [1], [0], exp_bits=11, man_bits=52), ignore_zero_sign=True
    )


@pytest.mark.float_array
@pytest.mark.float_div
@pytest.mark.parametrize("m", [3, 31, 32, 52, 61])
@pytest.mark.parametrize("mode", [QuantizationMode.RND_CONV, QuantizationMode.TO_ZERO])
def test_array_div_same_format(m, mode):
    # Mix normal quotients, halfway subnormals, overflow and special values
    # in the same loop, including both directions of scalar broadcasting.
    one = 1 << m
    values = [
        APyFloat(0, 12, 0, 5, m, bias=12),  # 1
        APyFloat(1, 12, one // 2, 5, m, bias=12),  # -1.5
        APyFloat(0, 13, 0, 5, m, bias=12),  # 2
        APyFloat(0, 1, 1, 5, m, bias=12),
        APyFloat(0, 1, one - 1, 5, m, bias=12),
        APyFloat(0, 30, one - 1, 5, m, bias=12),
        APyFloat(1, 0, 1, 5, m, bias=12),
        APyFloat(1, 0, 0, 5, m, bias=12),
        APyFloat(0, 31, 0, 5, m, bias=12),
        APyFloat(0, 31, 1, 5, m, bias=12),
    ]
    a = APyFloatArray.from_bits([v.to_bits() for v in values], 5, m, bias=12)
    with APyFloatQuantizationContext(mode):
        expected = [[(x / y).to_bits() for y in values] for x in values]
        assert (a[:-1] / a[1:]).to_bits() == [
            row[i + 1] for i, row in enumerate(expected[:-1])
        ]
        assert (a.reshape((len(values), 1)) / a).to_bits() == expected
        assert (values[0] / a).to_bits() == expected[0]
        assert (a / values[2]).to_bits() == [row[2] for row in expected]


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_div_scalar(
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    a = float_array.from_float([4, 12, 40], 9, 10)
    b = float_scalar.from_float(8, 9, 8)
    assert (a / b).is_identical(float_array.from_float([0.5, 1.5, 5], 9, 10))

    res = float_array([0], [1], [1023], exp_bits=5, man_bits=10) / float_scalar(
        0, 16, 0, exp_bits=5, man_bits=10
    )
    assert res.is_identical(float_array([0], [1], [0], exp_bits=5, man_bits=10))

    if float_array is APyFloatArray:
        # -2 / -8.98847e+307
        res = float_array(
            [1], [1023], [4503599627370495], exp_bits=11, man_bits=52
        ) / float_scalar(1, 2046, 0, exp_bits=11, man_bits=52)
        assert res.is_identical(float_array([0], [1], [0], exp_bits=11, man_bits=52))


@pytest.mark.float_array
def test_array_div_scalar_special_cases():
    a = APyFloatArray.from_float([0, float("inf"), float("nan"), 1], 9, 10)
    b = APyFloat.from_float(0, 9, 8)
    res = APyFloatArray.from_float(
        [float("nan"), float("inf"), float("nan"), float("inf")], 9, 10
    )
    assert res.is_identical(a / b)

    b = APyFloat.from_float(1, 9, 8)
    assert a.is_identical(a / b)

    b = APyFloat.from_float(float("nan"), 9, 8)
    res = APyFloatArray.from_float(
        [float("nan"), float("nan"), float("nan"), float("nan")], 9, 10
    )
    assert res.is_identical(a / b)

    b = APyFloat.from_float(float("inf"), 9, 8)
    res = APyFloatArray.from_float([0, float("nan"), float("nan"), 0], 9, 10)
    assert res.is_identical(a / b)


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_rdiv_scalar(
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    a = float_array.from_float([4, 5, 32], 9, 10)
    b = float_scalar.from_float(8, 5, 8)
    assert (b / a).is_identical(float_array.from_float([2, 1.6, 0.25], 9, 10))


@pytest.mark.float_array
def test_array_rdiv_scalar_special_cases():
    a = APyFloatArray.from_float([0, float("inf"), float("nan"), 1], 9, 10)
    b = APyFloat.from_float(0, 9, 8)
    res = APyFloatArray.from_float([float("nan"), 0, float("nan"), 0], 9, 10)
    assert res.is_identical(b / a)

    b = APyFloat.from_float(1, 9, 8)
    res = APyFloatArray.from_float([float("inf"), 0, float("nan"), 1], 9, 10)
    assert res.is_identical(b / a)

    b = APyFloat.from_float(float("nan"), 9, 8)
    res = APyFloatArray.from_float(
        [float("nan"), float("nan"), float("nan"), float("nan")], 9, 10
    )
    assert res.is_identical(b / a)

    b = APyFloat.from_float(float("inf"), 9, 8)
    res = APyFloatArray.from_float(
        [float("inf"), float("nan"), float("nan"), float("inf")], 9, 10
    )
    assert res.is_identical(b / a)


@pytest.mark.float_array
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_unary_negation(float_array: type[APyCFloatArray]):
    a = float_array.from_float([-4.25, 12, -5.5], 9, 10)
    assert (-(-a)).is_identical(a)
    b = float_array.from_float([4.25, -12, 5.5], 9, 10)
    assert (-a).is_identical(b, ignore_zero_sign=True)


@pytest.mark.float_array
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_unary_positive(float_array: type[APyCFloatArray]):
    a = float_array.from_float([-4.25, 12, -5.5], 9, 10)
    assert (+a).is_identical(a)


@pytest.mark.float_array
def test_abs():
    a = APyFloatArray.from_float([-4.25, 12, -5.5], 9, 10)
    b = APyFloatArray.from_float([4.25, 12, 5.5], 9, 10)
    assert abs(a).is_identical(b)


@pytest.mark.float_array
def test_unary_sign_bits():
    # All E4M3 encodings, including signed zeros and every NaN payload.
    bits = [list(range(128)), list(range(128, 256))]
    a = APyFloatArray.from_bits(bits, 4, 3, bias=6)
    magnitudes = APyFloatArray.from_bits([bits[0], bits[0]], 4, 3, bias=6)
    assert abs(a).is_identical(magnitudes)
    assert (-a).is_identical(APyFloatArray.from_bits(bits[::-1], 4, 3, bias=6))
    assert a.to_bits() == bits


@pytest.mark.float_array
def test_unary_sign_empty():
    a = APyFloatArray.from_float([], 4, 3, bias=6)
    assert abs(a).is_identical(a)
    assert (-a).is_identical(a)


@pytest.mark.float_mul
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_array_mul_with_one(float_array: type[APyCFloatArray]):
    """Test multiplication with one."""
    a = float_array([0], [7], [0], 4, 4)  # One
    for exp in reversed(range(15)):  # Skip nan/inf
        for man in reversed(range(16)):
            b = float_array([0], [exp], [man], 4, 4)
            assert (a * b).is_identical(b)
            assert (b * a).is_identical(b)


@pytest.mark.float_mul
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_scalar_array_mul_with_one(
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    """Test multiplication with one."""
    a = float_scalar(0, 7, 0, 4, 4)  # Scalar one
    for exp in reversed(range(15)):  # Skip nan/inf
        for man in reversed(range(16)):
            b = float_array([0], [exp], [man], 4, 4)
            res = a * b
            assert res.is_identical(b)
            assert (b * a).is_identical(b)


@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_array_infinity_saturation_cast(float_array: type[APyCFloatArray]):
    # Big positive number should become infinity
    res = float_array([0], [30], [2], 5, 2).cast(4, 2)
    assert res.is_identical(float_array([0], [15], [0], 4, 2))

    # Big negative number should become infinity
    res = float_array([1], [30], [2], 5, 2).cast(4, 2)
    assert res.is_identical(float_array([1], [15], [0], 4, 2))

    with APyFloatQuantizationContext(QuantizationMode.TO_ZERO):
        # Big positive number should saturate
        res = float_array([0], [30], [2], 5, 2).cast(4, 2)
        assert res.is_identical(float_array([0], [14], [3], 4, 2))

        # Big negative number should saturate
        res = float_array([1], [30], [2], 5, 2).cast(4, 2)
        assert res.is_identical(float_array([1], [14], [3], 4, 2))


@pytest.mark.float_mul
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_infinity_saturation_mul(
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    # Array x Scalar
    # Big positive number should become infinity
    res = float_array([0], [30], [2], 5, 2) * float_scalar(0, 30, 3, 5, 2)
    assert res.is_identical(float_array([0], [31], [0], 5, 2))

    # Big negative number should become infinity
    res = float_array([1], [30], [2], 5, 2) * float_scalar(0, 30, 3, 5, 2)
    assert res.is_identical(float_array([1], [31], [0], 5, 2))

    with APyFloatQuantizationContext(QuantizationMode.TO_ZERO):
        # Big positive number should saturate
        res = float_array([0], [30], [2], 5, 2) * float_scalar(0, 30, 3, 5, 2)
        assert res.is_identical(float_array([0], [30], [3], 5, 2))

        # Big negative number should saturate
        res = float_array([1], [30], [2], 5, 2) * float_scalar(0, 30, 3, 5, 2)
        assert res.is_identical(float_array([1], [30], [3], 5, 2))

    # Array x Array
    # Big positive number should become infinity
    res = float_array([0], [30], [2], 5, 2) * float_array([0], [30], [2], 5, 2)
    assert res.is_identical(float_array([0], [31], [0], 5, 2))

    # Big negative number should become infinity
    res = float_array([1], [30], [2], 5, 2) * float_array([0], [30], [2], 5, 2)
    assert res.is_identical(float_array([1], [31], [0], 5, 2))

    with APyFloatQuantizationContext(QuantizationMode.TO_ZERO):
        # Big positive number should saturate
        res = float_array([0], [30], [2], 5, 2) * float_array([0], [30], [2], 5, 2)
        assert res.is_identical(float_array([0], [30], [3], 5, 2))

        # Big negative number should saturate
        res = float_array([1], [30], [2], 5, 2) * float_array([0], [30], [2], 5, 2)
        assert res.is_identical(float_array([1], [30], [3], 5, 2))


@pytest.mark.float_mul
@pytest.mark.parametrize("with_scalar", [False, True])
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_mul_mixed_bias(
    with_scalar: bool,
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    # Test that the implementation doesn't do "x.cast() * y.cast()"
    x = float_array([0], [30], [0], exp_bits=5, man_bits=2, bias=14)

    if with_scalar:
        y = float_scalar(sign=0, exp=15, man=0, exp_bits=5, man_bits=2, bias=16)
    else:
        y = float_array([0], [15], [0], exp_bits=5, man_bits=2, bias=16)
    assert (_ := x * y).is_identical(
        float_array([0], [30], [0], exp_bits=5, man_bits=2, bias=15)
    )

    # Multiply two ones but with different formats
    x = float_array([0], [14], [0], exp_bits=5, man_bits=2, bias=14)

    if with_scalar:
        y = float_scalar(sign=0, exp=21, man=0, exp_bits=5, man_bits=2, bias=21)
    else:
        y = float_array([0], [21], [0], exp_bits=5, man_bits=2, bias=21)
    assert (_ := x * y).is_identical(
        float_array([0], [17], [0], exp_bits=5, man_bits=2, bias=17)
    )


@pytest.mark.float_mul
@pytest.mark.parametrize("with_scalar", [False, True])
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_mul_mixed_bias_overflow(
    with_scalar: bool,
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    """Test that a result can overflow to infinity due to a change in bias."""
    x = float_array([0], [21], [0], exp_bits=5, man_bits=2, bias=5)

    if with_scalar:
        y = float_scalar(sign=0, exp=25, man=0, exp_bits=5, man_bits=2, bias=25)
    else:
        y = float_array([0], [25], [0], exp_bits=5, man_bits=2, bias=25)

    # Multiply with one
    assert (_ := x * y).is_identical(
        float_array([0], [31], [0], exp_bits=5, man_bits=2, bias=15)
    )

    # Multiply with one but with larger bias difference
    if with_scalar:
        y = float_scalar(sign=0, exp=27, man=0, exp_bits=5, man_bits=2, bias=27)
    else:
        y = float_array([0], [27], [0], exp_bits=5, man_bits=2, bias=27)
    assert (_ := x * y).is_identical(
        float_array([0], [31], [0], exp_bits=5, man_bits=2, bias=16)
    )

    # Should become one
    x = float_array([0], [30], [0], exp_bits=5, man_bits=2, bias=3)

    if with_scalar:
        y = float_scalar(sign=0, exp=1, man=0, exp_bits=5, man_bits=2, bias=28)
    else:
        y = float_array([0], [1], [0], exp_bits=5, man_bits=2, bias=28)
    assert (_ := x * y).is_identical(
        float_array([0], [15], [0], exp_bits=5, man_bits=2)
    )


@pytest.mark.float_add
@pytest.mark.float_sub
@pytest.mark.float_array
@pytest.mark.parametrize("man", [10, 60])
@pytest.mark.parametrize("with_scalar", [False, True])
@pytest.mark.parametrize(("float_array", "float_scalar"), [(APyFloatArray, APyFloat)])
def test_array_add_sub_zero_sign(
    man: int,
    with_scalar: bool,
    float_array: type[APyFloatArray],
    float_scalar: type[APyFloat],
):
    pos_zero = float_array([0], [0], [0], 5, 10)
    neg_zero = float_array([1], [0], [0], 5, man)
    non_zero = float_array.from_float([1.0], 5, man)

    # Scalar equivalents
    pos_zero_scal = float_scalar(0, 0, 0, 5, 10)
    neg_zero_scal = float_scalar(1, 0, 0, 5, man)
    non_zero_scal = APyFloat.from_float(1.0, 5, man)

    modes = (
        QuantizationMode.TIES_EVEN,
        QuantizationMode.TO_ZERO,
        QuantizationMode.TO_POS,
    )

    for mode in modes:
        with APyFloatQuantizationContext(mode):
            rhs = pos_zero_scal if with_scalar else pos_zero
            assert not (_ := pos_zero + rhs)[0].sign
            rhs = neg_zero_scal if with_scalar else neg_zero
            assert not (_ := pos_zero + rhs)[0].sign
            rhs = pos_zero_scal if with_scalar else pos_zero
            assert not (_ := neg_zero + rhs)[0].sign
            rhs = neg_zero_scal if with_scalar else neg_zero
            assert (_ := neg_zero + rhs)[0].sign

            rhs = pos_zero_scal if with_scalar else pos_zero
            assert not (_ := pos_zero - rhs)[0].sign
            rhs = neg_zero_scal if with_scalar else neg_zero
            assert not (_ := pos_zero - rhs)[0].sign
            rhs = pos_zero_scal if with_scalar else pos_zero
            assert (_ := neg_zero - rhs)[0].sign
            rhs = neg_zero_scal if with_scalar else neg_zero
            assert not (_ := neg_zero - rhs)[0].sign

            rhs = non_zero_scal if with_scalar else non_zero
            assert not (_ := non_zero + (-rhs))[0].sign

    with APyFloatQuantizationContext(QuantizationMode.TO_NEG):
        rhs = pos_zero_scal if with_scalar else pos_zero
        assert not (_ := pos_zero + rhs)[0].sign
        rhs = neg_zero_scal if with_scalar else neg_zero
        assert (_ := pos_zero + rhs)[0].sign
        rhs = pos_zero_scal if with_scalar else pos_zero
        assert (_ := neg_zero + rhs)[0].sign
        rhs = neg_zero_scal if with_scalar else neg_zero
        assert (_ := neg_zero + rhs)[0].sign

        rhs = pos_zero_scal if with_scalar else pos_zero
        assert (_ := pos_zero - pos_zero)[0].sign
        rhs = neg_zero_scal if with_scalar else neg_zero
        assert not (_ := pos_zero - rhs)[0].sign
        rhs = pos_zero_scal if with_scalar else pos_zero
        assert (_ := neg_zero - rhs)[0].sign
        rhs = neg_zero_scal if with_scalar else neg_zero
        assert (_ := neg_zero - rhs)[0].sign

        rhs = non_zero_scal if with_scalar else non_zero
        assert (_ := non_zero - rhs)[0].sign


@pytest.mark.float_array
@pytest.mark.float_add
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_infinity_saturation_add(
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    # Array x Scalar
    # Big positive number should become infinity
    res = float_array([0], [30], [2], 5, 2) + float_scalar(0, 30, 3, 5, 2)
    assert res.is_identical(float_array([0], [31], [0], 5, 2))

    # Big negative number should become infinity
    res = float_array([1], [30], [2], 5, 2) + float_scalar(1, 30, 3, 5, 2)
    assert res.is_identical(float_array([1], [31], [0], 5, 2))

    with APyFloatQuantizationContext(QuantizationMode.TO_ZERO):
        # Big positive number should saturate
        res = float_array([0], [30], [2], 5, 2) + float_scalar(0, 30, 3, 5, 2)
        assert res.is_identical(float_array([0], [30], [3], 5, 2))

        # Big negative number should saturate
        res = float_array([1], [30], [2], 5, 2) + float_scalar(1, 30, 3, 5, 2)
        assert res.is_identical(float_array([1], [30], [3], 5, 2))

    # Array x Array
    # Big positive number should become infinity
    res = float_array([0], [30], [2], 5, 2) + float_array([0], [30], [2], 5, 2)
    assert res.is_identical(float_array([0], [31], [0], 5, 2))

    # Big negative number should become infinity
    res = float_array([1], [30], [2], 5, 2) + float_array([1], [30], [2], 5, 2)
    assert res.is_identical(float_array([1], [31], [0], 5, 2))

    with APyFloatQuantizationContext(QuantizationMode.TO_ZERO):
        # Big positive number should saturate
        res = float_array([0], [30], [2], 5, 2) + float_array([0], [30], [2], 5, 2)
        assert res.is_identical(float_array([0], [30], [3], 5, 2))

        # Big negative number should saturate
        res = float_array([1], [30], [2], 5, 2) + float_array([1], [30], [2], 5, 2)
        assert res.is_identical(float_array([1], [30], [3], 5, 2))


@pytest.mark.float_array
@pytest.mark.float_div
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_infinity_saturation_div(
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    # Array x Scalar
    # Big positive number should become infinity
    res = float_array([0], [30], [2], 5, 2) / float_scalar(0, 1, 3, 5, 2)
    assert res.is_identical(float_array([0], [31], [0], 5, 2))

    # Big negative number should become infinity
    res = float_array([1], [30], [2], 5, 2) / float_scalar(0, 1, 3, 5, 2)
    assert res.is_identical(float_array([1], [31], [0], 5, 2))

    with APyFloatQuantizationContext(QuantizationMode.TO_ZERO):
        # Big positive number should saturate
        res = float_array([0], [30], [2], 5, 2) / float_scalar(0, 1, 3, 5, 2)
        assert res.is_identical(float_array([0], [30], [3], 5, 2))

        # Big negative number should saturate
        res = float_array([1], [30], [2], 5, 2) / float_scalar(0, 1, 3, 5, 2)
        assert res.is_identical(float_array([1], [30], [3], 5, 2))

    # Array x Array
    # Big positive number should become infinity
    res = float_array([0], [30], [2], 5, 2) / float_array([0], [1], [2], 5, 2)
    assert res.is_identical(float_array([0], [31], [0], 5, 2))

    # Big negative number should become infinity
    res = float_array([1], [30], [2], 5, 2) / float_array([0], [1], [2], 5, 2)
    assert res.is_identical(float_array([1], [31], [0], 5, 2))

    with APyFloatQuantizationContext(QuantizationMode.TO_ZERO):
        # Big positive number should saturate
        res = float_array([0], [30], [2], 5, 2) / float_array([0], [1], [2], 5, 2)
        assert res.is_identical(float_array([0], [30], [3], 5, 2))

        # Big negative number should saturate
        res = float_array([1], [30], [2], 5, 2) / float_array([0], [1], [2], 5, 2)
        assert res.is_identical(float_array([1], [30], [3], 5, 2))


@pytest.mark.float_array
@pytest.mark.float_add
@pytest.mark.parametrize("with_scalar", [False, True])
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_add_mixed_bias_overflow(
    with_scalar: bool,
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    """Test that a result can overflow to infinity due to a change in bias."""
    x = float_array([0], [21], [0], exp_bits=5, man_bits=2, bias=5)

    if with_scalar:
        y = float_scalar(sign=0, exp=0, man=0, exp_bits=5, man_bits=2, bias=25)
    else:
        y = float_array([0], [0], [0], exp_bits=5, man_bits=2, bias=25)

    # Add with zero
    assert (_ := x + y).is_identical(
        float_array([0], [31], [0], exp_bits=5, man_bits=2, bias=15)
    )

    # Add with zero but with larger bias difference
    if with_scalar:
        y = float_scalar(sign=0, exp=0, man=0, exp_bits=5, man_bits=2, bias=27)
    else:
        y = float_array([0], [0], [0], exp_bits=5, man_bits=2, bias=27)
    assert (_ := x + y).is_identical(
        float_array([0], [31], [0], exp_bits=5, man_bits=2, bias=16)
    )

    # Add with small normal number
    if with_scalar:
        y = float_scalar(sign=0, exp=1, man=1, exp_bits=5, man_bits=2, bias=28)
    else:
        y = float_array([0], [1], [1], exp_bits=5, man_bits=2, bias=28)
    assert (_ := x + y).is_identical(
        float_array([0], [31], [0], exp_bits=5, man_bits=2, bias=16)
    )

    # Add with subnormal number
    if with_scalar:
        y = float_scalar(sign=0, exp=0, man=1, exp_bits=5, man_bits=2, bias=28)
    else:
        y = float_array([0], [0], [1], exp_bits=5, man_bits=2, bias=28)
    assert (_ := x + y).is_identical(
        float_array([0], [31], [0], exp_bits=5, man_bits=2, bias=16)
    )


@pytest.mark.float_array
@pytest.mark.float_add
@pytest.mark.parametrize("with_scalar", [False, True])
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_add_mixed_bias_underflow(
    with_scalar: bool,
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    """Test that a result can become zero due to a change in bias."""
    x = float_array([0], [0], [0], exp_bits=5, man_bits=2, bias=5)

    if with_scalar:
        y = float_scalar(sign=0, exp=1, man=1, exp_bits=5, man_bits=2, bias=25)
    else:
        y = float_array([0], [1], [1], exp_bits=5, man_bits=2, bias=25)

    # Add with zero
    assert (_ := x + y).is_identical(
        float_array([0], [0], [0], exp_bits=5, man_bits=2, bias=15)
    )

    # Add with zero but with larger bias difference
    if with_scalar:
        y = float_scalar(sign=0, exp=1, man=1, exp_bits=5, man_bits=2, bias=27)
    else:
        y = float_array([0], [1], [1], exp_bits=5, man_bits=2, bias=28)
    assert (_ := x + y).is_identical(
        float_array([0], [0], [0], exp_bits=5, man_bits=2, bias=16)
    )

    # Add with subnormal number
    if with_scalar:
        y = float_scalar(sign=0, exp=0, man=1, exp_bits=5, man_bits=2, bias=28)
    else:
        y = float_array([0], [0], [1], exp_bits=5, man_bits=2, bias=28)
    assert (_ := x + y).is_identical(
        float_array([0], [0], [0], exp_bits=5, man_bits=2, bias=16)
    )


@pytest.mark.float_array
@pytest.mark.float_sub
@pytest.mark.parametrize("with_scalar", [False, True])
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_sub_mixed_bias(
    with_scalar: bool,
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    # Test that the implementation doesn't do "x.cast() - y.cast()"
    x = float_array([0], [30], [0], exp_bits=5, man_bits=2, bias=14)

    if with_scalar:
        y = float_scalar(sign=0, exp=30, man=0, exp_bits=5, man_bits=2, bias=16)
    else:
        y = float_array([0], [30], [0], exp_bits=5, man_bits=2, bias=16)

    assert (_ := x - y).is_identical(
        float_array([0], [30], [2], exp_bits=5, man_bits=2, bias=15)
    )

    # Test subtraction when two numbers are equal but with different formats
    x = float_array([0], [14], [0], exp_bits=5, man_bits=2, bias=14)

    if with_scalar:
        y = float_scalar(sign=0, exp=21, man=0, exp_bits=5, man_bits=2, bias=21)
    else:
        y = float_array([0], [21], [0], exp_bits=5, man_bits=2, bias=21)

    assert (_ := x - y).is_identical(
        float_array([0], [0], [0], exp_bits=5, man_bits=2, bias=17)
    )


@pytest.mark.float_array
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_array_operation_with_numbers(float_array: type[APyCFloatArray]):
    a = float_array([0], [15], [2], 5, 2)  # 1.75

    # Integer identities
    assert (a + 0).is_identical(a)
    assert (0 + a).is_identical(a)
    assert (a - 0).is_identical(a)
    assert (0 - a).is_identical(-a, ignore_zero_sign=True)
    assert (a * 1).is_identical(a)
    assert (1 * a).is_identical(a)
    assert (a / 1).is_identical(a)

    # Operations with integers
    q_eight = 9  # Should quantize to eight
    eight = float_array([0], [18], [0], 5, 2)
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
    assert (_ := q_zero - a).is_identical(-a, ignore_zero_sign=True)
    assert (_ := a * q_one).is_identical(a)
    assert (_ := q_one * a).is_identical(a)
    assert (_ := a / q_one).is_identical(a)
    assert (_ := q_one / a).is_identical(float_array([0], [14], [1], 5, 2))


@pytest.mark.parametrize(
    "op", [operator.add, operator.sub, operator.mul, operator.truediv]
)
@pytest.mark.parametrize(
    "z", [2 + 0j, 0.3 - 1.1j, APyCFloat.from_complex(1 + 2j, 6, 9)]
)
def test_real_array_complex_scalar(op, z):
    values = [[1.25, -2.5], [3, 0.5]]
    a = APyFloatArray.from_float(values, exp_bits=5, man_bits=3, bias=12)
    promoted = APyCFloatArray.from_float(values, spec=a)
    assert op(a, z).is_identical(op(promoted, z))
    assert op(z, a).is_identical(op(z, promoted))


@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_operation_with_numpy(float_array: type[APyCFloatArray]):
    np = pytest.importorskip("numpy")
    a = float_array.from_float([1, 3, -7], 3, 8)
    n = np.array([0.3, 0.5, 0.7])
    nfp = float_array.from_array(n, 3, 8)

    assert (a + n).is_identical(a + nfp)
    assert (a - n).is_identical(a - nfp)
    assert (a * n).is_identical(a * nfp)
    assert (a / n).is_identical(a / nfp)
