import pytest

from apytypes import (
    APyCFixed,
    APyCFixedArray,
    APyFixed,
    APyFixedAccumulatorContext,
    APyFixedArray,
    OverflowMode,
    QuantizationMode,
    fx,
    get_fixed_quantization_seed,
    outer,
    set_fixed_quantization_seed,
)


@pytest.mark.parametrize(
    ("bits_a", "bits_b"), [(7, 33), (9, 65), (64, 64), (128, 128), (193, 65)]
)
def test_real_signed_mac(bits_a: int, bits_b: int):
    a, b = 1 << (bits_a - 1), 1 << (bits_b - 1)
    rows = [[-a, a - 1, -a, -1], [1, -a, a - 1, 0]]
    cols = [[-b, -b, b - 1, 1], [-b, b - 1, -b, -1]]
    lhs = APyFixedArray(rows, int_bits=bits_a, frac_bits=0)
    rhs = APyFixedArray(cols, int_bits=bits_b, frac_bits=0)
    expected = APyFixedArray(
        [[sum(x * y for x, y in zip(row, col)) for col in cols] for row in rows],
        int_bits=bits_a + bits_b + 2,
        frac_bits=0,
    )
    assert (lhs @ rhs.T).is_identical(expected)
    assert (rhs @ lhs.T).is_identical(expected.T)


@pytest.mark.parametrize(
    ("lhs_type", "lhs_bits", "rhs_type", "rhs_bits", "expected"),
    [
        (APyFixedArray, 6, APyFixedArray, 4, 3),
        (APyCFixedArray, (6, 2), APyFixedArray, 4, (3, 1)),
        (APyCFixedArray, (6, 2), APyCFixedArray, (4, 4), (2, 4)),
    ],
)
def test_weighted_accumulator_exact_products(
    lhs_type, lhs_bits, rhs_type, rhs_bits, expected
):
    # Each product loses three zero bits: a random draw must never round it up.
    lhs = lhs_type([lhs_bits], bits=6, frac_bits=3)
    rhs = rhs_type([rhs_bits], bits=6, frac_bits=3)
    with APyFixedAccumulatorContext(
        bits=8, frac_bits=3, quantization=QuantizationMode.STOCH_WEIGHTED
    ):
        assert (lhs @ rhs).to_bits() == expected


@pytest.mark.parametrize(
    ("complex_lhs", "complex_rhs"), [(False, False), (True, False), (True, True)]
)
@pytest.mark.parametrize("bits", [6, 24, 48, 80])
@pytest.mark.parametrize("mode", list(QuantizationMode))
@pytest.mark.parametrize("overflow", list(OverflowMode))
def test_accumulator_product_quantization(
    complex_lhs, complex_rhs, bits, mode, overflow
):
    # Exercise one-, two- and multi-limb products, including shifts across limbs.
    scale = 1 << (bits - 6)
    a = APyCFixedArray(
        [(x * scale, y * scale) for x, y in [(3, -5), (-7, 1), (5, 6), (9, -3)]],
        bits=bits,
        frac_bits=bits - 3,
    )
    b = APyCFixedArray([(5, 2), (3, -5), (-3, 7), (1, 3)], bits=bits, frac_bits=3)
    lhs = a if complex_lhs else a.real
    rhs = b if complex_rhs else b.real
    # Force product and partial-sum overflow, except when it would stop the dot.
    acc_bits = 12 if overflow == OverflowMode.ERROR else 4
    fmt = {"bits": acc_bits, "frac_bits": 3, "overflow": overflow}
    # Round each combined product in order, real component before imaginary.
    previous_seed = get_fixed_quantization_seed()
    try:
        set_fixed_quantization_seed(17)
        products = (lhs * rhs).cast(quantization=mode, **fmt)
        expected = products[0]
        for term in products[1:]:
            expected = (expected + term).cast(**fmt)
        set_fixed_quantization_seed(17)
        with APyFixedAccumulatorContext(quantization=mode, **fmt):
            assert (lhs @ rhs).is_identical(expected)
    finally:
        set_fixed_quantization_seed(previous_seed)


@pytest.mark.parametrize("wide_bits", [37, 69])
@pytest.mark.parametrize("narrow_acc", [False, True])
def test_mixed_width_quantized_matmul(wide_bits, narrow_acc):
    # One two-limb operand on either side, with a one- or two-limb result.
    limit = 1 << (wide_bits - 1)
    rows = [[-limit, limit - 1, -3], [limit // 2, 1, -limit + 1]]
    cols = [[-128, -1, 63], [7, 126, -3]]
    x = APyFixedArray(rows, bits=wide_bits, frac_bits=wide_bits - 2)
    y = APyFixedArray(cols, bits=8, frac_bits=3)
    bits = 16 if narrow_acc else wide_bits + 3
    shift = wide_bits + 1 - (bits - 8)
    half = 1 << (shift - 1)
    expected = APyFixedArray(
        [
            [sum((a * b + half) >> shift for a, b in zip(row, col)) for col in cols]
            for row in rows
        ],
        bits=bits,
        int_bits=8,
    )
    with APyFixedAccumulatorContext(
        bits=bits,
        int_bits=8,
        quantization=QuantizationMode.RND,
        overflow=OverflowMode.WRAP,
    ):
        assert (x @ y.T).is_identical(expected)
        assert (y @ x.T).is_identical(expected.T)


@pytest.mark.parametrize("bits", [8, 32, 64, 65, 128, 129])
@pytest.mark.parametrize(
    "overflow", [OverflowMode.WRAP, OverflowMode.SAT, OverflowMode.NUMERIC_STD]
)
def test_accumulator_product_rescaling(bits, overflow):
    # The accumulator has the same width as the unshifted product.
    x = (1 << (bits - 5)) - 1
    real = APyFixedArray([x], bits=bits - 4, frac_bits=0)
    complex_lhs = APyCFixedArray([(x, -x)], bits=bits - 4, frac_bits=0)
    rhs = APyFixedArray([2], bits=4, frac_bits=0)

    with APyFixedAccumulatorContext(bits=bits, frac_bits=0, overflow=overflow):
        assert (real @ rhs).is_identical(APyFixed(2 * x, bits=bits, frac_bits=0))
        assert (complex_lhs @ rhs).is_identical(
            APyCFixed((2 * x, -2 * x), bits=bits, frac_bits=0)
        )

    # Even without a change of scale, JAM must still set the low bit.
    with APyFixedAccumulatorContext(
        bits=bits, frac_bits=0, overflow=overflow, quantization=QuantizationMode.JAM
    ):
        assert (real @ rhs).to_bits() == 2 * x + 1
        assert (complex_lhs @ rhs).to_bits() == (2 * x + 1, (1 << bits) - 2 * x + 1)

    # Keeping the bit count but adding fractional bits can still overflow.
    limit = 1 << (bits - 1)
    pos, neg = x << 5, -(x << 5)
    if overflow == OverflowMode.SAT:
        pos, neg = limit - 1, -limit
    elif overflow == OverflowMode.NUMERIC_STD:
        pos, neg = pos % limit, neg % limit - limit
    with APyFixedAccumulatorContext(bits=bits, frac_bits=4, overflow=overflow):
        assert (real @ rhs).is_identical(APyFixed(pos, bits=bits, frac_bits=4))
        assert (complex_lhs @ rhs).is_identical(
            APyCFixed((pos, neg), bits=bits, frac_bits=4)
        )


@pytest.mark.parametrize("bits", [2, 8, 16, 31, 32, 33, 63, 64, 65, 127, 128, 129])
def test_wrapped_accumulator_result_is_canonical_for_matmul(bits):
    value = 1 << (bits - 2)
    limit = 1 << (bits - 1)
    lhs = APyFixedArray([value, value], bits=bits, int_bits=bits)
    rhs = APyFixedArray([1, 1], bits=2, int_bits=2)
    expected = APyFixed(-limit, bits=bits, int_bits=bits)

    with APyFixedAccumulatorContext(
        bits=bits, int_bits=bits, overflow=OverflowMode.WRAP
    ):
        dot = lhs @ rhs
        matrix_lhs = APyFixedArray([[value, value]], bits=bits, int_bits=bits)
        matvec = matrix_lhs @ rhs
        matrix = matrix_lhs @ rhs.reshape((2, 1))

    for result in (dot, matvec[0], matrix[0, 0]):
        assert result.is_identical(expected)
        assert APyFixed(result.to_bits(), bits=bits, int_bits=bits).is_identical(
            expected
        )
        assert result.cast(bits=bits + 2, int_bits=bits + 2).is_identical(
            APyFixed(-limit, bits=bits + 2, int_bits=bits + 2)
        )


@pytest.mark.parametrize("bits", [3, 32, 33, 64, 65, 128, 129])
def test_error_accumulator_partial_sums(bits):
    limit = 1 << (bits - 1)
    a = APyFixedArray([limit - 1, 1, -1], bits=bits, frac_bits=0)
    z = APyCFixedArray([(0, -limit), (0, -1), (0, 1)], bits=bits, frac_bits=0)
    ones = APyCFixedArray([1, 1, 1], bits=2, frac_bits=0)
    with APyFixedAccumulatorContext(
        bits=bits, frac_bits=0, overflow=OverflowMode.ERROR
    ):
        # All products and the final exact sums fit, but the second additions do not.
        with pytest.raises(OverflowError):
            _ = a @ ones.real
        with pytest.raises(OverflowError):
            _ = z @ ones
        with pytest.raises(OverflowError):
            _ = z @ ones.real
        assert (a[1:] @ ones.real[1:]).is_identical(APyFixed(0, bits=bits, frac_bits=0))


def test_error_accumulator_product():
    a = APyFixedArray.from_float([1.875], bits=5, frac_bits=3)
    b = APyFixedArray([2], bits=3, frac_bits=0)
    with APyFixedAccumulatorContext(
        bits=3,
        frac_bits=0,
        quantization=QuantizationMode.RND,
        overflow=OverflowMode.ERROR,
    ):
        # The product 3.75 rounds to 4, outside the accumulator range.
        with pytest.raises(OverflowError):
            _ = a @ b


@pytest.mark.parametrize("lhs_type", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize("rhs_type", [APyFixedArray, APyCFixedArray])
def test_error_matmul_worker_overflow(lhs_type, rhs_type):
    # Exceed both thread-pool thresholds, with overflow only in the last column.
    lhs = lhs_type.from_float([[1] * 24] * 24, bits=3, frac_bits=0)
    rhs = rhs_type.from_float([[0] * 23 + [1]] * 24, bits=3, frac_bits=0)
    with APyFixedAccumulatorContext(bits=3, frac_bits=0, overflow=OverflowMode.ERROR):
        with pytest.raises(OverflowError):
            _ = lhs @ rhs
        assert not (lhs @ rhs[:, :-1]).any()


def test_saturating_dot_product():
    a = fx([1] * 10, bits=3, int_bits=3)
    with APyFixedAccumulatorContext(bits=3, int_bits=3, overflow=OverflowMode.SAT):
        result = a @ a
    assert result.is_identical(APyFixed(3, bits=3, int_bits=3))


@pytest.mark.parametrize("bits", [12, 16, 24, 32, 48, 56, 64, 80, 112, 128])
def test_saturating_exact_products(bits):
    # Each product fits. The first three terms saturate the sum, then the
    # fourth brings it back in range. Include both full and partial top limbs.
    x = 1 << (bits - 1)
    limit = 2 * x * x
    rows = [[-x, -x, -x, 1], [x - 1, x - 1, x - 1, -1]]
    lhs = APyFixedArray(rows, bits=bits, frac_bits=0)
    z = APyCFixedArray(list(zip(*rows)), bits=bits, frac_bits=0)
    rhs = APyFixedArray([-x] * 4, bits=bits, frac_bits=0)
    expected = (limit - 1 - x, -limit + x)
    with APyFixedAccumulatorContext(
        bits=2 * bits, frac_bits=0, overflow=OverflowMode.SAT
    ):
        assert (lhs @ rhs).is_identical(
            APyFixedArray(list(expected), bits=2 * bits, frac_bits=0)
        )
        assert (z @ rhs).is_identical(APyCFixed(expected, bits=2 * bits, frac_bits=0))


@pytest.mark.parametrize("bits", [3, 32, 33, 64, 65, 128, 129])
def test_saturating_accumulator_partial_sums(bits):
    # After overflowing in either direction, the last term moves the sum back
    # inside the range. Saturating only the final result would miss this.
    limit = 1 << (bits - 1)
    rows = [[limit - 1, 1, -1], [-limit, -1, 1]]
    lhs = APyFixedArray(rows, bits=bits, frac_bits=0)
    rhs = APyFixedArray([1, 1, 1], bits=2, frac_bits=0)
    expected = APyFixedArray([limit - 2, -limit + 1], bits=bits, frac_bits=0)
    with APyFixedAccumulatorContext(bits=bits, frac_bits=0, overflow=OverflowMode.SAT):
        assert (lhs @ rhs).is_identical(expected)
        assert (lhs @ rhs.reshape((3, 1))).is_identical(expected.reshape((2, 1)))

        z = APyCFixedArray(list(zip(*rows)), bits=bits, frac_bits=0)
        result = APyCFixed((limit - 2, -limit + 1), bits=bits, frac_bits=0)
        assert (z @ rhs).is_identical(result)
        assert (z @ APyCFixedArray([1, 1, 1], bits=2, frac_bits=0)).is_identical(result)

        # Clamp the overflowing second product before adding the opposite-signed
        # first term. Clamping only the sum would leave both components at a limit.
        pair = APyCFixedArray([(-1, 1), (-limit, limit - 1)], bits=bits, frac_bits=0)
        factors = APyCFixedArray([(1, 0), (-2, 0)], bits=2, frac_bits=0)
        assert (pair @ factors.real).is_identical(result)
        assert (pair @ factors).is_identical(result)


@pytest.mark.parametrize("bits", [3, 31, 32, 33, 63, 64, 65, 127, 128, 129])
def test_numeric_std_accumulator_partial_sums(bits):
    limit = 1 << (bits - 1)
    rows = [[limit - 1, 2, -2], [-limit, -2, 2]]
    lhs = APyFixedArray(rows, bits=bits, frac_bits=0)
    rhs = APyFixedArray([1, 1, 1], bits=2, frac_bits=0)
    z = APyCFixedArray(list(zip(*rows)), bits=bits, frac_bits=0)
    with APyFixedAccumulatorContext(
        bits=bits, frac_bits=0, overflow=OverflowMode.NUMERIC_STD
    ):
        # Keep the sign and the low bits: limit + 1 becomes 1, -limit - 2
        # becomes -2. The last term then changes the sign of each component.
        assert (lhs[0, :2] @ rhs[:2]).is_identical(APyFixed(1, bits=bits, frac_bits=0))
        assert (z[:2] @ rhs[:2]).is_identical(
            APyCFixed((1, -2), bits=bits, frac_bits=0)
        )
        expected = APyFixedArray([-1, 0], bits=bits, frac_bits=0)
        assert (lhs @ rhs).is_identical(expected)
        assert (lhs @ rhs.reshape((3, 1))).is_identical(expected.reshape((2, 1)))
        ones = APyCFixedArray([1, 1, 1], bits=2, frac_bits=0)
        assert (z @ ones).is_identical(APyCFixed((-1, 0), bits=bits, frac_bits=0))


@pytest.mark.parametrize("bits", [8, 65, 129])
def test_saturating_accumulator_large_left_shift(bits):
    # The shifted product exceeds both the operand storage and the accumulator.
    x = APyFixedArray([2], bits=bits, frac_bits=0)
    y = APyFixedArray([-3], bits=4, frac_bits=0)
    z = APyCFixedArray([(2, -2)], bits=bits, frac_bits=0)
    with APyFixedAccumulatorContext(bits=8, frac_bits=256, overflow=OverflowMode.SAT):
        assert (x @ y).is_identical(APyFixed(-128, bits=8, frac_bits=256))
        assert (z @ y).is_identical(APyCFixed((-128, 127), bits=8, frac_bits=256))


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_dimension_mismatch_raises(fixed_array: type[APyCFixedArray]):
    ##
    # Vector inner product mismatch
    #
    a = fixed_array([1, 2, 3], bits=10, int_bits=10)
    b = fixed_array([4, 5, 6, 7], bits=10, int_bits=10)

    with pytest.raises(
        ValueError,
        match=r"APyC?FixedArray.__matmul__: input shape mismatch, "
        + r"lhs: \(3,\), rhs: \(4,\)",
    ):
        _ = a @ b

    with pytest.raises(
        ValueError,
        match=r"APyC?FixedArray.__matmul__: input shape mismatch, "
        + r"lhs: \(4,\), rhs: \(3,\)",
    ):
        _ = b @ a

    ##
    # Vector-matrix and matrix-vector multiplication mismatch
    #
    a = fixed_array.from_float([1, 2, 3], int_bits=10, frac_bits=10)
    b = fixed_array.from_float([[1, 2, 3], [4, 5, 6]], int_bits=10, frac_bits=10)
    c = fixed_array.from_float([1, 2], int_bits=10, frac_bits=10)

    # Should not throw...
    _ = b @ a
    _ = c @ b

    with pytest.raises(
        ValueError,
        match=r"APyC?FixedArray.__matmul__: input shape mismatch, "
        + r"lhs: \(3,\), rhs: \(2, 3\)",
    ):
        _ = a @ b

    with pytest.raises(
        ValueError,
        match=r"APyC?FixedArray.__matmul__: input shape mismatch, "
        + r"lhs: \(2, 3\), rhs: \(2,\)",
    ):
        _ = b @ c

    ##
    # 2D matrix multiplication mismatch
    #
    a = fixed_array([[1, 2, 3], [4, 5, 6]], bits=10, int_bits=10)
    b = fixed_array.from_float([[1, 2], [3, 4], [5, 6]], bits=10, int_bits=10)

    # Should not throw...
    _ = a @ b
    _ = b @ a

    with pytest.raises(
        ValueError,
        match=r"APyC?FixedArray.__matmul__: input shape mismatch, "
        + r"lhs: \(2, 3\), rhs: \(2, 3\)",
    ):
        _ = a @ a

    with pytest.raises(
        ValueError,
        match=r"APyC?FixedArray.__matmul__: input shape mismatch, "
        + r"lhs: \(3, 2\), rhs: \(3, 2\)",
    ):
        _ = b @ b

    ##
    # >=2D matrix multiplications are not yet supported...
    #
    a = fixed_array.from_float(range(27), int_bits=10, frac_bits=10).reshape((3, 3, 3))
    with pytest.raises(
        ValueError,
        match=r"APyC?FixedArray.__matmul__: input shape mismatch, "
        + r"lhs: \(3, 3, 3\), rhs: \(3, 3, 3\)",
    ):
        _ = a @ a

    ##
    # 2D matrix multiplication where inner dimensions is zero must not crash
    #
    a = fixed_array.from_float([], int_bits=10, frac_bits=10).reshape((4, 0))
    b = fixed_array.from_float([], int_bits=10, frac_bits=10).reshape((0, 3))
    _ = a @ b


@pytest.mark.parametrize(
    ("fx_array", "fx_scalar"), [(APyFixedArray, APyFixed), (APyCFixedArray, APyCFixed)]
)
def test_inner_product(fx_array: type[APyCFixedArray], fx_scalar: type[APyCFixed]):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    a = fx_array([1, 2, 3, 4, 5, 6, 7, 8], bits=10, int_bits=10)
    b = fx_array([9, 8, 7, 6, 5, 4, 3, 2], bits=10, int_bits=5)
    assert (a @ b).is_identical(fx_scalar(156, int_bits=18 + cb, frac_bits=5))
    assert (b @ a).is_identical(fx_scalar(156, int_bits=18 + cb, frac_bits=5))

    a = fx_array.from_float([1.2345, 5.4321], bits=256, int_bits=128)
    b = fx_array.from_float([9.8765, 5.6789], bits=256, int_bits=128)
    assert (a @ b).is_identical(b @ a)
    assert (a @ b).is_identical(
        fx_scalar(
            0x2B0A77E4E8F8510588CC16EF5AC000000000000000000000000000000000000000,
            bits=513 + cb,
            int_bits=257 + cb,
        )
    )

    a = fx_array([-1, 2, -3, 4, -5, 6, -7, 8], bits=10, int_bits=10)
    b = fx_array([-9, -8, 7, 6, -5, -4, 3, 2], bits=10, int_bits=5)
    assert (a @ b).is_identical(
        fx_scalar.from_float(-0.25, int_bits=18 + cb, frac_bits=5)
    )
    assert (b @ a).is_identical(
        fx_scalar.from_float(-0.25, int_bits=18 + cb, frac_bits=5)
    )

    a = fx_array.from_float([[-1, 2], [-3, 4], [-5, 6], [-7, 8]], bits=10, int_bits=10)
    b = fx_array([[-9, -8, 7, 6], [-5, -4, 3, 2]], bits=10, int_bits=5)
    assert (a @ b).is_identical(
        fx_array.from_float(
            [
                [-0.03125, 0, -0.03125, -0.0625],
                [0.21875, 0.25, -0.28125, -0.3125],
                [0.46875, 0.5, -0.53125, -0.5625],
                [0.71875, 0.75, -0.78125, -0.8125],
            ],
            int_bits=16 + cb,
            frac_bits=5,
        )
    )
    assert (b @ a).is_identical(
        fx_array.from_float(
            [[-1.375, 1.25], [-0.375, 0.25]], int_bits=17 + cb, frac_bits=5
        )
    )


@pytest.mark.parametrize(
    ("fx_array", "fx_scalar"), [(APyFixedArray, APyFixed), (APyCFixedArray, APyCFixed)]
)
def test_inner_product_accumulator_context(
    fx_array: type[APyCFixedArray], fx_scalar: type[APyCFixed]
):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    a = fx_array.from_float([0.25, 0.50], int_bits=1, frac_bits=2)
    b = fx_array.from_float([0.75, 0.25], int_bits=1, frac_bits=2)

    assert (a @ b).is_identical(
        fx_scalar.from_float(0.3125, int_bits=3 + cb, frac_bits=4)
    )

    with APyFixedAccumulatorContext(int_bits=1, frac_bits=4):
        assert (a @ b).is_identical(
            fx_scalar.from_float(0.3125, int_bits=1, frac_bits=4)
        )
    with APyFixedAccumulatorContext(int_bits=1, frac_bits=3):
        assert (a @ b).is_identical(fx_scalar.from_float(0.25, int_bits=1, frac_bits=3))
    with APyFixedAccumulatorContext(int_bits=1, frac_bits=2):
        assert (a @ b).is_identical(fx_scalar.from_float(0.0, int_bits=1, frac_bits=2))


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_matrix_multiplication(fx_array: type[APyCFixedArray]):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    a = fx_array(
        [
            [1, 2, 3],
            [4, 5, 6],
        ],
        bits=10,
        int_bits=10,
    )
    b = fx_array(
        [
            [1, 1, 1, 1, 1],
            [2, 2, 2, 2, 2],
            [3, 3, 3, 3, 3],
        ],
        bits=10,
        int_bits=7,
    )
    assert (a @ b).is_identical(
        fx_array(
            [
                [14, 14, 14, 14, 14],
                [32, 32, 32, 32, 32],
            ],
            int_bits=19 + cb,
            frac_bits=3,
        )
    )
    with pytest.raises(ValueError, match=r"APyC?FixedArray.__matmul__: input shape"):
        _ = b @ a

    A = fx_array.from_float(
        [[0.1, 0.2, 0.3], [-0.2, -0.3, -0.4]], int_bits=0, frac_bits=7
    )
    b = fx_array.from_float([-3.2, 1.4, 4.5], int_bits=3, frac_bits=3)
    assert (A @ b.T).is_identical(
        fx_array.from_float([-1.08984375, 1.646484375], int_bits=5 + cb, frac_bits=10)
    )


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_wide_matmul(fx_array: type[APyCFixedArray]):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    a = fx_array.from_float(
        [
            [1.2345, 5.4321],
            [9.8765, 5.6789],
        ],
        bits=256,
        int_bits=128,
    )
    b = fx_array.from_float(
        [
            [1.2345, 5.4321],
            [9.8765, 5.6789],
        ],
        bits=256,
        int_bits=128,
    )
    assert (a @ b).is_identical(
        fx_array.from_float(
            APyFixedArray(
                [
                    [
                        0x372C9383D5E2F6791E87AA83CCA900000000000000000000000000000000000000,
                        0x258DE54DA21F4EBEDB57D4FE1EA800000000000000000000000000000000000000,
                    ],
                    [
                        0x4447BADDB6FFDAC6C1DD8581B4A000000000000000000000000000000000000000,
                        0x55E66913EAC3821267C40984B91000000000000000000000000000000000000000,
                    ],
                ],
                bits=513,
                int_bits=257,
            ),
            bits=513 + cb,
            int_bits=257 + cb,
        )
    )

    A = fx_array.from_float(
        [
            [0.25, 0.50],
            [-0.75, 1.00],
        ],
        int_bits=512,
        frac_bits=256,
    )
    B = fx_array.from_float(
        [
            [0.75, 1.00],
            [0.25, 0.50],
        ],
        int_bits=256,
        frac_bits=512,
    )
    assert (A @ B).is_identical(
        fx_array.from_float(
            [[0.3125, 0.5], [-0.3125, -0.25]],
            bits=1537 + cb,
            int_bits=768 + 1 + cb,
        )
    )
    assert (B @ A).is_identical(
        fx_array.from_float(
            [[-0.5625, 1.375], [-0.3125, 0.625]],
            bits=1537 + cb,
            int_bits=768 + 1 + cb,
        )
    )


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_matrix_multiplication_accumulator_context(fx_array: type[APyCFixedArray]):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    A = fx_array.from_float(
        [
            [0.25, 0.50],
            [0.75, 1.00],
        ],
        int_bits=2,
        frac_bits=2,
    )
    B = fx_array.from_float(
        [
            [0.75, 1.00],
            [0.25, 0.50],
        ],
        int_bits=2,
        frac_bits=2,
    )

    # True result
    assert (A @ B).is_identical(
        fx_array.from_float(
            [[0.3125, 0.50], [0.8125, 1.25]], int_bits=5 + cb, frac_bits=4
        )
    )

    # Truncating quantization mode
    with APyFixedAccumulatorContext(
        int_bits=2, frac_bits=4, quantization=QuantizationMode.TRN
    ):
        assert (A @ B).is_identical(
            fx_array.from_float([[0.3125, 0.5000], [0.8125, 1.2500]], 2, 4)
        )
    with APyFixedAccumulatorContext(
        int_bits=2, frac_bits=3, quantization=QuantizationMode.TRN
    ):
        assert (A @ B).is_identical(
            fx_array.from_float([[0.2500, 0.5000], [0.7500, 1.2500]], 2, 3)
        )
    with APyFixedAccumulatorContext(
        int_bits=2, frac_bits=2, quantization=QuantizationMode.TRN
    ):
        assert (A @ B).is_identical(
            fx_array.from_float([[0.0000, 0.5000], [0.7500, 1.2500]], 2, 2)
        )
    with APyFixedAccumulatorContext(
        int_bits=2, frac_bits=1, quantization=QuantizationMode.TRN
    ):
        assert (A @ B).is_identical(
            fx_array.from_float([[0.0000, 0.0000], [0.5000, 1.0000]], 2, 1)
        )

    # Quantization, ties to plus infinity quantization
    with APyFixedAccumulatorContext(
        int_bits=2, frac_bits=4, quantization=QuantizationMode.RND
    ):
        assert (A @ B).is_identical(
            fx_array.from_float([[0.3125, 0.5000], [0.8125, 1.2500]], 2, 4)
        )
    with APyFixedAccumulatorContext(
        int_bits=2, frac_bits=3, quantization=QuantizationMode.RND
    ):
        assert (A @ B).is_identical(
            fx_array.from_float([[0.3750, 0.5000], [0.875, 1.2500]], 2, 3)
        )
    with APyFixedAccumulatorContext(
        int_bits=2, frac_bits=2, quantization=QuantizationMode.RND
    ):
        assert (A @ B).is_identical(
            fx_array.from_float([[0.5000, 0.5000], [0.7500, 1.2500]], 2, 2)
        )
    with APyFixedAccumulatorContext(
        int_bits=2, frac_bits=1, quantization=QuantizationMode.RND
    ):
        assert (A @ B).is_identical(
            fx_array.from_float([[0.0000, 1.0000], [1.0000, 1.5000]], 2, 1)
        )


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_matrix_multiplication_narrow_accumulator(fx_array: type[APyCFixedArray]):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    A = fx_array.from_float(
        [
            [0.25, 0.50],
            [0.75, 1.00],
        ],
        int_bits=512,
        frac_bits=256,
    )
    B = fx_array.from_float(
        [
            [0.75, 1.00],
            [0.25, 0.50],
        ],
        int_bits=256,
        frac_bits=512,
    )

    assert (A @ B).is_identical(
        fx_array.from_float(
            [[0.3125, 0.5], [0.8125, 1.25]],
            bits=1537 + cb,
            int_bits=768 + 1 + cb,
        )
    )

    with APyFixedAccumulatorContext(bits=10, int_bits=5):
        C = A @ B
        assert C.is_identical(
            fx_array.from_float([[0.3125, 0.5], [0.8125, 1.25]], bits=10, int_bits=5)
        )


@pytest.mark.parametrize(
    ("fx_array", "fx_scalar"), [(APyFixedArray, APyFixed), (APyCFixedArray, APyCFixed)]
)
def test_inner_product_accumulator_edge(
    fx_array: type[APyCFixedArray], fx_scalar: type[APyCFixed]
):
    A = fx_array.from_float(range(1024), int_bits=64, frac_bits=64)
    B = (-A).cast(int_bits=64, frac_bits=64)

    with APyFixedAccumulatorContext(int_bits=128 + 5, frac_bits=128):
        assert (A @ A).is_identical(
            fx_scalar.from_float(357389824, int_bits=128 + 5, frac_bits=128)
        )
        assert (A @ B).is_identical(
            fx_scalar.from_float(-357389824, int_bits=128 + 5, frac_bits=128)
        )
        assert (B @ A).is_identical(
            fx_scalar.from_float(-357389824, int_bits=128 + 5, frac_bits=128)
        )
        assert (B @ B).is_identical(
            fx_scalar.from_float(357389824, int_bits=128 + 5, frac_bits=128)
        )


@pytest.mark.parametrize("bits", range(20, 80))
@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_matrix_multiplication_varying_wordlength(
    bits: int, fx_array: type[APyCFixedArray]
):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    a = fx_array(
        [
            [1, 2, 3],
            [4, 5, 6],
        ],
        bits=bits,
        int_bits=10,
    )
    b = fx_array(
        [
            [1, 1, 1, 1, 1],
            [2, 2, 2, 2, 2],
            [3, 3, 3, 3, 3],
        ],
        bits=bits,
        int_bits=7,
    )
    assert (a @ b).is_identical(
        fx_array(
            [
                [14, 14, 14, 14, 14],
                [32, 32, 32, 32, 32],
            ],
            bits=2 * bits + 2 + cb,
            int_bits=19 + cb,
        )
    )


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_matrix_multiplication_two_64bit_limb_result(fx_array: type[APyCFixedArray]):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    A = fx_array.from_float(
        [[0.1, 0.2, 0.3], [-0.2, -0.3, -0.4]], int_bits=0, frac_bits=37
    )
    b = fx_array.from_float([-3.2, 1.4, 4.5], int_bits=3, frac_bits=35)
    assert (A @ b.T).is_identical(
        fx_array.from_float(
            APyFixedArray(
                [145968347985444383584420, 7650233702228896597934], bits=77, int_bits=5
            ),
            int_bits=5 + cb,
            bits=77 + cb,
        )
    )


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_matrix_multiplication_two_32bit_limb_result(fx_array: type[APyCFixedArray]):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    A = fx_array.from_float(
        [[0.1, 0.2, 0.3], [-0.2, -0.3, -0.4]], int_bits=0, frac_bits=17
    )
    b = fx_array.from_float([-3.2, 1.4, 4.5], int_bits=3, frac_bits=20)
    assert (A @ b.T).is_identical(
        fx_array.from_float(
            APyFixedArray([4248236659835, 222649919734], bits=42, int_bits=5),
            int_bits=5 + cb,
            bits=42 + cb,
        )
    )


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_matrix_multiplication_1Dx2D(fx_array: type[APyCFixedArray]):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    a = fx_array.from_float([-3.2, 4.5], int_bits=3, frac_bits=20)
    B = fx_array.from_float(
        [[0.1, 0.2, 0.3], [-0.2, -0.3, -0.4]], int_bits=0, frac_bits=17
    )

    assert (a @ B).is_identical(
        fx_array([52226008023, 56352786350, 60472539218], int_bits=4 + cb, frac_bits=37)
    )


@pytest.mark.parametrize("bits", [20, 40, 60, 80])
def test_matrix_multiplication_threadpool(bits: int):
    np = pytest.importorskip("numpy")
    array_np = np.array(range(200 * 200), dtype="int64").reshape((200, 200))
    array_fx = fx(array_np, int_bits=bits, frac_bits=0)
    assert np.all((array_np @ array_np) == (array_fx @ array_fx).to_numpy())


@pytest.mark.parametrize("int_bits", [20, 40, 200, 2000])
@pytest.mark.parametrize("frac_bits", [10, 40, 100, 2500])
@pytest.mark.parametrize("force_complex", [False, True])
def test_outer_product(int_bits: int, frac_bits: int, force_complex: bool):
    a = fx(
        [1, 1.25, 0, 4, -3.25, 0, 99],
        int_bits=int_bits,
        frac_bits=frac_bits,
        force_complex=force_complex,
    )
    b = fx(
        [-1, 1.25, 0, -4, -3.25],
        int_bits=int_bits,
        frac_bits=frac_bits,
        force_complex=force_complex,
    )

    assert outer(a, b).is_identical(
        fx(
            [
                [-1.0, 1.25, 0.0, -4.0, -3.25],
                [-1.25, 1.5625, 0.0, -5.0, -4.0625],
                [-0.0, 0.0, 0.0, -0.0, -0.0],
                [-4.0, 5.0, 0.0, -16.0, -13.0],
                [3.25, -4.0625, -0.0, 13.0, 10.5625],
                [-0.0, 0.0, 0.0, -0.0, -0.0],
                [-99.0, 123.75, 0.0, -396.0, -321.75],
            ],
            int_bits=2 * int_bits + force_complex,
            frac_bits=2 * frac_bits,
            force_complex=force_complex,
        )
    )

    assert outer(b, a).is_identical(
        fx(
            [
                [-1, -1.25, 0, -4, 3.25, 0, -99],
                [1.25, 1.5625, 0, 5, -4.0625, 0, 123.75],
                [0, 0, 0, 0, 0, 0, 0],
                [-4, -5, 0, -16, 13, 0, -396],
                [-3.25, -4.0625, 0, -13, 10.5625, 0, -321.75],
            ],
            int_bits=2 * int_bits + force_complex,
            frac_bits=2 * frac_bits,
            force_complex=force_complex,
        )
    )


def test_outer_product_raises():
    a = fx([[1, 1.25, 0, 4, -3.25, 0, 99]], int_bits=10, frac_bits=10)
    b = fx([-1, 1.25, 0, -4, -3.25], int_bits=10, frac_bits=10)

    with pytest.raises(
        ValueError, match=r"APyFixedArray\.outer: both `self` and `rhs`"
    ):
        _ = outer(a, b)

    with pytest.raises(
        ValueError, match=r"APyFixedArray\.outer: both `self` and `rhs`"
    ):
        _ = outer(b, a)
