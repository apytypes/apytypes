import pytest

from apytypes import APyCFixed, APyCFixedArray


@pytest.mark.parametrize("bits", [63, 64, 129])
def test_compare_same_format(bits: int):
    pytest.importorskip("numpy")
    high = 1 << (bits - 1)
    a = APyCFixedArray([(high, 0), (0, high), (-1, -1), (0, 0)], bits=bits, int_bits=3)
    b = APyCFixedArray([(0, 0), (0, 0), (-1, -1), (0, 1)], bits=bits, int_bits=3)
    assert (a == b).tolist() == [False, False, True, False]
    assert (a != b).tolist() == [True, True, False, True]


@pytest.mark.parametrize("bits", [16, 64, 129])
@pytest.mark.parametrize("extra_frac_bits", [0, 1])
def test_compare_scalar(bits: int, extra_frac_bits: int):
    pytest.importorskip("numpy")
    high = -(1 << (bits - 1))
    a = APyCFixedArray(
        [(high, -1), (0, -1), (high, -2), (high, -1)], bits=bits, int_bits=3
    ).reshape((2, 2))
    scalar = APyCFixed(
        (high << extra_frac_bits, -1 << extra_frac_bits),
        bits=bits + extra_frac_bits,
        int_bits=3,
    )
    assert (a == scalar).tolist() == [[True, False], [False, True]]
    assert (a != scalar).tolist() == [[False, True], [True, False]]


@pytest.mark.parametrize("a_int_bits", [10, 15])
@pytest.mark.parametrize("a_frac_bits", [10, 11, 13])
@pytest.mark.parametrize("b_int_bits", [10, 15])
@pytest.mark.parametrize("b_frac_bits", [10, 11, 13])
@pytest.mark.parametrize("b_add_val", [-4.25, 0.0, 0.25, 250.0, 4.25j, 1.0 + 1.0j])
def test_compare_eq(
    a_int_bits: int,
    a_frac_bits: int,
    b_int_bits: int,
    b_frac_bits: int,
    b_add_val: complex,
):
    np = pytest.importorskip("numpy")
    range_a = [(a, a) for a in range(0, 100, +1)]
    range_b = [(b, b) for b in range(100, 0, -1)]
    a = APyCFixedArray(range_a, a_int_bits, a_frac_bits).reshape((10, 10))
    b = APyCFixedArray(range_b, b_int_bits, b_frac_bits).reshape((10, 10))
    b += b_add_val

    # Equality operation is commutative
    assert np.all((a == b) == (b == a))
    assert np.all((a != b) == (b != a))
    assert np.all((a != b) != (b == a))
    assert np.all((a == b) != (b != a))

    assert np.all((a == b) == (a.to_numpy() == b.to_numpy()))
    assert np.all((a != b) == (a.to_numpy() != b.to_numpy()))
