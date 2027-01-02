from itertools import product
from math import prod

import pytest

from apytypes import (
    APyCFixed,
    APyCFixedArray,
    APyCFloat,
    APyCFloatArray,
    APyFixed,
    APyFixedArray,
    APyFloat,
    APyFloatArray,
)


@pytest.mark.parametrize(
    ("array_type", "scalar_type", "format_args"),
    [
        (APyFixedArray, APyFixed, {"int_bits": 4, "frac_bits": 2}),
        (APyFixedArray, APyFixed, {"int_bits": 80, "frac_bits": 7}),
        (APyCFixedArray, APyCFixed, {"int_bits": 4, "frac_bits": 2}),
        (APyCFixedArray, APyCFixed, {"int_bits": 80, "frac_bits": 7}),
        (APyFloatArray, APyFloat, {"exp_bits": 8, "man_bits": 10, "bias": 91}),
        (APyCFloatArray, APyCFloat, {"exp_bits": 8, "man_bits": 10, "bias": 91}),
    ],
)
@pytest.mark.parametrize("value", [0, -3, (1 << 70) + 3, 1.3125, -0.0])
@pytest.mark.parametrize("index_kind", ["element", "row", "slice", "ellipsis", "mask"])
def test_set_item_python_number(
    array_type, scalar_type, format_args, value, index_kind
):
    check_set_item_python_number(
        array_type, scalar_type, format_args, value, index_kind
    )


def test_multilimb_strided_slice_and_assignment():
    np = pytest.importorskip("numpy")
    values = np.arange(120).reshape(3, 2, 4, 5)
    expected = values - 1j * values
    a = APyCFixedArray.from_complex(expected.tolist(), int_bits=136, frac_bits=3)
    key = (slice(None, None, -1), -1, Ellipsis, slice(None, None, -2))
    np.testing.assert_array_equal(a[key].to_numpy(), expected[key])
    a[key] = a[0, 0, :, :3]
    expected[key] = expected[0, 0, :, :3]
    np.testing.assert_array_equal(a.to_numpy(), expected)
    np.testing.assert_array_equal(
        a[:: 2**62, ::-1].to_numpy(), expected[:: 2**62, ::-1]
    )
    axes = (2, 0, 3, 1)
    np.testing.assert_array_equal(
        a.transpose(axes).to_numpy(), expected.transpose(axes)
    )


def check_set_item_python_number(
    array_type, scalar_type, format_args, value, index_kind
):
    array = array_type.from_float([[1, 2, 3], [4, 5, 6]], **format_args)
    expected = array.copy()
    scalar = scalar_type.from_float(value, spec=array)

    if index_kind == "element":
        key = (1, 2)
    elif index_kind == "row":
        key = 0
    elif index_kind == "slice":
        key = (slice(None), slice(None, None, 2))
    elif index_kind == "ellipsis":
        key = Ellipsis
    else:
        np = pytest.importorskip("numpy")
        key = np.array([[True, False, True], [False, True, False]])

    array[key] = value
    expected[key] = scalar
    assert array.is_identical(expected)


@pytest.mark.parametrize(
    ("array_type", "scalar_type", "format_args"),
    [
        (APyCFixedArray, APyCFixed, {"int_bits": 4, "frac_bits": 2}),
        (APyCFixedArray, APyCFixed, {"int_bits": 180, "frac_bits": 7}),
        (APyCFloatArray, APyCFloat, {"exp_bits": 8, "man_bits": 10, "bias": 91}),
    ],
)
@pytest.mark.parametrize(
    "value", [1.3125 - 2.625j, -11.75 + 9.125j, complex(-0.0, -0.0)]
)
@pytest.mark.parametrize("index_kind", ["element", "row", "slice", "ellipsis", "mask"])
def test_set_item_python_complex(
    array_type, scalar_type, format_args, value, index_kind
):
    check_set_item_python_number(
        array_type, scalar_type, format_args, value, index_kind
    )


@pytest.mark.parametrize(
    "array_type", [APyFixedArray, APyCFixedArray, APyFloatArray, APyCFloatArray]
)
@pytest.mark.parametrize("value", [[1, 2], "1"])
def test_set_item_rejects_python_non_real(array_type, value):
    array = array_type.from_float([0], 10, 10)
    with pytest.raises(TypeError):
        array[0] = value


@pytest.mark.parametrize("array_type", [APyFixedArray, APyFloatArray])
def test_set_item_real_array_rejects_python_complex(array_type):
    array = array_type.from_float([0], 10, 10)
    with pytest.raises(TypeError):
        array[0] = 1 + 2j


@pytest.mark.parametrize(
    ("APyArray", "APyScalar"),
    [
        (APyFixedArray, APyFixed),
        (APyCFixedArray, APyCFixed),
        (APyFloatArray, APyFloat),
        (APyCFloatArray, APyCFloat),
    ],
)
def test_raise_invalid_item(APyArray: type[APyCFixedArray], APyScalar: type[APyCFixed]):
    array = APyArray.from_float([[1, 2, 3], [4, 5, 6]], 10, 10)
    with pytest.raises(
        ValueError, match=r"APyC?(Fixed|Float)Array\.__setitem__: supported keys"
    ):
        array[1, 2.5] = APyScalar.from_float(3.0, 10, 10)


@pytest.mark.parametrize(
    ("APyArray", "APyScalar"),
    [
        (APyFixedArray, APyFixed),
        (APyCFixedArray, APyCFixed),
        (APyFloatArray, APyFloat),
        (APyCFloatArray, APyCFloat),
    ],
)
def test_raises_same_type(APyArray: type[APyCFixedArray], APyScalar: type[APyCFixed]):
    array = APyArray.from_float([[1, 2, 3], [4, 5, 6]], 10, 10)
    with pytest.raises(
        ValueError, match=r"APyC?(Fixed|Float)Array\.__setitem__: `val` has different"
    ):
        array[0] = APyScalar.from_float(0, 11, 10)

    with pytest.raises(
        ValueError, match=r"APyC?(Fixed|Float)Array\.__setitem__: `val` has different"
    ):
        array[0] = APyArray.from_float([0], 11, 10)


@pytest.mark.parametrize(
    ("APyArray", "APyScalar"),
    [
        (APyFixedArray, APyFixed),
        (APyCFixedArray, APyCFixed),
        (APyFloatArray, APyFloat),
        (APyCFloatArray, APyCFloat),
    ],
)
def test_set_item_integer(APyArray: type[APyCFixedArray], APyScalar: type[APyCFixed]):
    # ndim == 1
    array = APyArray.from_float([1, 2, 3, 4, 5, 6], 10, 10)

    array[0] = APyScalar.from_float(10, 10, 10)
    assert array.is_identical(APyArray.from_float([10, 2, 3, 4, 5, 6], 10, 10))
    array[5] = APyScalar.from_float(15, 10, 10)
    assert array.is_identical(APyArray.from_float([10, 2, 3, 4, 5, 15], 10, 10))
    array[3] = APyScalar.from_float(20, 10, 10)
    assert array.is_identical(APyArray.from_float([10, 2, 3, 20, 5, 15], 10, 10))

    with pytest.raises(IndexError, match=r"APyC?(Fixed|Float)Array\.__setitem__"):
        array[6] = APyScalar.from_float(15, 10, 10)

    # ndim == 2
    array = APyArray.from_float([[1, 2], [3, 4]], 10, 10)

    array[0] = APyScalar.from_float(10, 10, 10)
    assert array.is_identical(APyArray.from_float([[10, 10], [3, 4]], 10, 10))
    array[1] = APyScalar.from_float(12, 10, 10)
    assert array.is_identical(APyArray.from_float([[10, 10], [12, 12]], 10, 10))
    array[0] = APyArray.from_float([5, 6], 10, 10)
    assert array.is_identical(APyArray.from_float([[5, 6], [12, 12]], 10, 10))


@pytest.mark.parametrize(
    ("APyArray", "APyScalar"),
    [
        (APyFixedArray, APyFixed),
        (APyCFixedArray, APyCFixed),
        (APyFloatArray, APyFloat),
        (APyCFloatArray, APyCFloat),
    ],
)
def test_set_item_slice(APyArray: type[APyCFixedArray], APyScalar: type[APyCFixed]):
    # ndim == 1
    array = APyArray.from_float([1, 2, 3, 4, 5, 6], 10, 10)

    array[0:2] = APyScalar.from_float(-3, 10, 10)
    assert array.is_identical(APyArray.from_float([-3, -3, 3, 4, 5, 6], 10, 10))
    array[1:4] = APyScalar.from_float(-1, 10, 10)
    assert array.is_identical(APyArray.from_float([-3, -1, -1, -1, 5, 6], 10, 10))
    array[::-1] = APyArray.from_float([1, 2, 3, 4, 5, 6], 10, 10)
    assert array.is_identical(APyArray.from_float([6, 5, 4, 3, 2, 1], 10, 10))

    # ndim == 2
    array = APyArray.from_float([[1, 2], [3, 4], [5, 6], [7, 8]], 10, 10)

    array[1:3] = APyScalar.from_float(0, 10, 10)
    assert array.is_identical(
        APyArray.from_float([[1, 2], [0, 0], [0, 0], [7, 8]], 10, 10)
    )

    array[::-1] = APyArray.from_float([4, 4], 10, 10)
    assert array.is_identical(
        APyArray.from_float([[4, 4], [4, 4], [4, 4], [4, 4]], 10, 10)
    )


@pytest.mark.parametrize(
    ("APyArray", "APyScalar"),
    [
        (APyFixedArray, APyFixed),
        (APyCFixedArray, APyCFixed),
        (APyFloatArray, APyFloat),
        (APyCFloatArray, APyCFloat),
    ],
)
def test_set_item_single_ellipsis(
    APyArray: type[APyCFixedArray], APyScalar: type[APyCFixed]
):
    # ndim == 1
    array = APyArray.from_float([1, 2, 3, 4, 5, 6], 10, 10)

    array[...] = APyScalar.from_float(123, 10, 10)
    assert array.is_identical(
        APyArray.from_float([123, 123, 123, 123, 123, 123], 10, 10)
    )
    array[...] = APyArray.from_float([0, 1, 2, 3, 4, 5], 10, 10)
    assert array.is_identical(APyArray.from_float([0, 1, 2, 3, 4, 5], 10, 10))


@pytest.mark.parametrize(
    ("APyArray", "APyScalar"),
    [
        (APyFixedArray, APyFixed),
        (APyCFixedArray, APyCFixed),
        (APyFloatArray, APyFloat),
        (APyCFloatArray, APyCFloat),
    ],
)
def test_set_item_tuple(APyArray: type[APyCFixedArray], APyScalar: type[APyCFixed]):
    np = pytest.importorskip("numpy")
    np_array = np.array(range(3 * 4 * 5 * 6 * 7)).reshape((3, 4, 5, 6, 7))
    ap_array = APyArray.from_float(np_array, 25, 25)
    assert ap_array.shape == np_array.shape
    assert ap_array[...].is_identical(ap_array)

    ap_array[2, ..., 4] = APyScalar.from_float(10, 25, 25)
    np_array[2, ..., 4] = 10
    assert np.all(ap_array.to_numpy() == np_array)

    np_array[..., 1, 4, 3] = np.array(range(4))
    ap_array[..., 1, 4, 3] = APyArray.from_float(range(4), 25, 25)
    assert np.all(ap_array.to_numpy() == np_array)

    np_array[::-1, ..., 2, 1] = np.array(range(3 * 4 * 5)).reshape((3, 4, 5))
    ap_array[::-1, ..., 2, 1] = APyArray.from_float(
        np.array(range(3 * 4 * 5)).reshape((3, 4, 5)),
        25,
        25,
    )
    assert np.all(ap_array.to_numpy() == np_array)

    np_array[2, 1, 6:1:-2, 1:6:2] = np.array(range(2 * 3 * 7)).reshape((2, 3, 7))
    ap_array[2, 1, 6:1:-2, 1:6:2] = APyArray.from_float(
        np.array(range(2 * 3 * 7)).reshape((2, 3, 7)),
        25,
        25,
    )
    assert np.all(ap_array.to_numpy() == np_array)


@pytest.mark.parametrize(
    ("APyArray", "APyScalar"),
    [
        (APyFixedArray, APyFixed),
        (APyCFixedArray, APyCFixed),
    ],
)
def test_set_item_tuple_multi_limb(
    APyArray: type[APyCFixedArray], APyScalar: type[APyCFixed]
):
    np = pytest.importorskip("numpy")
    np_array = np.array(range(3 * 4 * 5 * 6 * 7)).reshape((3, 4, 5, 6, 7))
    ap_array = APyArray.from_float(np_array, 500, 25)
    assert ap_array.shape == np_array.shape
    assert ap_array[...].is_identical(ap_array)

    ap_array[2, ..., 4] = APyScalar.from_float(10, 500, 25)
    np_array[2, ..., 4] = 10
    assert np.all(ap_array.to_numpy() == np_array)

    np_array[..., 1, 4, 3] = np.array(range(4))
    ap_array[..., 1, 4, 3] = APyArray.from_float(range(4), 500, 25)
    assert np.all(ap_array.to_numpy() == np_array)

    np_array[::-1, ..., 2, 1] = np.array(range(3 * 4 * 5)).reshape((3, 4, 5))
    ap_array[::-1, ..., 2, 1] = APyArray.from_float(
        np.array(range(3 * 4 * 5)).reshape((3, 4, 5)),
        500,
        25,
    )
    assert np.all(ap_array.to_numpy() == np_array)

    np_array[2, 1, 6:1:-2, 1:6:2] = np.array(range(2 * 3 * 7)).reshape((2, 3, 7))
    ap_array[2, 1, 6:1:-2, 1:6:2] = APyArray.from_float(
        np.array(range(2 * 3 * 7)).reshape((2, 3, 7)),
        500,
        25,
    )
    assert np.all(ap_array.to_numpy() == np_array)


@pytest.mark.parametrize(
    ("APyArray", "APyScalar"),
    [
        (APyFixedArray, APyFixed),
        (APyCFixedArray, APyCFixed),
        (APyFloatArray, APyFloat),
        (APyCFloatArray, APyCFloat),
    ],
)
def test_set_item_not_broadcastable(
    APyArray: type[APyCFixedArray], APyScalar: type[APyCFixed]
):
    np = pytest.importorskip("numpy")
    np_array = np.array(range(3 * 4 * 5 * 6 * 7)).reshape((3, 4, 5, 6, 7))
    ap_array = APyArray.from_float(np_array, 25, 25)

    with pytest.raises(
        ValueError,
        match=r"APyC?(Fixed|Float)Array.__setitem__: `val` shape not broadcastable",
    ):
        ap_array[1, 2, 3, 4] = APyArray.from_float([1, 2], 25, 25)


@pytest.mark.parametrize(
    ("APyArray", "APyScalar"),
    [(APyFixedArray, APyFixed), (APyCFixedArray, APyCFixed)],
)
@pytest.mark.parametrize("int_bits", [20, 200])
@pytest.mark.parametrize("shape_ndim", [1, 2, 3, 4])
@pytest.mark.parametrize("slice_ndim", [1, 2, 3, 4])
def test_set_item_ndarray_scalar_fixed(
    APyArray: type[APyCFixedArray],
    APyScalar: type[APyCFixed],
    int_bits: int,
    shape_ndim: int,
    slice_ndim: int,
):
    seed = 1337
    np = pytest.importorskip("numpy")
    rng = np.random.default_rng(seed=seed)
    MAX_DIM = 3

    for shape in product(range(1, MAX_DIM + 1), repeat=shape_ndim):
        for slice_shape in product(range(1, MAX_DIM + 1), repeat=slice_ndim):
            apy = APyArray.from_float(range(prod(shape)), int_bits, 0).reshape(shape)
            ref = np.array(range(prod(shape))).reshape(shape)
            slice = np.array(rng.binomial(1, 0.6, slice_shape), dtype=bool)
            try:
                apy[slice] = APyScalar.from_float(-1, int_bits, 0)
            except IndexError:
                with pytest.raises(IndexError):
                    ref[slice] = -1
                continue

            ref[slice] = -1
            assert apy.ndim == ref.ndim
            assert apy.shape == ref.shape
            assert np.all(apy.to_numpy() == ref)


@pytest.mark.parametrize(
    ("APyArray", "APyScalar"),
    [(APyFloatArray, APyFloat), (APyCFloatArray, APyCFloat)],
)
@pytest.mark.parametrize("shape_ndim", [1, 2, 3, 4])
@pytest.mark.parametrize("slice_ndim", [1, 2, 3, 4])
def test_set_item_ndarray_scalar_float(
    APyArray: type[APyCFloatArray],
    APyScalar: type[APyCFloat],
    shape_ndim: int,
    slice_ndim: int,
):
    seed = 1337
    np = pytest.importorskip("numpy")
    rng = np.random.default_rng(seed=seed)
    MAX_DIM = 3

    for shape in product(range(1, MAX_DIM + 1), repeat=shape_ndim):
        for slice_shape in product(range(1, MAX_DIM + 1), repeat=slice_ndim):
            apy = APyArray.from_float(range(prod(shape)), 11, 52).reshape(shape)
            ref = np.array(range(prod(shape))).reshape(shape)
            slice = np.array(rng.binomial(1, 0.6, slice_shape), dtype=bool)
            try:
                apy[slice] = APyScalar.from_float(-1, 11, 52)
            except IndexError:
                with pytest.raises(IndexError):
                    ref[slice] = -1
                continue

            ref[slice] = -1
            assert apy.ndim == ref.ndim
            assert apy.shape == ref.shape
            assert np.all(apy.to_numpy() == ref)


@pytest.mark.parametrize("APyArray", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize("int_bits", [10, 100])
@pytest.mark.parametrize("shape_ndim", [1, 2, 3])
@pytest.mark.parametrize("slice_ndim", [1, 2, 3])
@pytest.mark.parametrize("val_ndim", [1, 2, 3])
def test_set_item_ndarray_array_fixed(
    APyArray: type[APyCFixedArray],
    int_bits: int,
    shape_ndim: int,
    slice_ndim: int,
    val_ndim: int,
):
    seed = 1337
    np = pytest.importorskip("numpy")
    rng = np.random.default_rng(seed=seed)
    MAX_DIM = 3

    for val_shape in product(range(1, MAX_DIM + 1), repeat=val_ndim):
        val_np = -1 * np.array(range(prod(val_shape))).reshape(val_shape)
        val_apy = APyArray.from_float(val_np, int_bits, 0).reshape(val_shape)
        for slice_shape in product(range(1, MAX_DIM + 1), repeat=slice_ndim):
            slice = np.array(rng.binomial(1, 0.5, slice_shape), dtype=bool)
            for shape in product(range(1, MAX_DIM + 1), repeat=shape_ndim):
                arr_np = np.array(range(prod(shape))).reshape(shape)
                arr_apy = APyArray.from_float(arr_np, int_bits, 0)

                try:
                    arr_apy[slice] = val_apy
                except ValueError:
                    with pytest.raises(ValueError):  # noqa: PT011
                        arr_np[slice] = val_np
                    continue
                except TypeError:
                    with pytest.raises(TypeError):
                        arr_np[slice] = val_np
                    continue
                except IndexError:
                    with pytest.raises(IndexError):
                        arr_np[slice] = val_np
                    continue

                arr_np[slice] = val_np
                assert arr_apy.ndim == arr_np.ndim
                assert arr_apy.shape == arr_np.shape
                assert np.all(arr_apy.to_numpy() == arr_np)


@pytest.mark.parametrize("APyArray", [APyFloatArray, APyCFloatArray])
@pytest.mark.parametrize("shape_ndim", [1, 2, 3])
@pytest.mark.parametrize("slice_ndim", [1, 2, 3])
@pytest.mark.parametrize("val_ndim", [1, 2, 3])
def test_set_item_ndarray_array_float(
    APyArray: type[APyCFixedArray],
    shape_ndim: int,
    slice_ndim: int,
    val_ndim: int,
):
    seed = 1337
    np = pytest.importorskip("numpy")
    rng = np.random.default_rng(seed=seed)
    MAX_DIM = 3

    for val_shape in product(range(1, MAX_DIM + 1), repeat=val_ndim):
        val_np = -1 * np.array(range(prod(val_shape))).reshape(val_shape)
        val_apy = APyArray.from_float(val_np, 30, 20).reshape(val_shape)
        for slice_shape in product(range(1, MAX_DIM + 1), repeat=slice_ndim):
            slice = np.array(rng.binomial(1, 0.5, slice_shape), dtype=bool)
            for shape in product(range(1, MAX_DIM + 1), repeat=shape_ndim):
                arr_np = np.array(range(prod(shape))).reshape(shape)
                arr_apy = APyArray.from_float(arr_np, 30, 20)

                try:
                    arr_apy[slice] = val_apy
                except ValueError:
                    with pytest.raises(ValueError):  # noqa: PT011
                        arr_np[slice] = val_np
                    continue
                except TypeError:
                    with pytest.raises(TypeError):
                        arr_np[slice] = val_np
                    continue
                except IndexError:
                    with pytest.raises(IndexError):
                        arr_np[slice] = val_np
                    continue

                arr_np[slice] = val_np
                assert arr_apy.ndim == arr_np.ndim
                assert arr_apy.shape == arr_np.shape
                assert np.all(arr_apy.to_numpy() == arr_np)


@pytest.mark.parametrize(
    ("APyArray", "APyScalar"),
    [
        (APyFixedArray, APyFixed),
        (APyFloatArray, APyFloat),
        (APyCFixedArray, APyCFixed),
        (APyCFloatArray, APyCFloat),
    ],
)
def test_set_item_ndarray_raises(
    APyArray: type[APyCFixedArray],
    APyScalar: type[APyCFixed],
):
    np = pytest.importorskip("numpy")
    wl_arg1 = 20
    wl_arg2 = 30
    array = APyArray.from_float([1, 2, 3], wl_arg1, wl_arg2)
    slice = np.array([True, True, True])

    msg_re = r"APyC?F[ixedloat]+Array\.__setitem__: `val` has different bit specifiers"
    with pytest.raises(ValueError, match=msg_re):
        array[slice] = APyScalar.from_float(0, wl_arg1 + 1, wl_arg2)

    msg_re = r"APyC?F[ixedloat]+Array\.__setitem__: `val` has different bit specifiers"
    with pytest.raises(ValueError, match=msg_re):
        array[slice] = APyArray.from_float([0], wl_arg1 + 1, wl_arg2)

    msg_re = r"APyC?F[ixedloat]+Array\.__setitem__: `val` has different bit specifiers"
    with pytest.raises(ValueError, match=msg_re):
        array[slice] = APyArray.from_float([0, 1, 2], wl_arg1 + 1, wl_arg2)

    msg_re = r"APyC?F[ixedloat]+Array\.__getitem__: boolean key ndim = 0"
    with pytest.raises(IndexError, match=msg_re):
        _ = array[np.array(None, dtype=bool)]

    msg_re = r"APyC?F[ixedloat]+Array\.__setitem__: boolean key ndim = 0"
    with pytest.raises(IndexError, match=msg_re):
        array[np.array(None, dtype=bool)] = APyArray.from_float([0], wl_arg1, wl_arg2)
