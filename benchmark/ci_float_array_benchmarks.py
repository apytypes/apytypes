import numpy as np
import pytest

from apytypes import (
    APyFloat,
    APyFloatArray,
    APyFloatQuantizationContext,
    QuantizationMode,
)


def test_float_matrix_multiplication_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)
    b = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)

    benchmark(lambda x, y: x @ y, a, b)


# def test_float_matrix_multiplication_200(benchmark):
#     a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)
#     b = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)

#     benchmark(lambda x, y: x @ y, a, b)


def test_float_matrix_addition_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)
    b = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)

    benchmark(lambda x, y: x + y, a, b)


def test_float_matrix_addition_200(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)
    b = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)

    benchmark(lambda x, y: x + y, a, b)


def test_float_matrix_elementwise_multiplication_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)
    b = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)

    benchmark(lambda x, y: x * y, a, b)


def test_float_matrix_elementwise_multiplication_200(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)
    b = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)

    benchmark(lambda x, y: x * y, a, b)


@pytest.mark.parametrize("man_bits", [32, 52, 61])
@pytest.mark.parametrize("mode", [QuantizationMode.RND_CONV, QuantizationMode.TRN_ZERO])
def test_wide_float_array_multiplication(benchmark, man_bits, mode) -> None:
    rng = np.random.default_rng(42)

    def operand():
        # Generate the fields directly so even the low bits beyond binary64 vary.
        return APyFloatArray(
            rng.integers(2, size=40_000).tolist(),
            rng.integers(1019, 1028, size=40_000).tolist(),
            rng.integers(1 << man_bits, size=40_000, dtype=np.int64).tolist(),
            exp_bits=11,
            man_bits=man_bits,
        )

    a, b = operand(), operand()
    with APyFloatQuantizationContext(mode):
        benchmark(lambda x, y: x * y, a, b)


# def test_float_matrix_negation_20(benchmark):
#     a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)

#     benchmark(lambda x: -x, a)


# def test_float_matrix_negation_200(benchmark):
#     a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)

#     benchmark(lambda x: -x, a)


# def test_float_matrix_abs_20(benchmark):
#     a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)

#     benchmark(abs, a)


# def test_float_matrix_abs_200(benchmark):
#     a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)

#     benchmark(abs, a)


def test_float_scalar_matrix_addition_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)
    b = APyFloat.from_float(np.random.rand(1)[0] - 0.5, 4, 7)

    benchmark(lambda x, y: x + y, a, b)


def test_float_scalar_matrix_addition_200(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)
    b = APyFloat.from_float(np.random.rand(1)[0] - 0.5, 4, 7)

    benchmark(lambda x, y: x + y, a, b)


def test_float_scalar_matrix_multiplication_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)
    b = APyFloat.from_float(np.random.rand(1)[0] - 0.5, 4, 7)

    benchmark(lambda x, y: x * y, a, b)


def test_float_scalar_matrix_multiplication_200(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)
    b = APyFloat.from_float(np.random.rand(1)[0] - 0.5, 4, 7)

    benchmark(lambda x, y: x * y, a, b)


def test_float_matrix_creation_20(benchmark) -> None:
    a = np.random.rand(20, 20)

    benchmark(APyFloatArray.from_float, a, 4, 7)


def test_float_matrix_creation_200(benchmark) -> None:
    a = np.random.rand(200, 200)

    benchmark(APyFloatArray.from_float, a, 4, 7)


@pytest.mark.parametrize("subnormals", [False, True])
@pytest.mark.parametrize("dtype", [np.float16, np.float32, np.float64, np.int64])
def test_float_from_numpy_formats(benchmark, dtype, subnormals) -> None:
    rng = np.random.default_rng(42)
    a = rng.uniform(-1024, 1024, 40_000).astype(dtype)
    benchmark(APyFloatArray.from_float, a, 6, 13, 28, subnormals=subnormals)


def test_float_from_bits_numpy(benchmark) -> None:
    a = np.random.default_rng(42).integers(1 << 20, size=40_000, dtype=np.uint32)
    benchmark(APyFloatArray.from_bits, a, 6, 13, 28)


@pytest.mark.parametrize("subnormals", [False, True])
def test_float_cast_underflow(benchmark, subnormals) -> None:
    a = APyFloatArray.from_float(
        np.random.default_rng(42).uniform(-0.1, 0.1, 40_000), 6, 13, 28
    )
    benchmark(a.cast, 4, 3, 7, subnormals=subnormals)


def test_float_list_creation_40000(benchmark) -> None:
    values = np.random.rand(40_000).tolist()
    benchmark(APyFloatArray.from_float, values, 4, 7)


def test_float_nested_list_creation_200(benchmark) -> None:
    rows = np.random.rand(200, 200).tolist()
    benchmark(APyFloatArray.from_float, rows, 4, 7)


def test_float_matrix_to_numpy_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)

    benchmark(lambda x: x.to_numpy(), a)


def test_float_matrix_to_numpy_200(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)

    benchmark(lambda x: x.to_numpy(), a)


@pytest.mark.parametrize(
    ("exp_bits", "man_bits", "bias"),
    [(6, 13, 28), (10, 33, 511), (13, 56, 4095), (11, 52, 1023)],
)
def test_float_to_numpy_formats(benchmark, exp_bits, man_bits, bias) -> None:
    rng = np.random.default_rng(42)
    # Generate the fraction directly so narrowing also exercises rounding.
    a = APyFloatArray(
        rng.integers(2, size=40_000),
        rng.integers(bias - 8, bias + 8, size=40_000),
        rng.integers(1 << man_bits, size=40_000, dtype=np.int64),
        exp_bits,
        man_bits,
        bias,
    )
    benchmark(a.to_numpy)


def test_float_matrix_cast_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 8, 20)

    benchmark(lambda x: x.cast(4, 7), a)


def test_float_matrix_cast_200(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 8, 20)

    benchmark(lambda x: x.cast(4, 7), a)


def test_float_convolve_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20) - 0.5, 8, 20)
    b = APyFloatArray.from_float(np.random.rand(20) - 0.5, 8, 20)

    benchmark(lambda x, y: x.convolve(y), a, b)


def test_float_convolve_200(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(200) - 0.5, 8, 20)
    b = APyFloatArray.from_float(np.random.rand(200) - 0.5, 8, 20)

    benchmark(lambda x, y: x.convolve(y), a, b)


def test_float_convolve_long_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20) - 0.5, 10, 50)
    b = APyFloatArray.from_float(np.random.rand(20) - 0.5, 10, 50)

    benchmark(lambda x, y: x.convolve(y), a, b)


def test_float_matrix_elementwise_division_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)
    b = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)

    benchmark(lambda x, y: x / y, a, b)


def test_float_matrix_elementwise_division_200(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)
    b = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)

    benchmark(lambda x, y: x / y, a, b)


def test_float_scalar_matrix_division_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)
    b = APyFloat.from_float(np.random.rand(1)[0] - 0.5, 4, 7)

    benchmark(lambda x, y: x / y, a, b)


def test_float_scalar_matrix_division_200(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)
    b = APyFloat.from_float(np.random.rand(1)[0] - 0.5, 4, 7)

    benchmark(lambda x, y: x / y, a, b)


def test_float_scalar_matrix_reversed_division_20(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(20, 20) - 0.5, 4, 7)
    b = APyFloat.from_float(np.random.rand(1)[0] - 0.5, 4, 7)

    benchmark(lambda x, y: y / x, a, b)


def test_float_scalar_matrix_reversed_division_200(benchmark) -> None:
    a = APyFloatArray.from_float(np.random.rand(200, 200) - 0.5, 4, 7)
    b = APyFloat.from_float(np.random.rand(1)[0] - 0.5, 4, 7)

    benchmark(lambda x, y: y / x, a, b)
