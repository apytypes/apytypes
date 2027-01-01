import pytest

from apytypes import (
    APyCFloat,
    APyCFloatArray,
    APyFloat,
    APyFloatAccumulatorContext,
    APyFloatArray,
    APyFloatQuantizationContext,
    QuantizationMode,
    fp,
    outer,
)


@pytest.mark.float_array
@pytest.mark.parametrize("man_bits", [6, 8])
def test_short_product_widening(man_bits: int) -> None:
    # Two 2-bit fractions plus two guard bits: exact fit at 6, widening at 8.
    # Rounding to the input format first would lose the low bits of the product.
    x = APyFloatArray.from_float([1.25], 4, 2)
    y = APyFloatArray.from_float([-1.75], 4, 2)
    with APyFloatAccumulatorContext(5, man_bits):
        assert (x @ y).is_identical(APyFloat.from_float(-2.1875, 5, man_bits))


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("lhs", "rhs", "expected"), [(5, 6, 8), (44, 45, 15 << 8), (1, 1, 0)]
)
def test_widened_dot_subnormal_and_overflow(lhs: int, rhs: int, expected: int):
    # 5/256 * 6/256 is 7.5 output subnormal units; 16 * 20 overflows;
    # 1/256 * 1/256 rounds to zero.
    x = APyFloatArray.from_bits([lhs], 4, 2)
    y = APyFloatArray.from_bits([rhs], 4, 2)
    with APyFloatAccumulatorContext(exp_bits=4, man_bits=8, bias=7):
        assert (x @ y).to_bits() == expected
        assert (x.reshape((1, 1)) @ y).to_bits() == [expected]


@pytest.mark.float_array
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_dimension_mismatch_raises(float_array: type[APyCFloatArray]):
    ##
    # Vector inner product mismatch
    #
    a = float_array([1, 0], [5, 8], [9, 10], exp_bits=10, man_bits=10)
    b = float_array([0, 0, 0], [5, 5, 9], [1, 2, 3], exp_bits=10, man_bits=10)

    with pytest.raises(
        ValueError,
        match=r"APyC?FloatArray\.__matmul__: input shape mismatch",
    ):
        _ = a @ b

    with pytest.raises(
        ValueError,
        match=r"APyC?FloatArray\.__matmul__: input shape mismatch",
    ):
        _ = b @ a

    ##
    # Vector-matrix and matrix-vector multiplication mismatch
    #
    a = float_array.from_float([1, 2, 3], exp_bits=10, man_bits=10)
    b = float_array.from_float([[1, 2, 3], [4, 5, 6]], exp_bits=10, man_bits=10)
    c = float_array.from_float([1, 2], exp_bits=10, man_bits=10)

    # Should not throw...
    _ = b @ a
    _ = c @ b

    with pytest.raises(
        ValueError,
        match=r"APyC?FloatArray\.__matmul__: input shape mismatch, "
        + r"lhs: \(3,\), rhs: \(2, 3\)",
    ):
        _ = a @ b

    with pytest.raises(
        ValueError,
        match=r"APyC?FloatArray\.__matmul__: input shape mismatch, "
        + r"lhs: \(2, 3\), rhs: \(2,\)",
    ):
        _ = b @ c

    ##
    # 2D matrix multiplication mismatch
    #
    a = float_array.from_float([[1, 2, 3], [4, 5, 6]], exp_bits=10, man_bits=10)
    b = float_array.from_float([[1, 2], [3, 4], [5, 6]], exp_bits=10, man_bits=10)

    # Should not throw...
    _ = a @ b
    _ = b @ a

    with pytest.raises(
        ValueError,
        match=r"APyC?FloatArray\.__matmul__: input shape mismatch, "
        + r"lhs: \(2, 3\), rhs: \(2, 3\)",
    ):
        _ = a @ a

    with pytest.raises(
        ValueError,
        match=r"APyC?FloatArray\.__matmul__: input shape mismatch, "
        + r"lhs: \(3, 2\), rhs: \(3, 2\)",
    ):
        _ = b @ b

    ##
    # >=2D matrix multiplications are not yet supported...
    #
    a = float_array.from_float(range(27), exp_bits=10, man_bits=10).reshape((3, 3, 3))
    with pytest.raises(
        ValueError,
        match=r"APyC?FloatArray\.__matmul__: input shape mismatch, "
        + r"lhs: \(3, 3, 3\), rhs: \(3, 3, 3\)",
    ):
        _ = a @ a

    ##
    # 2D matrix multiplication where inner dimensions is zero must not crash
    #
    a = float_array.from_float([], exp_bits=10, man_bits=10).reshape((4, 0))
    b = float_array.from_float([], exp_bits=10, man_bits=10).reshape((0, 3))
    _ = a @ b


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_inner_product(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    a = float_array.from_float([1, 2, 3, 4, 5, 6, 7, 8], exp_bits=5, man_bits=8)
    b = float_array.from_float([9, 8, 7, 6, 5, 4, 3, 2], exp_bits=6, man_bits=7)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(float_scalar.from_float(156, exp_bits=6, man_bits=8))


@pytest.mark.float_array
@pytest.mark.parametrize("m", [3, 10, 15, 16, 24, 25])
def test_short_dot_separate_rounding(m):
    # Check that each product is rounded before adding it, in input order.
    one = 1 << m
    bits = [(127 << m) + 1, (127 << m) + one // 2, 1, one, (254 << m) - 1]
    bits += [v | (1 << (8 + m)) for v in bits]
    x = APyFloatArray.from_bits(bits, 8, m)
    y = APyFloatArray.from_float([1.5, -1, 2, -0.5, 0.25] * 2, 8, m)
    # Include partial sums so exact cancellation cannot hide an earlier error.
    acc = APyFloat.from_float(0, 8, m)
    for i, (a, b) in enumerate(zip(x, y, strict=True), 1):
        acc = acc + a * b
        assert (x[:i] @ y[:i]).is_identical(acc)


@pytest.mark.float_array
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_matrix_multiplication(float_array: type[APyCFloatArray]):
    a = float_array.from_float(
        [
            [1, 2, 3],
            [4, 5, 6],
        ],
        exp_bits=10,
        man_bits=23,
    )
    b = float_array.from_float(
        [
            [1, 1, 1, 1, 1],
            [2, 2, 2, 2, 2],
            [3, 3, 3, 3, 3],
        ],
        exp_bits=10,
        man_bits=23,
    )
    assert (a @ b).is_identical(
        float_array.from_float(
            [
                [14, 14, 14, 14, 14],
                [32, 32, 32, 32, 32],
            ],
            exp_bits=10,
            man_bits=23,
        )
    )
    with pytest.raises(ValueError, match=r"APyC?FloatArray.__matmul__: input shape"):
        _ = b @ a

    A = float_array.from_float([[1, 2, 3], [-2, -3, -4]], exp_bits=10, man_bits=23)
    b = float_array.from_float([-3, 4, 5], exp_bits=10, man_bits=23)
    assert (A @ b.T).is_identical(
        float_array.from_float([20, -26], exp_bits=10, man_bits=23)
    )


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_matrix_multiplication_accumulator_context(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    A = float_array.from_float(
        [
            [1.25, 1.50],
            [1.75, 1.00],
        ],
        exp_bits=4,
        man_bits=3,
    )
    B = float_array.from_float(
        [
            [1.75, 1.25],
            [1.50, 2.50],
        ],
        exp_bits=4,
        man_bits=3,
    )

    # Changing only the rounding mode will produce the same answer as the
    # APyFloatQuantizationContext
    answer = None
    with APyFloatQuantizationContext(QuantizationMode.TO_POS):
        answer = A @ B

    with APyFloatAccumulatorContext(
        exp_bits=4, man_bits=3, quantization=QuantizationMode.TO_POS
    ):
        print(answer)
        print(A @ B)
        assert answer.is_identical(A @ B)

    # Using more mantissa bits, the result will be the same
    for man_bits in range(6, 20):
        with APyFloatAccumulatorContext(
            exp_bits=4, man_bits=man_bits, quantization=QuantizationMode.TIES_EVEN
        ):
            assert (A @ B).is_identical(
                float_array.from_float(
                    [[4.4375, 5.3125], [4.5625, 4.6875]], 4, man_bits
                )
            )

    # Using more exponent bits, the intermediate result won't overflow.
    # The intermediate calculation here otherwise becomes inf-inf=nan
    a = float_array.from_float(
        [2**6, -(2**7)],
        exp_bits=4,
        man_bits=3,
    )
    b = float_array.from_float(
        [2**3, 2.5],
        exp_bits=4,
        man_bits=3,
    )

    with APyFloatAccumulatorContext(exp_bits=10, man_bits=3):
        assert (a @ b).is_identical(float_scalar.from_float(192, 10, 3))


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_inner_product_with_subnormals(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    a = float_array([0, 0, 0], [2, 3, 1], [3, 0, 2], exp_bits=4, man_bits=4)
    b = float_array([0, 1, 0], [5, 4, 6], [3, 0, 2], exp_bits=4, man_bits=4)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(float_scalar(0, 0, 13, 4, 4))
    assert (a @ b).is_identical((a * b).sum())


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_inner_product_with_zero_intermediate(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    a = float_array([0, 0, 0], [7, 7, 8], [0, 3, 2], exp_bits=4, man_bits=4)
    b = float_array([0, 1, 0], [7, 7, 6], [3, 0, 2], exp_bits=4, man_bits=4)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(float_scalar(0, 7, 4, 4, 4))
    assert (a @ b).is_identical((a * b).sum())


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_inner_product_with_zero_intermediate_long(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    a = float_array([0, 0, 0], [511, 511, 400], [0, 3, 2], exp_bits=10, man_bits=60)
    b = float_array([0, 1, 0], [511, 511, 500], [3, 0, 2], exp_bits=10, man_bits=60)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(float_scalar(0, 389, 4, 10, 60))
    assert (a @ b).is_identical((a * b).sum())


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_inner_product_with_inf_intermediate(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    a = float_array([0, 0, 0], [7, 14, 8], [0, 3, 2], exp_bits=4, man_bits=4)
    b = float_array([1, 0, 0], [7, 14, 6], [0, 0, 2], exp_bits=4, man_bits=4)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(float_scalar(0, 15, 0, 4, 4))
    assert (a @ b).is_identical((a * b).sum())


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_inner_product_with_inf_intermediate_long(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    a = float_array([0, 0, 0], [511, 1000, 520], [0, 3, 2], exp_bits=10, man_bits=60)
    b = float_array([1, 0, 0], [511, 1000, 500], [0, 0, 2], exp_bits=10, man_bits=60)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(float_scalar(0, 1023, 0, 10, 60))
    assert (a @ b).is_identical((a * b).sum())


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_inner_product_with_exponent_diff(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    a = float_array([0, 0, 0], [7, 8, 5], [0, 3, 2], exp_bits=4, man_bits=4)
    b = float_array([1, 0, 0], [7, 13, 6], [0, 0, 2], exp_bits=4, man_bits=4)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(float_scalar(0, 14, 3, 4, 4))
    assert (a @ b).is_identical((a * b).sum())


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_inner_product_with_inf_from_summation(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    a = float_array([0, 0, 0], [7, 14, 8], [0, 3, 2], exp_bits=4, man_bits=4)
    b = float_array([0, 0, 0], [14, 7, 10], [0, 0, 2], exp_bits=4, man_bits=4)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(float_scalar(0, 15, 0, 4, 4))
    assert (a @ b).is_identical((a * b).sum())


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_inner_product_with_inf_from_summation_long(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    a = float_array(
        [0, 0, 0], [1020, 512, 1032], [0, 10000000, 200000000], exp_bits=10, man_bits=60
    )
    b = float_array(
        [0, 0, 0], [513, 1020, 500], [0, 10000000, 2000000000], exp_bits=10, man_bits=60
    )
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(float_scalar(0, 1023, 0, 10, 60))
    assert (a @ b).is_identical((a * b).sum())


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_inner_product_long(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    a = float_array.from_float([1, 2, 3, 4, 5, 6, 7, 8], exp_bits=5, man_bits=61)
    b = float_array.from_float([9, 8, 7, 6, 5, 4, 3, 2], exp_bits=6, man_bits=61)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(float_scalar.from_float(156, exp_bits=6, man_bits=61))


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_inner_product_with_cancellation_long(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    a = float_array([0, 0, 0], [511, 511, 500], [0, 3, 2], exp_bits=10, man_bits=60)
    b = float_array([0, 1, 0], [511, 511, 500], [3, 1, 2], exp_bits=10, man_bits=60)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(float_scalar(0, 488, 1152921504598458376, 10, 60))
    assert (a @ b).is_identical((a * b).sum())


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_matmul_mixed_bias(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    """Test that the implementation doesn't do "x.cast() @ y.cast()"."""
    x = float_array([0], [30], [0], exp_bits=5, man_bits=2, bias=14)
    y = float_array([0], [15], [0], exp_bits=5, man_bits=2, bias=16)
    assert (_ := x @ y).is_identical(
        float_scalar(0, 30, 0, exp_bits=5, man_bits=2, bias=15)
    )

    # Multiply two ones but with different formats
    x = float_array([0], [14], [0], exp_bits=5, man_bits=2, bias=14)
    y = float_array([0], [21], [0], exp_bits=5, man_bits=2, bias=21)
    assert (_ := x @ y).is_identical(
        float_scalar(0, 17, 0, exp_bits=5, man_bits=2, bias=17)
    )

    # Same tests again but with (2, 2) matrices
    x = float_array.from_float(
        [[65536, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=14,
    )
    y = float_array.from_float(
        [[0.5, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=16,
    )
    assert (_ := x @ y.T).is_identical(
        float_array.from_float(
            [[32768, 0], [0, 0]],
            exp_bits=5,
            man_bits=2,
            bias=15,
        )
    )

    x = float_array.from_float(
        [[1, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=14,
    )
    y = float_array.from_float(
        [[1, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=21,
    )
    assert (_ := x @ y.T).is_identical(
        float_array.from_float(
            [[1, 0], [0, 0]],
            exp_bits=5,
            man_bits=2,
            bias=17,
        )
    )


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_array_matmul_mixed_bias_overflow(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    """Test that a result can overflow to infinity due to a change in bias."""
    x = float_array([0], [21], [0], exp_bits=5, man_bits=2, bias=5)
    y = float_array([0], [25], [0], exp_bits=5, man_bits=2, bias=25)

    # Multiply with one
    assert (_ := x @ y).is_identical(
        float_scalar(0, 31, 0, exp_bits=5, man_bits=2, bias=15)
    )

    # Multiply with one but with larger bias difference
    y = float_array([0], [27], [0], exp_bits=5, man_bits=2, bias=27)
    assert (_ := x @ y).is_identical(
        float_scalar(0, 31, 0, exp_bits=5, man_bits=2, bias=16)
    )

    # Should become one
    x = float_array([0], [30], [0], exp_bits=5, man_bits=2, bias=3)
    y = float_array([0], [1], [0], exp_bits=5, man_bits=2, bias=28)
    assert (_ := x @ y).is_identical(float_scalar(0, 15, 0, exp_bits=5, man_bits=2))

    # Same tests again but now (2, 2) matrices
    x = float_array.from_float(
        [[65536, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=5,
    )
    y = float_array.from_float(
        [[1, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=25,
    )
    assert (_ := x @ y.T).is_identical(
        float_array.from_float(
            [[float("inf"), 0], [0, 0]],
            exp_bits=5,
            man_bits=2,
            bias=15,
        )
    )

    y = float_array.from_float(
        [[1, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=27,
    )
    assert (_ := x @ y.T).is_identical(
        float_array.from_float(
            [[float("inf"), 0], [0, 0]],
            exp_bits=5,
            man_bits=2,
            bias=16,
        )
    )


@pytest.mark.float_array
@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_matrix_mul_acc_context_mixed_bias(float_array: type[APyCFloatArray]):
    """
    Test that the accumulator doesn't cast prematurely. All test cases here use an
    accumulator that shouldn't have any effect.
    """
    x = float_array.from_float(
        [[65536, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=14,
    )
    y = float_array.from_float(
        [[0.5, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=16,
    )

    with APyFloatAccumulatorContext(exp_bits=5, man_bits=2, bias=15):
        assert (_ := x @ y.T).is_identical(
            float_array.from_float(
                [[32768, 0], [0, 0]],
                exp_bits=5,
                man_bits=2,
                bias=15,
            )
        )

    x = float_array.from_float(
        [[1, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=14,
    )
    y = float_array.from_float(
        [[1, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=21,
    )

    with APyFloatAccumulatorContext(exp_bits=5, man_bits=2, bias=17):
        assert (_ := x @ y.T).is_identical(
            float_array.from_float(
                [[1, 0], [0, 0]],
                exp_bits=5,
                man_bits=2,
                bias=17,
            )
        )


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_matrix_mul_acc_context_mixed_bias_overflow(
    float_array: type[APyCFloatArray], float_scalar: type[APyCFloat]
):
    """
    Test that the accumulator doesn't cast prematurely. All test cases here use an
    accumulator that shouldn't have any effect.
    """
    x = float_array([0], [21], [0], exp_bits=5, man_bits=2, bias=5)
    y = float_array([0], [25], [0], exp_bits=5, man_bits=2, bias=25)

    # Multiply with one
    with APyFloatAccumulatorContext(exp_bits=5, man_bits=2, bias=15):
        assert (_ := x @ y).is_identical(
            float_scalar(0, 31, 0, exp_bits=5, man_bits=2, bias=15)
        )

    # Multiply with one but with larger bias difference
    y = float_array([0], [27], [0], exp_bits=5, man_bits=2, bias=27)
    with APyFloatAccumulatorContext(exp_bits=5, man_bits=2, bias=16):
        assert (_ := x @ y).is_identical(
            float_scalar(0, 31, 0, exp_bits=5, man_bits=2, bias=16)
        )

    # Should become one
    x = float_array([0], [30], [0], exp_bits=5, man_bits=2, bias=3)
    y = float_array([0], [1], [0], exp_bits=5, man_bits=2, bias=28)
    with APyFloatAccumulatorContext(exp_bits=5, man_bits=2):
        assert (_ := x @ y).is_identical(float_scalar(0, 15, 0, exp_bits=5, man_bits=2))

    # Same tests again but now (2, 2) matrices
    x = float_array.from_float(
        [[65536, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=5,
    )
    y = float_array.from_float(
        [[1, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=25,
    )
    with APyFloatAccumulatorContext(exp_bits=5, man_bits=2):
        assert (_ := x @ y.T).is_identical(
            float_array.from_float(
                [[float("inf"), 0], [0, 0]],
                exp_bits=5,
                man_bits=2,
                bias=15,
            )
        )

    y = float_array.from_float(
        [[1, 0], [0, 0]],
        exp_bits=5,
        man_bits=2,
        bias=27,
    )
    with APyFloatAccumulatorContext(exp_bits=5, man_bits=2, bias=16):
        assert (_ := x @ y.T).is_identical(
            float_array.from_float(
                [[float("inf"), 0], [0, 0]],
                exp_bits=5,
                man_bits=2,
                bias=16,
            )
        )


@pytest.mark.float_array
@pytest.mark.parametrize(
    ("float_array", "float_scalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
def test_to_wide_accumulator(
    float_array: type[APyCFloatArray],
    float_scalar: type[APyCFloat],
):
    """
    Related issue #742:
    https://github.com/apytypes/apytypes/issues/742
    """
    a = float_array.from_float([1, 2, 3, 4, 5, 6, 7, 8], exp_bits=6, man_bits=8)
    b = float_array.from_float([9, 8, 7, 6, 5, 4, 3, 2], exp_bits=6, man_bits=8)

    for q in filter(lambda q: q != QuantizationMode.JAM, QuantizationMode):
        for man_bits in range(8, 61):
            for man_bits_acc in range(man_bits, 61):
                ref = float_scalar.from_float(156, exp_bits=6, man_bits=man_bits_acc)
                with APyFloatAccumulatorContext(6, man_bits_acc, quantization=q):
                    assert (a @ b).is_identical(ref)


@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_long_mul_short_add(float_array: type[APyCFloatArray]):
    A = float_array.from_float(range(3 * 3), exp_bits=10, man_bits=40).reshape((3, 3))
    b = float_array.from_float([1, 2, 3], exp_bits=10, man_bits=40)
    c = A @ b
    assert c.is_identical(float_array.from_float([8, 26, 44], exp_bits=10, man_bits=40))


@pytest.mark.float_array
def test_inner_product_with_nan():
    a = APyFloatArray([0, 0, 0], [15, 7, 8], [0, 3, 2], exp_bits=4, man_bits=4)
    b = APyFloatArray([0, 1, 0], [0, 7, 6], [0, 0, 2], exp_bits=4, man_bits=4)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(APyFloat(0, 15, 1, 4, 4))
    assert (a @ b).is_identical(sum(a * b))


@pytest.mark.float_array
def test_inner_product_with_nan_long():
    a = APyFloatArray([0, 0, 0], [1023, 511, 80], [0, 3, 2], exp_bits=10, man_bits=60)
    b = APyFloatArray([0, 1, 0], [0, 511, 60], [0, 0, 2], exp_bits=10, man_bits=60)
    assert (a @ b).is_identical(b @ a)
    assert (b @ a).is_identical(APyFloat(0, 1023, 1, 10, 60))
    assert (a @ b).is_identical(sum(a * b))


@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_matrix_multiplication_1Dx2D(float_array: type[APyCFloatArray]):
    a = float_array.from_float([-3.2, 4.5], exp_bits=10, man_bits=20)
    B = float_array.from_float(
        [[0.1, 0.2, 0.3], [-0.2, -0.3, -0.4]], exp_bits=10, man_bits=20
    )

    print(a @ B)
    assert (a @ B).is_identical(
        float_array.from_float([-1.22, -1.99, -2.76], exp_bits=10, man_bits=20)
    )


@pytest.mark.parametrize("force_complex", [False, True])
def test_matrix_multiplication_threadpool(force_complex: bool):
    np = pytest.importorskip("numpy")
    array_np = np.array(range(200 * 200), dtype="int64").reshape((200, 200))
    array_fp = fp(array_np, exp_bits=11, man_bits=52, force_complex=force_complex)
    assert np.all((array_np @ array_np) == (array_fp @ array_fp).to_numpy())


@pytest.mark.parametrize("exp_bits", [5, 10, 20, 30])
@pytest.mark.parametrize("man_bits", [10, 20, 50, 60])
@pytest.mark.parametrize("force_complex", [False, True])
def test_outer_product(exp_bits: int, man_bits: int, force_complex: bool):
    a = fp(
        [1, 1.25, 0, 4, -3.25, 0, 99],
        exp_bits=exp_bits,
        man_bits=man_bits,
        force_complex=force_complex,
    )
    b = fp(
        [-1, 1.25, 0, -4, -3.25],
        exp_bits=exp_bits,
        man_bits=man_bits,
        force_complex=force_complex,
    )

    assert outer(a, b).is_identical(
        fp(
            [
                [-1.0, 1.25, 0.0, -4.0, -3.25],
                [-1.25, 1.5625, 0.0, -5.0, -4.0625],
                [-0.0, 0.0, 0.0, -0.0, -0.0],
                [-4.0, 5.0, 0.0, -16.0, -13.0],
                [3.25, -4.0625, -0.0, 13.0, 10.5625],
                [-0.0, 0.0, 0.0, -0.0, -0.0],
                [-99.0, 123.75, 0.0, -396.0, -321.75],
            ],
            exp_bits=exp_bits,
            man_bits=man_bits,
            force_complex=force_complex,
        ),
        ignore_zero_sign=True,
    )

    assert outer(b, a).is_identical(
        fp(
            [
                [-1, -1.25, 0, -4, 3.25, 0, -99],
                [1.25, 1.5625, 0, 5, -4.0625, 0, 123.75],
                [0, 0, 0, 0, 0, 0, 0],
                [-4, -5, 0, -16, 13, 0, -396],
                [-3.25, -4.0625, 0, -13, 10.5625, 0, -321.75],
            ],
            exp_bits=exp_bits,
            man_bits=man_bits,
            force_complex=force_complex,
        ),
        ignore_zero_sign=True,
    )


@pytest.mark.parametrize("exp_bits", [5, 10, 20, 30])
@pytest.mark.parametrize("man_bits", [10, 20, 50, 60])
@pytest.mark.parametrize("exp_bits2", [5, 10, 20, 30])
@pytest.mark.parametrize("man_bits2", [10, 20, 50, 60])
@pytest.mark.parametrize("force_complex", [False, True])
def test_outer_product_diff_wl(
    exp_bits: int, man_bits: int, exp_bits2: int, man_bits2: int, force_complex: bool
):
    a = fp(
        [1, 1.25, 0, 4, -3.25, 0, 99],
        exp_bits=exp_bits,
        man_bits=man_bits,
        force_complex=force_complex,
    )
    b = fp(
        [-1, 1.25, 0, -4, -3.25],
        exp_bits=exp_bits2,
        man_bits=man_bits2,
        force_complex=force_complex,
    )

    assert outer(a, b).is_identical(
        fp(
            [
                [-1.0, 1.25, 0.0, -4.0, -3.25],
                [-1.25, 1.5625, 0.0, -5.0, -4.0625],
                [-0.0, 0.0, 0.0, -0.0, -0.0],
                [-4.0, 5.0, 0.0, -16.0, -13.0],
                [3.25, -4.0625, -0.0, 13.0, 10.5625],
                [-0.0, 0.0, 0.0, -0.0, -0.0],
                [-99.0, 123.75, 0.0, -396.0, -321.75],
            ],
            exp_bits=max(exp_bits, exp_bits2),
            man_bits=max(man_bits, man_bits2),
            force_complex=force_complex,
        ),
        ignore_zero_sign=True,
    )

    assert outer(b, a).is_identical(
        fp(
            [
                [-1, -1.25, 0, -4, 3.25, 0, -99],
                [1.25, 1.5625, 0, 5, -4.0625, 0, 123.75],
                [0, 0, 0, 0, 0, 0, 0],
                [-4, -5, 0, -16, 13, 0, -396],
                [-3.25, -4.0625, 0, -13, 10.5625, 0, -321.75],
            ],
            exp_bits=max(exp_bits, exp_bits2),
            man_bits=max(man_bits, man_bits2),
            force_complex=force_complex,
        ),
        ignore_zero_sign=True,
    )


def test_outer_product_raises():
    a = fp([[1, 1.25, 0, 4, -3.25, 0, 99]], exp_bits=10, man_bits=10)
    b = fp([-1, 1.25, 0, -4, -3.25], exp_bits=10, man_bits=10)

    with pytest.raises(
        ValueError, match=r"APyFloatArray\.outer: both `self` and `rhs`"
    ):
        _ = outer(a, b)

    with pytest.raises(
        ValueError, match=r"APyFloatArray\.outer: both `self` and `rhs`"
    ):
        _ = outer(b, a)
