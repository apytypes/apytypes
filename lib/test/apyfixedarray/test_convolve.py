import pytest

from apytypes import (
    APyCFixedArray,
    APyFixed,
    APyFixedAccumulatorContext,
    APyFixedArray,
    OverflowMode,
    QuantizationMode,
    convolve,
)


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_raises(fx_array: type[APyCFixedArray]):
    # Only 1D arrays can be convolved
    with pytest.raises(ValueError, match="can only convolve 1D arrays"):
        _ = convolve(fx_array([[1]], 1, 0), fx_array([1], 1, 0))
    with pytest.raises(ValueError, match="can only convolve 1D arrays"):
        _ = convolve(fx_array([1], 1, 0), fx_array([[1]], 1, 0))

    # Modes other than "full", "valid" and "same" are invalid modes
    a = fx_array.from_float([1, 2, 3, 4], int_bits=10, frac_bits=3)
    b = fx_array.from_float([5, 2, 5, 4], int_bits=8, frac_bits=5)
    with pytest.raises(ValueError, match="mode='cool_beans' not in 'full', 'same',"):
        _ = convolve(a, b, mode="cool_beans")

    # Can't mix types during convolution
    a = fx_array.from_float([1, 2, 3, 4], int_bits=10, frac_bits=3)
    b = [4, 5, 6, 7]
    with pytest.raises(TypeError, match="Cannot convolve <class"):
        _ = convolve(a, b, mode="cool_beans")
    with pytest.raises(TypeError, match="Cannot convolve <class"):
        _ = convolve(b, a, mode="cool_beans")


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_single_limb_convolve_full(fx_array: type[APyCFixedArray]):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    # Test #1, equally many array elements
    a = fx_array.from_float([1, 2, 3, 4], int_bits=10, frac_bits=3)
    b = fx_array.from_float([5, 2, 5, 4], int_bits=8, frac_bits=5)
    result_full = fx_array.from_float(
        [5, 12, 24, 40, 31, 32, 16], int_bits=20 + cb, frac_bits=8
    )
    result_same = fx_array.from_float([12, 24, 40, 31], int_bits=20 + cb, frac_bits=8)
    result_valid = fx_array.from_float([40], int_bits=20 + cb, frac_bits=8)
    assert convolve(a, b).is_identical(result_full)
    assert convolve(b, a).is_identical(result_full)
    assert convolve(a, b, mode="full").is_identical(result_full)
    assert convolve(b, a, mode="full").is_identical(result_full)
    assert convolve(a, b, mode="same").is_identical(result_same)
    assert convolve(b, a, mode="same").is_identical(result_same)
    assert convolve(a, b, mode="valid").is_identical(result_valid)
    assert convolve(b, a, mode="valid").is_identical(result_valid)

    # Test #2, different number of array elements
    a = fx_array.from_float([1, 2, 3, 4], int_bits=10, frac_bits=3)
    b = fx_array.from_float([5, 2, 5, 4, 9, 2, 9, 5, 2, 3], int_bits=8, frac_bits=5)
    result_full = fx_array.from_float(
        [5, 12, 24, 40, 40, 52, 56, 65, 47, 58, 32, 17, 12],
        int_bits=20 + cb,
        frac_bits=8,
    )
    result_same = fx_array.from_float(
        [12, 24, 40, 40, 52, 56, 65, 47, 58, 32], int_bits=20 + cb, frac_bits=8
    )
    result_valid = fx_array.from_float(
        [40, 40, 52, 56, 65, 47, 58], int_bits=20 + cb, frac_bits=8
    )
    assert convolve(a, b).is_identical(result_full)
    assert convolve(b, a).is_identical(result_full)
    assert convolve(a, b, mode="full").is_identical(result_full)
    assert convolve(b, a, mode="full").is_identical(result_full)
    assert convolve(a, b, mode="same").is_identical(result_same)
    assert convolve(b, a, mode="same").is_identical(result_same)
    assert convolve(a, b, mode="valid").is_identical(result_valid)
    assert convolve(b, a, mode="valid").is_identical(result_valid)


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_multi_limb_convolve_full(fx_array: type[APyCFixedArray]):
    # Complex mult results in one additional bit compared to real mult
    cb = fx_array == APyCFixedArray

    # Test #1, equally many array elements
    a = fx_array.from_float([1, 2, 3, 4], int_bits=100, frac_bits=300)
    b = fx_array.from_float([5, 2, 5, 4], int_bits=80, frac_bits=50)
    result_full = fx_array.from_float(
        [5, 12, 24, 40, 31, 32, 16], int_bits=182 + cb, frac_bits=350
    )
    result_same = fx_array.from_float(
        [12, 24, 40, 31], int_bits=182 + cb, frac_bits=350
    )
    result_valid = fx_array.from_float([40], int_bits=182 + cb, frac_bits=350)
    assert convolve(a, b).is_identical(result_full)
    assert convolve(b, a).is_identical(result_full)
    assert convolve(a, b, mode="full").is_identical(result_full)
    assert convolve(b, a, mode="full").is_identical(result_full)
    assert convolve(a, b, mode="same").is_identical(result_same)
    assert convolve(b, a, mode="same").is_identical(result_same)
    assert convolve(a, b, mode="valid").is_identical(result_valid)
    assert convolve(b, a, mode="valid").is_identical(result_valid)

    # Test #2, different number of array elements
    a = fx_array.from_float([1, 2, 3, 4], int_bits=100, frac_bits=300)
    b = fx_array.from_float([5, 2, 5, 4, 9, 2, 9, 5, 2, 3], int_bits=80, frac_bits=50)
    result_full = fx_array.from_float(
        [5, 12, 24, 40, 40, 52, 56, 65, 47, 58, 32, 17, 12],
        int_bits=182 + cb,
        frac_bits=350,
    )
    result_same = fx_array.from_float(
        [12, 24, 40, 40, 52, 56, 65, 47, 58, 32], int_bits=182 + cb, frac_bits=350
    )
    result_valid = fx_array.from_float(
        [40, 40, 52, 56, 65, 47, 58], int_bits=182 + cb, frac_bits=350
    )
    assert convolve(a, b).is_identical(result_full)
    assert convolve(b, a).is_identical(result_full)
    assert convolve(a, b, mode="full").is_identical(result_full)
    assert convolve(b, a, mode="full").is_identical(result_full)
    assert convolve(a, b, mode="same").is_identical(result_same)
    assert convolve(b, a, mode="same").is_identical(result_same)
    assert convolve(a, b, mode="valid").is_identical(result_valid)
    assert convolve(b, a, mode="valid").is_identical(result_valid)

    # Test #3, different number of array elements, negative elements involved
    a = fx_array.from_float([1, 2, 3, -4], int_bits=100, frac_bits=300)
    b = fx_array.from_float([5, 2, -5, 4, 9, 2, 9, 5, -2, 3], int_bits=80, frac_bits=50)
    result_full = fx_array.from_float(
        [5, 12, 14, -20, -6, 52, 24, -7, 27, -22, -20, 17, -12],
        int_bits=182 + cb,
        frac_bits=350,
    )
    result_same = fx_array.from_float(
        [12, 14, -20, -6, 52, 24, -7, 27, -22, -20],
        int_bits=182 + cb,
        frac_bits=350,
    )
    result_valid = fx_array.from_float(
        [-20, -6, 52, 24, -7, 27, -22],
        int_bits=182 + cb,
        frac_bits=350,
    )
    assert convolve(a, b).is_identical(result_full)
    assert convolve(b, a).is_identical(result_full)
    assert convolve(a, b, mode="full").is_identical(result_full)
    assert convolve(b, a, mode="full").is_identical(result_full)
    assert convolve(a, b, mode="same").is_identical(result_same)
    assert convolve(b, a, mode="same").is_identical(result_same)
    assert convolve(a, b, mode="valid").is_identical(result_valid)
    assert convolve(b, a, mode="valid").is_identical(result_valid)


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_convolve_accumulator_mode(fx_array: type[APyCFixedArray]):
    a = fx_array.from_float([1, 2], int_bits=5, frac_bits=0)
    b = fx_array.from_float([3, 4], int_bits=5, frac_bits=0)

    accumulator_test = [
        # int_bits, frac_bits, result, acc_mode
        (11, -0, [3, 10, 8], QuantizationMode.TRN),
        (11, -1, [2, 10, 8], QuantizationMode.TRN),
        (11, -2, [0, 8, 8], QuantizationMode.TRN),
        (11, -0, [3, 10, 8], QuantizationMode.RND),
        (11, -1, [4, 10, 8], QuantizationMode.RND),
        (11, -2, [4, 12, 8], QuantizationMode.RND),
    ]
    for int_bits, frac_bits, result, acc_mode in accumulator_test:
        with APyFixedAccumulatorContext(
            int_bits=int_bits, frac_bits=frac_bits, quantization=acc_mode
        ):
            assert convolve(a, b).is_identical(
                fx_array.from_float(result, int_bits=int_bits, frac_bits=frac_bits)
            )


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize(
    ("overflow", "expected"),
    [
        (OverflowMode.SAT, [2, 3, 3, 3, 2]),
        (OverflowMode.NUMERIC_STD, [2, 0, 2, 0, 2]),
    ],
)
def test_convolve_accumulator_overflow(fx_array, overflow, expected):
    a = fx_array([2, 2, 2], bits=3, frac_bits=0)
    b = fx_array([1, 1, 1], bits=3, frac_bits=0)
    with APyFixedAccumulatorContext(bits=3, frac_bits=0, overflow=overflow):
        result = convolve(a, b)
    assert result.is_identical(fx_array(expected, bits=3, frac_bits=0))


@pytest.mark.parametrize("fx_array", [APyFixedArray, APyCFixedArray])
def test_convolve_error_accumulator(fx_array):
    a = fx_array([2, 2, 2], bits=3, frac_bits=0)
    b = fx_array([1, 1, 1], bits=3, frac_bits=0)
    with APyFixedAccumulatorContext(bits=3, frac_bits=0, overflow=OverflowMode.ERROR):
        with pytest.raises(OverflowError):
            convolve(a, b)


def test_convolve_wrapped_complex_accumulator():
    a = APyCFixedArray([(2, -2), (2, -3)], bits=3, frac_bits=0)
    b = APyCFixedArray([(1, 0), (1, 0)], bits=2, frac_bits=0)
    with APyFixedAccumulatorContext(bits=3, frac_bits=0, overflow=OverflowMode.WRAP):
        result = convolve(a, b)
    expected = APyCFixedArray([(2, -2), (-4, 3), (2, -3)], bits=3, frac_bits=0)
    assert result.is_identical(expected)


@pytest.mark.parametrize("bits", [2, 8, 16, 31, 32, 33, 63, 64, 65, 127, 128, 129])
def test_convolve_wrapped_accumulator_result_is_canonical(bits: int):
    value = 1 << (bits - 2)
    limit = 1 << (bits - 1)
    lhs = APyFixedArray([value, value], bits=bits, int_bits=bits)
    rhs = APyFixedArray([1, 1], bits=2, int_bits=2)
    with APyFixedAccumulatorContext(
        bits=bits, int_bits=bits, overflow=OverflowMode.WRAP
    ):
        result = convolve(lhs, rhs)

    center = result[1]
    expected = APyFixed(-limit, bits=bits, int_bits=bits)
    assert center.is_identical(expected)
    assert APyFixed(center.to_bits(), bits=bits, int_bits=bits).is_identical(expected)
    assert center.cast(bits=bits + 2, int_bits=bits + 2).is_identical(
        APyFixed(-limit, bits=bits + 2, int_bits=bits + 2)
    )
