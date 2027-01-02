import operator

import pytest

from apytypes import APyCFloatArray, APyFloatArray, fp


@pytest.mark.float_array
@pytest.mark.parametrize(("exp_bits", "man_bits"), [(4, 3), (5, 4)])
def test_compare_scalar_special_values(exp_bits: int, man_bits: int):
    np = pytest.importorskip("numpy")
    # The smallest E4M3 subnormal is normal in E5M4.
    tiny = 2**-9
    values = [-np.inf, -1, -tiny, -0.0, 0.0, tiny, 1, np.inf, np.nan]
    x = APyFloatArray.from_float(values, exp_bits, man_bits)
    scalars = APyFloatArray.from_float(values, 4, 3)
    reference = np.array(values)
    ops = (operator.eq, operator.ne, operator.lt, operator.le, operator.gt, operator.ge)
    for i, value in enumerate(values):
        for op in ops:
            assert op(x, scalars[i]).tolist() == op(reference, value).tolist()


@pytest.mark.float_array
def test_compare_complex_scalar_mixed_formats():
    pytest.importorskip("numpy")
    value = 1 + 1j * 2**-9
    x = APyCFloatArray.from_float([value, 1, -value, complex(1, float("nan"))], 5, 4)
    y = APyCFloatArray.from_float([value], 4, 3)[0]
    assert (x == y).tolist() == [True, False, False, False]
    assert (x != y).tolist() == [False, True, True, True]


@pytest.mark.float_array
@pytest.mark.parametrize("scalar_rhs", [False, True])
def test_compare_without_rounding_difference(scalar_rhs: bool):
    pytest.importorskip("numpy")
    # Each nonzero value is half a subnormal step in the subtraction format.
    x = APyFloatArray.from_float([2**-10, 0, -(2**-10)], 4, 3, bias=8)
    zeros = APyFloatArray.from_bits([0], 4, 3, bias=6)
    y = zeros[0] if scalar_rhs else zeros
    assert (x == y).tolist() == [False, True, False]
    assert (x != y).tolist() == [True, False, True]
    assert (x < y).tolist() == [False, False, True]
    assert (x <= y).tolist() == [False, True, True]
    assert (x > y).tolist() == [True, False, False]
    assert (x >= y).tolist() == [True, True, False]


@pytest.mark.float_array
@pytest.mark.parametrize("cls", [APyFloatArray, APyCFloatArray])
def test_empty_mixed_bias_equality(cls):
    pytest.importorskip("numpy")
    x = cls.from_float([], 4, 3, bias=8)
    y = cls.from_float([], 5, 4, bias=6)
    assert (x == y).shape == (0,)


@pytest.mark.float_array
def test_compare_broadcast_outer_axis():
    pytest.importorskip("numpy")
    x = APyFloatArray.from_float([[1, 4, 3], [3, 0, -1]], 5, 4)
    y = APyFloatArray.from_float([2, 1, 3], 4, 3)
    assert (x < y).tolist() == [[True, False, False], [False, True, True]]


@pytest.mark.float_array
def test_complex_broadcast_mixed_bias_equality():
    pytest.importorskip("numpy")
    x = APyCFloatArray.from_float([[1], [1 + 1j * 2**-10]], 4, 3, bias=8)
    y = APyCFloatArray.from_float([1, 2], 4, 3, bias=6)
    assert (x == y).tolist() == [[True, False], [False, False]]
    assert (x != y[0]).tolist() == [[False], [True]]


@pytest.mark.parametrize("a_exp_bits", [10, 15])
@pytest.mark.parametrize("a_man_bits", [10, 11, 13])
@pytest.mark.parametrize("b_exp_bits", [10, 15])
@pytest.mark.parametrize("b_man_bits", [10, 11, 13])
@pytest.mark.parametrize("b_add_val", [-4.25, 0.0, 0.25, 250.0])
@pytest.mark.parametrize("force_complex", [False, True])
def test_compare_eq(
    a_exp_bits: int,
    a_man_bits: int,
    b_exp_bits: int,
    b_man_bits: int,
    b_add_val: float,
    force_complex: bool,
):
    np = pytest.importorskip("numpy")
    a = fp(
        range(0, 100, +1), a_exp_bits, a_man_bits, force_complex=force_complex
    ).reshape((10, 10))
    b = fp(
        range(100, 0, -1), b_exp_bits, b_man_bits, force_complex=force_complex
    ).reshape((10, 10))
    b += b_add_val

    # Equality operation is commutative
    assert np.all((a == b) == (b == a))
    assert np.all((a != b) == (b != a))
    assert np.all((a != b) != (b == a))
    assert np.all((a == b) != (b != a))

    assert np.all((a == b) == (a.to_numpy() == b.to_numpy()))
    assert np.all((a != b) == (a.to_numpy() != b.to_numpy()))


@pytest.mark.parametrize("a_exp_bits", [10, 15])
@pytest.mark.parametrize("a_man_bits", [10, 11, 13])
@pytest.mark.parametrize("b_exp_bits", [10, 15])
@pytest.mark.parametrize("b_man_bits", [10, 11, 13])
@pytest.mark.parametrize("b_add_val", [-4.25, 0.0, 0.25, 250.0])
def test_compare_total_order(
    a_exp_bits: int,
    a_man_bits: int,
    b_exp_bits: int,
    b_man_bits: int,
    b_add_val: float,
):
    np = pytest.importorskip("numpy")
    a = fp(range(0, 100, +1), a_exp_bits, a_man_bits).reshape((10, 10))
    b = fp(range(100, 0, -1), b_exp_bits, b_man_bits).reshape((10, 10))
    b += b_add_val

    # Operation symmetry
    assert np.all((a < b) == (b > a))
    assert np.all((a > b) == (b < a))
    assert np.all((a <= b) == (b >= a))
    assert np.all((a >= b) == (b <= a))

    assert np.all((a < b) == (a.to_numpy() < b.to_numpy()))
    assert np.all((b < a) == (b.to_numpy() < a.to_numpy()))
    assert np.all((a > b) == (a.to_numpy() > b.to_numpy()))
    assert np.all((b > a) == (b.to_numpy() > a.to_numpy()))
    assert np.all((a <= b) == (a.to_numpy() <= b.to_numpy()))
    assert np.all((b <= a) == (b.to_numpy() <= a.to_numpy()))
    assert np.all((a >= b) == (a.to_numpy() >= b.to_numpy()))
    assert np.all((b >= a) == (b.to_numpy() >= a.to_numpy()))
