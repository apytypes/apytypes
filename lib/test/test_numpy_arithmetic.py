import operator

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

np = pytest.importorskip("numpy")


@pytest.mark.parametrize(
    ("cls", "real", "complex_"),
    [
        (APyFixed, APyFixedArray, APyCFixedArray),
        (APyCFixed, APyFixedArray, APyCFixedArray),
        (APyFixedArray, APyFixedArray, APyCFixedArray),
        (APyCFixedArray, APyFixedArray, APyCFixedArray),
        (APyFloat, APyFloatArray, APyCFloatArray),
        (APyCFloat, APyFloatArray, APyCFloatArray),
        (APyFloatArray, APyFloatArray, APyCFloatArray),
        (APyCFloatArray, APyFloatArray, APyCFloatArray),
    ],
)
@pytest.mark.parametrize(
    "dtype", ["int16", "float32", "float64", "complex64", "complex128"]
)
@pytest.mark.parametrize(
    "op", [operator.add, operator.sub, operator.mul, operator.truediv]
)
def test_numpy_promotion(cls, real, complex_, dtype, op):
    spec = (
        {"int_bits": 5, "frac_bits": 3}
        if real is APyFixedArray
        else {"exp_bits": 5, "man_bits": 3, "bias": 12}
    )
    x = 1.25 - 0.5j if cls in (APyCFixed, APyCFloat, complex_) else 1.25
    a = cls.from_float([[x], [-x]] if cls in (real, complex_) else x, **spec)
    values = [1.3, -2.7, 3.2]
    if np.issubdtype(dtype, np.complexfloating):
        values = [v + 0.7j for v in values]
    n = np.array(values, dtype=dtype)
    b = (complex_ if np.iscomplexobj(n) else real).from_array(n, spec=a)
    assert op(a, n).is_identical(op(a, b))
    assert op(n, a).is_identical(op(b, a))


def test_numpy_views_and_ufuncs():
    a = APyFloatArray.from_float([[1.25], [-2.5]], 5, 3, bias=12)
    n = np.arange(6.0).reshape(3, 2).T[::-1]
    n.flags.writeable = False
    b = APyFloatArray.from_array(n.copy(), spec=a)
    assert (a - n).is_identical(a - b)
    assert (n - a).is_identical(b - a)
    assert np.add(n, a).is_identical(b + a)
    assert np.divide(a, n).is_identical(a / b)


@pytest.mark.parametrize("dtype", ["bool", "float16"])
def test_numpy_small_dtypes(dtype):
    a = APyFixed.from_float(1.25, 5, 4)
    n = np.array([0, 0.3, -1.5], dtype=dtype)
    b = APyFixedArray.from_array(n.astype("float32"), spec=a)
    assert (a + n).is_identical(a + b)
    assert (n - a).is_identical(b - a)


def test_numpy_complex64_multilimb():
    a = APyFixed.from_float(1.25, 5, 70)
    n = np.array([0.3 - 1j, 0.5 + 2.5j], dtype="complex64")
    n.flags.writeable = False
    expected = APyCFixedArray.from_complex(n.tolist(), spec=a)
    assert (n * a).is_identical(expected * a)
    assert (a - n).is_identical(a - expected)


def test_numpy_promotion_errors():
    a = APyFloatArray.from_float([1, 2], 5, 3)
    with pytest.raises(ValueError, match="shape mismatch"):
        _ = np.ones(3) - a
    assert a.__add__(b"12") is NotImplemented
    assert a.__add__([1, 2]) is NotImplemented


def test_numpy_scalar_dispatch():
    a = APyFloat.from_float(1.25, 5, 3)
    for x in (np.float32(0.3), np.array(2), np.array(0.5 + 1j)):
        assert (a - x).is_identical(a - x.item())
        assert (x - a).is_identical(x.item() - a)


def test_numpy_fallback():
    a = APyFixedArray.from_float([1.25, -2.5], 5, 3)
    n = np.array([3.0, -2.5])
    np.testing.assert_array_equal(n == a, [False, True])
    np.testing.assert_array_equal(np.sin(a), np.sin(a.to_numpy()))
    assert n @ a == n @ a.to_numpy()
    assert np.add.reduce(a) == np.add.reduce(a.to_numpy())
    out = np.empty_like(n)
    assert np.add(n, a, out=out) is out
    np.testing.assert_array_equal(out, n + a.to_numpy())
    with pytest.raises(TypeError):
        np.add(n, a, out=a)
    with pytest.raises(TypeError):
        np.add.at(a, [0], 1)
