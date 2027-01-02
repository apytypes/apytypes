import numpy as np
import pytest

from apytypes import (
    APyCFixedArray,
    APyFixed,
    APyFixedAccumulatorContext,
    APyFixedArray,
    OverflowMode,
    QuantizationMode,
)


@pytest.mark.parametrize("dtype", ["float16", "float32", "float64", "list"])
@pytest.mark.parametrize(("bits", "frac_bits"), [(20, 16), (100, 16), (100, 96)])
def test_fixed_array_from_float(benchmark, dtype, bits, frac_bits) -> None:
    values = np.random.default_rng(0).uniform(-4, 4, 4096)
    data = values.tolist() if dtype == "list" else values.astype(dtype)
    benchmark(APyFixedArray.from_float, data, bits=bits, frac_bits=frac_bits)


@pytest.mark.parametrize(
    ("dtype", "frac_bits", "mode"),
    [
        ("int32", 12, OverflowMode.WRAP),
        ("int32", -2, OverflowMode.WRAP),
        ("int64", 12, OverflowMode.ERROR),
        ("float32", 18, OverflowMode.SAT),
        ("float64", 12, OverflowMode.ERROR),
        ("complex64", 12, OverflowMode.WRAP),
        ("complex128", 18, OverflowMode.SAT),
    ],
)
def test_fixed_array_from_numpy(benchmark, dtype, frac_bits, mode) -> None:
    values = np.random.default_rng(0).uniform(-4, 4, 4096)
    if dtype.startswith("complex"):
        values = values + 1j * values[::-1]
        cls = APyCFixedArray
    else:
        cls = APyFixedArray
    benchmark(
        cls.from_array,
        values.astype(dtype),
        bits=20,
        frac_bits=frac_bits,
        overflow_mode=mode,
    )


@pytest.mark.parametrize(
    ("bits", "dst_frac_bits", "quantization", "overflow"),
    [
        (20, 9, QuantizationMode.TRN, OverflowMode.WRAP),
        (20, 20, QuantizationMode.TRN, OverflowMode.WRAP),
        (20, 9, QuantizationMode.RND_CONV, OverflowMode.WRAP),
        (20, 9, QuantizationMode.RND_CONV, OverflowMode.SAT),
        (64, 61, QuantizationMode.TRN, OverflowMode.WRAP),
        (64, 61, QuantizationMode.TRN, OverflowMode.SAT),
        (128, 9, QuantizationMode.TRN, OverflowMode.WRAP),
        (128, 61, QuantizationMode.TRN, OverflowMode.WRAP),
        (128, 61, QuantizationMode.TRN, OverflowMode.SAT),
        (128, 61, QuantizationMode.TRN, OverflowMode.NUMERIC_STD),
        (128, 63, QuantizationMode.RND_CONV, OverflowMode.SAT),
        (192, 9, QuantizationMode.TRN, OverflowMode.WRAP),
        (192, 9, QuantizationMode.TRN, OverflowMode.SAT),
    ],
)
def test_fixed_array_cast(
    benchmark, bits, dst_frac_bits, quantization, overflow
) -> None:
    values = np.random.default_rng(0).uniform(-8, 8, 4096)
    a = APyFixedArray.from_float(values, bits=bits, int_bits=4)
    benchmark(a.cast, 3, dst_frac_bits, quantization, overflow)


@pytest.mark.parametrize(
    ("complex_lhs", "complex_rhs"), [(False, False), (True, False), (True, True)]
)
@pytest.mark.parametrize(
    "quantization", [QuantizationMode.TRN, QuantizationMode.RND_CONV]
)
def test_single_limb_accumulator_quantization(
    benchmark, complex_lhs, complex_rhs, quantization
) -> None:
    rng = np.random.default_rng(0)
    values = rng.uniform(-2, 2, 4096) + 1j * rng.uniform(-2, 2, 4096)
    a = APyCFixedArray.from_complex(values, bits=12, frac_bits=10)
    lhs = a if complex_lhs else a.real
    rhs = a if complex_rhs else a.real
    # Even the complex product fits in one 32-bit limb, with eight bits to round.
    with APyFixedAccumulatorContext(bits=16, frac_bits=12, quantization=quantization):
        benchmark(lambda: lhs @ rhs)


@pytest.mark.parametrize("bits", [16, 48, 80])
@pytest.mark.parametrize("acc_bits_delta", [0, -4])
def test_fixed_accumulator_overflow(benchmark, bits, acc_bits_delta) -> None:
    values = np.random.default_rng(0).uniform(-1, 1, 4096)
    a = APyFixedArray.from_float(values, bits=bits, int_bits=1)
    with APyFixedAccumulatorContext(
        bits=2 * bits + acc_bits_delta,
        frac_bits=2 * (bits - 1),
        overflow=OverflowMode.SAT,
    ):
        benchmark(lambda: a @ a)


def test_fixed_matrix_multiplication_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)

    benchmark(lambda x, y: x @ y, a, b)


def test_fixed_matrix_multiplication_medium_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=39, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=39, int_bits=1)

    benchmark(lambda x, y: x @ y, a, b)


# def test_fixed_matrix_multiplication_200(benchmark):
#     a = APyFixedArray.from_float(np.random.rand(200, 200), bits=19, int_bits=1)
#     b = APyFixedArray.from_float(np.random.rand(200, 200), bits=19, int_bits=1)

#     benchmark(lambda x, y: x @ y, a, b)


def test_fixed_matrix_addition_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)

    benchmark(lambda x, y: x + y, a, b)


def test_fixed_matrix_addition_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)

    benchmark(lambda x, y: x + y, a, b)


def test_fixed_matrix_addition_long_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=200, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=200, int_bits=1)

    benchmark(lambda x, y: x + y, a, b)


def test_fixed_matrix_addition_different_wl_long_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=200, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=167, int_bits=13)

    benchmark(lambda x, y: x + y, a, b)


def test_fixed_matrix_addition_20_different_wl(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=15, int_bits=3)

    benchmark(lambda x, y: x + y, a, b)


def test_fixed_matrix_addition_200_different_wl(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=15, int_bits=3)

    benchmark(lambda x, y: x + y, a, b)


def test_fixed_matrix_elementwise_multiplication_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)

    benchmark(lambda x, y: x * y, a, b)


def test_fixed_matrix_elementwise_multiplication_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)

    benchmark(lambda x, y: x * y, a, b)


def test_fixed_matrix_elementwise_division_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)
    b[b == 0] = APyFixed(1, bits=19, int_bits=1)
    benchmark(lambda x, y: x / y, a, b)


def test_fixed_matrix_elementwise_division_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)
    b[b == 0] = APyFixed(1, bits=19, int_bits=1)
    benchmark(lambda x, y: x / y, a, b)


def test_fixed_matrix_elementwise_division_medium_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=40, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=40, int_bits=1)
    b[b == 0] = APyFixed(1, bits=40, int_bits=1)
    benchmark(lambda x, y: x / y, a, b)


def test_fixed_matrix_elementwise_division_medium_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=40, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=40, int_bits=1)
    b[b == 0] = APyFixed(1, bits=40, int_bits=1)
    benchmark(lambda x, y: x / y, a, b)


def test_fixed_matrix_elementwise_division_long_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=200, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=200, int_bits=1)
    b[b == 0] = APyFixed(1, bits=200, int_bits=1)
    benchmark(lambda x, y: x / y, a, b)


def test_fixed_matrix_elementwise_multiplication_medium_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=40, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=40, int_bits=1)

    benchmark(lambda x, y: x * y, a, b)


def test_fixed_matrix_elementwise_multiplication_medium_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=40, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=40, int_bits=1)

    benchmark(lambda x, y: x * y, a, b)


def test_fixed_matrix_negation_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)

    benchmark(lambda x: -x, a)


def test_fixed_matrix_negation_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)

    benchmark(lambda x: -x, a)


def test_fixed_matrix_negation_20_long(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=200, int_bits=1)

    benchmark(lambda x: -x, a)


def test_fixed_matrix_negation_200_long(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=200, int_bits=1)

    benchmark(lambda x: -x, a)


def test_fixed_matrix_abs_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)

    benchmark(abs, a)


def test_fixed_matrix_abs_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)

    benchmark(abs, a)


def test_fixed_scalar_matrix_addition_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0], bits=19, int_bits=1)

    benchmark(lambda x, y: x + y, a, b)


def test_fixed_scalar_matrix_addition_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0], bits=19, int_bits=1)

    benchmark(lambda x, y: x + y, a, b)


def test_fixed_scalar_matrix_multiplication_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=19, int_bits=1)

    benchmark(lambda x, y: x * y, a, b)


def test_fixed_scalar_matrix_multiplication_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=19, int_bits=1)

    benchmark(lambda x, y: x * y, a, b)


def test_fixed_scalar_matrix_multiplication_medium_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=40, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=40, int_bits=1)

    benchmark(lambda x, y: x * y, a, b)


def test_fixed_scalar_matrix_multiplication_medium_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=40, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=40, int_bits=1)

    benchmark(lambda x, y: x * y, a, b)


def test_fixed_matrix_creation_20(benchmark) -> None:
    a = np.random.rand(20, 20) - 0.5

    benchmark(APyFixedArray.from_float, a, 1, 19)


def test_fixed_matrix_creation_200(benchmark) -> None:
    a = np.random.rand(200, 200) - 0.5

    benchmark(APyFixedArray.from_float, a, 1, 19)


@pytest.mark.parametrize(
    ("source", "bits"), [("list", 20), ("list", 100), ("ndarray", 100)]
)
def test_fixed_numeric_construction(benchmark, source, bits) -> None:
    rng = np.random.default_rng(42)
    values = rng.random((200, 200)) - 0.5
    values = values.tolist() if source == "list" else values
    benchmark(APyFixedArray.from_float, values, int_bits=1, bits=bits)


@pytest.mark.parametrize("source", ["list", "ndarray"])
def test_fixed_integer_construction(benchmark, source) -> None:
    rng = np.random.default_rng(42)
    values = rng.integers(-(2**50), 2**50, (200, 200), dtype=np.int64)
    values = values.tolist() if source == "list" else values
    benchmark(APyFixedArray.from_float, values, int_bits=1, bits=20)


def test_fixed_matrix_to_numpy_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)

    benchmark(lambda x: x.to_numpy(), a)


def test_fixed_matrix_to_numpy_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)

    benchmark(lambda x: x.to_numpy(), a)


def test_fixed_vector_sum_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20) - 0.5, bits=19, int_bits=1)

    benchmark(sum, a)


def test_fixed_vector_max_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20) - 0.5, bits=19, int_bits=1)

    benchmark(max, a)


def test_fixed_convolve_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20) - 0.5, bits=19, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20) - 0.5, bits=19, int_bits=1)

    benchmark(lambda x, y: x.convolve(y), a, b)


def test_fixed_convolve_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200) - 0.5, bits=19, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(200) - 0.5, bits=19, int_bits=1)

    benchmark(lambda x, y: x.convolve(y), a, b)


def test_fixed_convolve_medium_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20) - 0.5, bits=39, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20) - 0.5, bits=39, int_bits=1)

    benchmark(lambda x, y: x.convolve(y), a, b)


def test_fixed_convolve_long_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20) - 0.5, bits=119, int_bits=1)
    b = APyFixedArray.from_float(np.random.rand(20) - 0.5, bits=119, int_bits=1)

    benchmark(lambda x, y: x.convolve(y), a, b)


def test_fixed_scalar_matrix_division_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=19, int_bits=1)
    if b == 0:
        b = APyFixed(1, bits=19, int_bits=1)
    benchmark(lambda x, y: x / y, a, b)


def test_fixed_scalar_matrix_division_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=19, int_bits=1)
    if b == 0:
        b = APyFixed(1, bits=19, int_bits=1)

    benchmark(lambda x, y: x / y, a, b)


def test_fixed_scalar_matrix_division_medium_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=40, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=40, int_bits=1)
    if b == 0:
        b = APyFixed(1, bits=40, int_bits=1)

    benchmark(lambda x, y: x / y, a, b)


def test_fixed_scalar_matrix_division_medium_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=40, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=40, int_bits=1)
    if b == 0:
        b = APyFixed(1, bits=40, int_bits=1)

    benchmark(lambda x, y: x / y, a, b)


def test_fixed_scalar_matrix_division_long_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=200, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=200, int_bits=1)
    if b == 0:
        b = APyFixed(1, bits=200, int_bits=1)

    benchmark(lambda x, y: x / y, a, b)


def test_fixed_scalar_matrix_reversed_division_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=19, int_bits=1)
    a[a == 0] = APyFixed(1, bits=19, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=19, int_bits=1)

    benchmark(lambda x, y: y / x, a, b)


def test_fixed_scalar_matrix_reversed_division_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=19, int_bits=1)
    a[a == 0] = APyFixed(1, bits=19, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=19, int_bits=1)

    benchmark(lambda x, y: y / x, a, b)


def test_fixed_scalar_matrix_reversed_division_medium_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=40, int_bits=1)
    a[a == 0] = APyFixed(1, bits=40, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=40, int_bits=1)

    benchmark(lambda x, y: y / x, a, b)


def test_fixed_scalar_matrix_reversed_division_medium_200(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(200, 200) - 0.5, bits=40, int_bits=1)
    a[a == 0] = APyFixed(1, bits=40, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=40, int_bits=1)

    benchmark(lambda x, y: y / x, a, b)


def test_fixed_scalar_matrix_reversed_division_long_20(benchmark) -> None:
    a = APyFixedArray.from_float(np.random.rand(20, 20) - 0.5, bits=200, int_bits=1)
    a[a == 0] = APyFixed(1, bits=200, int_bits=1)
    b = APyFixed.from_float(np.random.rand(1)[0] - 0.5, bits=200, int_bits=1)

    benchmark(lambda x, y: y / x, a, b)
