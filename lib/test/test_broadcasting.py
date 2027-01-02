from collections.abc import Callable, Sequence
from itertools import product
from operator import add, mul, sub, truediv
from typing import Any

import pytest

from apytypes import (
    APyCFixedArray,
    APyCFloatArray,
    APyFixedArray,
    APyFloatArray,
    APyFloatQuantizationContext,
    QuantizationMode,
)
from apytypes.typing import APyArray

# pyright: reportExplicitAny=false
# pyright: reportAny=false


def all_shapes(ndim: int, dim_elements: int):
    """
    Return a list of all possible shapes with `ndim` dimensions, spanning from one to
    `dim_elements` (inclusive)
    """
    return product(range(1, dim_elements + 1), repeat=ndim)


def apyfloatarray_from_float(sfp: Sequence[Any] | Any):
    return APyFloatArray.from_float(sfp, man_bits=52, exp_bits=11)


def apyfixedarray_from_float(sfp: Sequence[Any] | Any):
    return APyFixedArray.from_float(sfp, int_bits=200, frac_bits=0)


def apycfloatarray_from_float(sfp: Sequence[Any] | Any):
    return APyCFloatArray.from_float(sfp, man_bits=52, exp_bits=11)


def apycfixedarray_from_float(sfp: Sequence[Any] | Any):
    return APyCFixedArray.from_float(sfp, int_bits=200, frac_bits=0)


# APyTypes array convenience generators
apy_from_float_generators = (
    apyfixedarray_from_float,
    apyfloatarray_from_float,
    apycfixedarray_from_float,
    apycfloatarray_from_float,
)


@pytest.mark.parametrize("apy_from_float", apy_from_float_generators)
def test_array_broadcast_to(apy_from_float: Callable[[Sequence[Any]], APyArray]):
    MAX_NDIM = 3
    MAX_DIM_ELEMENTS = 3
    np = pytest.importorskip("numpy")

    # Iterate over all possible source and destination shapes and test
    for src_ndim, dst_ndim in product(range(1, MAX_NDIM + 1), range(1, MAX_NDIM + 1)):
        src_shapes = all_shapes(src_ndim, MAX_DIM_ELEMENTS)
        dst_shapes = all_shapes(dst_ndim, MAX_DIM_ELEMENTS)
        for src_shape, dst_shape in product(src_shapes, dst_shapes):
            numpy_src = np.arange(np.prod(src_shape), dtype=float).reshape(src_shape)
            apy_src = apy_from_float(numpy_src)
            try:
                numpy_res = np.broadcast_to(numpy_src, dst_shape)
                apy_res = apy_src.broadcast_to(dst_shape).to_numpy()
                assert np.all(numpy_res == apy_res)
            except ValueError:
                # `ValueError` raised by `np.broadcast_to()` or `apy_src.broadcast_to()`
                # for illegal broadcast. Make sure *both* arrays raises `ValueError`
                with pytest.raises(ValueError):  # noqa: PT011
                    _ = np.broadcast_to(numpy_src, dst_shape)
                with pytest.raises(ValueError, match="Operands could not be broadcast"):
                    _ = apy_src.broadcast_to(dst_shape)


@pytest.mark.parametrize("apy_from_float", apy_from_float_generators)
def test_array_broadcast_to_integer(
    apy_from_float: Callable[[Sequence[Any]], APyArray],
):
    np = pytest.importorskip("numpy")
    assert np.all(apy_from_float([1.0]).broadcast_to(9).to_numpy() == np.ones((9,)))


@pytest.mark.parametrize("apy_from_float", apy_from_float_generators)
def test_array_broadcast_to_raises(apy_from_float: Callable[[Sequence[Any]], APyArray]):
    # Can not broadcast if any of the destination dimensions are zero
    # Cannot broadcast if any of the destination dimensions are zero
    with pytest.raises(ValueError, match="Operands could not be broadcast together"):
        _ = apy_from_float([1.0]).broadcast_to((3, 2, 1, 0, 1))

    # Cannot broadcast if the destination number-of-dimensions is zero
    with pytest.raises(ValueError, match="Operands could not be broadcast together"):
        _ = apy_from_float([1.0]).broadcast_to(())


@pytest.mark.parametrize(
    ("a_shape", "b_shape"),
    [
        ((5, 1, 3, 4), (5, 5, 1, 4)),
        ((1, 3, 4), (5, 5, 1, 4)),
        ((5, 1, 3, 4), (5, 1, 4)),
    ],
)
@pytest.mark.parametrize(
    "bin_func",
    [
        lambda a, b: a + b,
        lambda a, b: a - b,
        lambda a, b: a / b,
        lambda a, b: a * b,
    ],
)
@pytest.mark.parametrize("apy_from_float", apy_from_float_generators)
def test_array_broadcast_arithmetic(
    bin_func: Callable[[Any, Any], Any],
    apy_from_float: Callable[[Sequence[Any]], APyArray],
    a_shape: tuple[int, ...],
    b_shape: tuple[int, ...],
):
    np = pytest.importorskip("numpy")
    a = np.arange(1, np.prod(a_shape) + 1).reshape(a_shape)
    b = np.ones(b_shape)
    ref = bin_func(a, b)
    acc = bin_func(apy_from_float(a), apy_from_float(b))
    assert np.all(ref == acc)


@pytest.mark.parametrize("op", [add, sub, mul, truediv])
@pytest.mark.parametrize(
    "mode", [QuantizationMode.STOCH_EQUAL, QuantizationMode.STOCH_WEIGHTED]
)
def test_complex_broadcast_rounding_order(op, mode):
    a = APyCFloatArray.from_complex([[1.375 - 0.875j], [-2.25 + 1.5j]], 5, 4)
    b = APyCFloatArray.from_complex([0.75 + 0.625j, 2.25j, -1.875 + 0.25j], 4, 3)
    for lhs, rhs in [(a, b), (b, a)]:
        with APyFloatQuantizationContext(mode, seed=42):
            actual = op(lhs, rhs)
        with APyFloatQuantizationContext(mode, seed=42):
            expected = op(lhs.broadcast_to((2, 3)), rhs.broadcast_to((2, 3)))
        assert actual.is_identical(expected)


@pytest.mark.parametrize("op", [mul, truediv])
def test_mixed_fixed_broadcast_item_sizes(op):
    a = APyCFixedArray.from_complex([[3 - 4j], [1 + 2j]], int_bits=72, frac_bits=6)
    b = APyFixedArray.from_float([1.5, -2.0, 4.0], int_bits=4, frac_bits=3)
    for lhs, rhs in [(a, b), (b, a)]:
        assert op(lhs, rhs).is_identical(
            op(lhs.broadcast_to((2, 3)), rhs.broadcast_to((2, 3)))
        )


@pytest.mark.parametrize("op", [add, sub])
def test_single_limb_complex_broadcast_aligns_binary_points(op):
    a = APyCFixedArray.from_complex(
        [[1.25 - 0.5j], [-3 + 0.75j]], int_bits=4, frac_bits=2
    )
    b = APyCFixedArray.from_complex([0.125j, 2.5, -1.875j], int_bits=3, frac_bits=3)
    assert op(a, b).is_identical(op(a.broadcast_to((2, 3)), b.broadcast_to((2, 3))))


def test_repeated_float_numerator_different_exponent_widths():
    a = APyFloatArray.from_float([[float("inf")], [-0.0]], exp_bits=5, man_bits=4)
    b = APyFloatArray.from_float(
        [float("inf"), float("nan"), 1.0], exp_bits=4, man_bits=3
    )
    assert (a / b).is_identical(a.broadcast_to((2, 3)) / b.broadcast_to((2, 3)))


@pytest.mark.parametrize("cls", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize(("m", "n"), [(9, 7), (41, 28), (72, 11), (135, 80)])
def test_fixed_broadcast_limb_boundaries(cls, m, n):
    a = [-(1 << (m - 1)), 3, (1 << (m - 1)) - 1]
    b = [-3, (1 << (n - 1)) - 1]
    if cls is APyCFixedArray:
        a = [[x, y] for x, y in zip(a, [7, -5, 0], strict=True)]
        b = [[b[0], b[1]], [b[1], 0]]
    row = cls(a, bits=m, frac_bits=3)
    column = cls(b, bits=n, frac_bits=n - 4).reshape((2, 1))
    for lhs, rhs in [(row, column), (column, row)]:
        for op in (add, sub, mul, truediv):
            actual = op(lhs, rhs)
            for i, j in product(range(2), range(3)):
                x, y = row[j], column[i, 0]
                expected = op(x, y) if lhs is row else op(y, x)
                assert actual[i, j].is_identical(expected)

    column[1, 0] = 0
    with pytest.raises(ZeroDivisionError):
        _ = row / column
