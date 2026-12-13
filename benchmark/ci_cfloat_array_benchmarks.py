import numpy as np
import pytest

from apytypes import APyCFloat, APyCFloatArray


def test_cfloat_matrix_multiplication_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )
    b = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )

    benchmark(lambda x, y: x @ y, a, b)


# def test_cfloat_matrix_multiplication_200(benchmark):
#     a = APyCFloatArray.from_complex(np.random.rand(200, 200) - 0.5 + 1j*(np.random.rand(200, 200) - 0.5), 4, 7)
#     b = APyCFloatArray.from_complex(np.random.rand(200, 200) - 0.5 + 1j*(np.random.rand(200, 200) - 0.5), 4, 7)

#     benchmark(lambda x, y: x @ y, a, b)


def test_cfloat_matrix_addition_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )
    b = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )

    benchmark(lambda x, y: x + y, a, b)


def test_cfloat_matrix_addition_200(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 4, 7
    )
    b = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 4, 7
    )

    benchmark(lambda x, y: x + y, a, b)


def test_cfloat_matrix_elementwise_multiplication_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )
    b = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )

    benchmark(lambda x, y: x * y, a, b)


def test_cfloat_matrix_elementwise_multiplication_200(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 4, 7
    )
    b = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 4, 7
    )

    benchmark(lambda x, y: x * y, a, b)


# def test_cfloat_matrix_negation_20(benchmark):
#     a = APyCFloatArray.from_complex(np.random.rand(20, 20) - 0.5 + 1j*(np.random.rand(20, 20) - 0.5), 4, 7)

#     benchmark(lambda x: -x, a)


# def test_cfloat_matrix_negation_200(benchmark):
#     a = APyCFloatArray.from_complex(np.random.rand(200, 200) - 0.5 + 1j*(np.random.rand(200, 200) - 0.5), 4, 7)

#     benchmark(lambda x: -x, a)


# def test_cfloat_matrix_abs_20(benchmark):
#     a = APyCFloatArray.from_complex(np.random.rand(20, 20) - 0.5 + 1j*(np.random.rand(20, 20) - 0.5), 4, 7)

#     benchmark(abs, a)


# def test_cfloat_matrix_abs_200(benchmark):
#     a = APyCFloatArray.from_complex(np.random.rand(200, 200) - 0.5 + 1j*(np.random.rand(200, 200) - 0.5), 4, 7)

#     benchmark(abs, a)


def test_cfloat_scalar_matrix_addition_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )
    b = APyCFloat.from_complex(
        np.random.rand(1)[0] - 0.5 + 1j * (np.random.rand(1)[0] - 0.5), 4, 7
    )

    benchmark(lambda x, y: x + y, a, b)


def test_cfloat_scalar_matrix_addition_200(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 4, 7
    )
    b = APyCFloat.from_complex(
        np.random.rand(1)[0] - 0.5 + 1j * (np.random.rand(1)[0] - 0.5), 4, 7
    )

    benchmark(lambda x, y: x + y, a, b)


def test_cfloat_scalar_matrix_multiplication_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )
    b = APyCFloat.from_complex(
        np.random.rand(1)[0] - 0.5 + 1j * (np.random.rand(1)[0] - 0.5), 4, 7
    )

    benchmark(lambda x, y: x * y, a, b)


def test_cfloat_scalar_matrix_multiplication_200(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 4, 7
    )
    b = APyCFloat.from_complex(
        np.random.rand(1)[0] - 0.5 + 1j * (np.random.rand(1)[0] - 0.5), 4, 7
    )

    benchmark(lambda x, y: x * y, a, b)


def test_cfloat_matrix_creation_20(benchmark) -> None:
    a = np.random.rand(20, 20)

    benchmark(APyCFloatArray.from_complex, a, 4, 7)


def test_cfloat_matrix_creation_200(benchmark) -> None:
    a = np.random.rand(200, 200)

    benchmark(APyCFloatArray.from_complex, a, 4, 7)


@pytest.mark.parametrize("source", ["complex128", "nested_list"])
@pytest.mark.parametrize(("exp_bits", "man_bits"), [(4, 7), (11, 52)])
def test_cfloat_matrix_creation_complex(benchmark, source, exp_bits, man_bits) -> None:
    rng = np.random.default_rng(42)
    a = rng.random((200, 200)) - 0.5 + 1j * (rng.random((200, 200)) - 0.5)
    values = a.tolist() if source == "nested_list" else a
    benchmark(APyCFloatArray.from_complex, values, exp_bits, man_bits)


def test_cfloat_matrix_to_numpy_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )

    benchmark(lambda x: x.to_numpy(), a)


def test_cfloat_matrix_to_numpy_200(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 4, 7
    )

    benchmark(lambda x: x.to_numpy(), a)


def test_cfloat_matrix_cast_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 8, 20
    )

    benchmark(lambda x: x.cast(4, 7), a)


def test_cfloat_matrix_cast_200(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 8, 20
    )

    benchmark(lambda x: x.cast(4, 7), a)


def test_cfloat_convolve_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(np.random.rand(20) - 0.5, 8, 20)
    b = APyCFloatArray.from_complex(np.random.rand(20) - 0.5, 8, 20)

    benchmark(lambda x, y: x.convolve(y), a, b)


def test_cfloat_convolve_200(benchmark) -> None:
    a = APyCFloatArray.from_complex(np.random.rand(200) - 0.5, 8, 20)
    b = APyCFloatArray.from_complex(np.random.rand(200) - 0.5, 8, 20)

    benchmark(lambda x, y: x.convolve(y), a, b)


def test_cfloat_convolve_long_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(np.random.rand(20) - 0.5, 10, 50)
    b = APyCFloatArray.from_complex(np.random.rand(20) - 0.5, 10, 50)

    benchmark(lambda x, y: x.convolve(y), a, b)


def test_cfloat_matrix_elementwise_division_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )
    b = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )

    benchmark(lambda x, y: x / y, a, b)


def test_cfloat_matrix_elementwise_division_200(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 4, 7
    )
    b = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 4, 7
    )

    benchmark(lambda x, y: x / y, a, b)


def test_cfloat_scalar_matrix_division_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )
    b = APyCFloat.from_complex(
        np.random.rand(1)[0] - 0.5 + 1j * (np.random.rand(1)[0] - 0.5), 4, 7
    )

    benchmark(lambda x, y: x / y, a, b)


def test_cfloat_scalar_matrix_division_200(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 4, 7
    )
    b = APyCFloat.from_complex(
        np.random.rand(1)[0] - 0.5 + 1j * (np.random.rand(1)[0] - 0.5), 4, 7
    )

    benchmark(lambda x, y: x / y, a, b)


@pytest.mark.parametrize(
    ("lhs_spec", "rhs_spec"), [((4, 7, 7), (4, 7, 7)), ((11, 52, 1023), (8, 23, 123))]
)
@pytest.mark.parametrize("divisor", [0.75 - 0.25j, 0.25 - 0.75j])
def test_cfloat_array_divided_by_scalar(benchmark, lhs_spec, rhs_spec, divisor) -> None:
    rng = np.random.default_rng(42)
    values = rng.random((200, 200)) - 0.5 + 1j * (rng.random((200, 200)) - 0.5)
    array = APyCFloatArray.from_complex(values, *lhs_spec)
    scalar = APyCFloat.from_complex(divisor, *rhs_spec)
    benchmark(lambda: array / scalar)


def test_cfloat_scalar_matrix_reversed_division_20(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(20, 20) - 0.5 + 1j * (np.random.rand(20, 20) - 0.5), 4, 7
    )
    b = APyCFloat.from_complex(
        np.random.rand(1)[0] - 0.5 + 1j * (np.random.rand(1)[0] - 0.5), 4, 7
    )

    benchmark(lambda x, y: y / x, a, b)


def test_cfloat_scalar_matrix_reversed_division_200(benchmark) -> None:
    a = APyCFloatArray.from_complex(
        np.random.rand(200, 200) - 0.5 + 1j * (np.random.rand(200, 200) - 0.5), 4, 7
    )
    b = APyCFloat.from_complex(
        np.random.rand(1)[0] - 0.5 + 1j * (np.random.rand(1)[0] - 0.5), 4, 7
    )

    benchmark(lambda x, y: y / x, a, b)
