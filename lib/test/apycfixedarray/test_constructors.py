import pytest

from apytypes import APyCFixedArray, APyFixedCastContext, QuantizationMode


@pytest.mark.parametrize(
    ("lst", "ref"),
    [
        ([1], APyCFixedArray.from_complex([1], int_bits=10, frac_bits=0)),
        ([1, 2], APyCFixedArray.from_complex([1 + 2j], int_bits=10, frac_bits=0)),
        ([1, 3, 4], APyCFixedArray.from_complex([1, 3, 4], int_bits=10, frac_bits=0)),
        ([[1], [2]], APyCFixedArray.from_complex([[1], [2]], int_bits=10, frac_bits=0)),
        (
            [[1, 2], [3, 4]],
            APyCFixedArray.from_complex([1 + 2j, 3 + 4j], int_bits=10, frac_bits=0),
        ),
        (
            [[[1, 2]], [[3, 4]]],
            APyCFixedArray.from_complex([[1 + 2j], [3 + 4j]], int_bits=10, frac_bits=0),
        ),
    ],
)
def test_constructor_complex_collapse_from_list(
    lst: list[list[int] | int], ref: APyCFixedArray
):
    assert APyCFixedArray(lst, int_bits=10, frac_bits=0).is_identical(ref)


@pytest.mark.parametrize(
    "dt",
    ["int64", "int32", "int16", "int8", "uint64", "uint32", "uint16", "uint8"],
)
@pytest.mark.parametrize(
    ("lst", "ref"),
    [
        ([1], APyCFixedArray.from_complex([1], int_bits=10, frac_bits=0)),
        ([1, 2], APyCFixedArray.from_complex([1 + 2j], int_bits=10, frac_bits=0)),
        ([1, 3, 4], APyCFixedArray.from_complex([1, 3, 4], int_bits=10, frac_bits=0)),
        ([[1], [2]], APyCFixedArray.from_complex([[1], [2]], int_bits=10, frac_bits=0)),
        (
            [[1, 2], [3, 4]],
            APyCFixedArray.from_complex([1 + 2j, 3 + 4j], int_bits=10, frac_bits=0),
        ),
        (
            [[[1, 2]], [[3, 4]]],
            APyCFixedArray.from_complex([[1 + 2j], [3 + 4j]], int_bits=10, frac_bits=0),
        ),
    ],
)
def test_constructor_complex_collapse_from_numpy(
    dt: str, lst: list[list[int] | int], ref: APyCFixedArray
):
    np = pytest.importorskip("numpy")
    np_lst = np.array(lst, dtype=dt)
    assert APyCFixedArray(np_lst, int_bits=10, frac_bits=0).is_identical(ref)


@pytest.mark.parametrize("dtype", ["float32", "float64"])
def test_from_real_float_ndarray_multi_limb(dtype):
    np = pytest.importorskip("numpy")
    values = np.array([1.25, -2.5], dtype=dtype)

    # 65 fractional bits force more than one limb per component.
    a = APyCFixedArray.from_array(values, int_bits=3, frac_bits=65)
    assert a.is_identical(
        APyCFixedArray([(5 << 63, 0), (-(5 << 64), 0)], int_bits=3, frac_bits=65)
    )
    with APyFixedCastContext(quantization=QuantizationMode.TRN_INF):
        assert a.cast(frac_bits=0).is_identical(
            APyCFixedArray.from_complex([2, -2], int_bits=3, frac_bits=0)
        )
