import math
import operator
from itertools import permutations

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
    fn,
    fp,
    from_bits,
    fx,
)


@pytest.mark.parametrize("constructor", [fx, fp])
@pytest.mark.parametrize("values", [[1, 2, 3], [1j, 2, 3], [1, 2j, 3], [1, 2, 3j]])
def test_generator_conversion(constructor, values):
    expected = constructor(values, 4, 4)
    actual = constructor((value for value in values), 4, 4)
    assert actual.is_identical(expected)


def test_fx():
    assert fx(0.3, 4, 6).is_identical(APyFixed.from_float(0.3, 4, 6))

    assert fx([0.3, -0.4], 4, 6).is_identical(
        APyFixedArray.from_float([0.3, -0.4], 4, 6)
    )

    assert fx([0.3, -0.4j], 4, 6).is_identical(
        APyCFixedArray.from_float([0.3, -0.4j], 4, 6)
    )

    assert fx([0.3j, 0.4], 4, 6).is_identical(
        APyCFixedArray.from_float([0.3j, 0.4], 4, 6)
    )

    assert fx([0.3, -0.4j], 4, 6, force_complex=True).is_identical(
        APyCFixedArray.from_float([0.3, -0.4j], 4, 6)
    )

    assert fx([0.3j, 0.4], 4, 6, force_complex=True).is_identical(
        APyCFixedArray.from_float([0.3j, 0.4], 4, 6)
    )

    assert fx(0.3, 4, 6, force_complex=True).is_identical(
        APyCFixed.from_complex(0.3, 4, 6)
    )

    assert fx(0.3, 4, 6, force_complex=False).is_identical(
        APyFixed.from_float(0.3, 4, 6)
    )

    assert fx(0.3j, 4, 6).is_identical(APyCFixed.from_complex(0.3j, 4, 6))

    assert fx(0.3j, 4, 6, force_complex=False).is_identical(
        APyCFixed.from_complex(0.3j, 4, 6)
    )

    assert fx(0.3j, 4, 6, force_complex=True).is_identical(
        APyCFixed.from_complex(0.3j, 4, 6)
    )

    assert fx([0.3j, -0.4], 4, 6, force_complex=True).is_identical(
        APyCFixedArray.from_complex([0.3j, -0.4], 4, 6)
    )


def test_fx_spec():
    real_spec = APyFixed.from_float(0, int_bits=5, frac_bits=2)
    real_array_spec = APyFixedArray.from_float([0], int_bits=5, frac_bits=2)
    cplx_spec = APyCFixed.from_complex(0, int_bits=5, frac_bits=2)
    cplx_array_spec = APyCFixedArray.from_complex([0], int_bits=5, frac_bits=2)

    for spec in (real_spec, real_array_spec):
        assert fx(0.3, spec=spec).is_identical(
            APyFixed.from_float(0.3, int_bits=5, frac_bits=2)
        )
        assert fx([0.3, -0.4], spec=spec).is_identical(
            APyFixedArray.from_float([0.3, -0.4], int_bits=5, frac_bits=2)
        )
        assert fx(0.3j, spec=spec).is_identical(
            APyCFixed.from_complex(0.3j, int_bits=5, frac_bits=2)
        )

    for spec in (cplx_spec, cplx_array_spec):
        assert fx(0.3, spec=spec).is_identical(
            APyCFixed.from_complex(0.3, int_bits=5, frac_bits=2)
        )
        assert fx([0.3, -0.4], spec=spec).is_identical(
            APyCFixedArray.from_complex([0.3, -0.4], int_bits=5, frac_bits=2)
        )

    with pytest.raises(ValueError, match="spec cannot be used with other specifiers"):
        fx(0.3, int_bits=5, frac_bits=2, spec=real_spec)

    with pytest.raises(ValueError, match="spec cannot be used with other specifiers"):
        fx(0.3, force_complex=True, spec=real_spec)


def test_fp():
    assert fp(0.3, 4, 6).is_identical(APyFloat.from_float(0.3, 4, 6))

    assert fp(0.3, 4, 6, force_complex=True).is_identical(
        APyCFloat.from_complex(0.3, 4, 6)
    )

    assert fp(0.3, 4, 6, force_complex=False).is_identical(
        APyFloat.from_float(0.3, 4, 6)
    )

    assert fp(0.3j, 4, 6, force_complex=False).is_identical(
        APyCFloat.from_complex(0.3j, 4, 6)
    )

    assert fp(0.3j, 4, 6, force_complex=True).is_identical(
        APyCFloat.from_complex(0.3j, 4, 6)
    )

    assert fp([0.3, -0.4], 4, 6).is_identical(
        APyFloatArray.from_float([0.3, -0.4], 4, 6)
    )

    assert fp([0.3, -0.4j], 4, 6).is_identical(
        APyCFloatArray.from_float([0.3, -0.4j], 4, 6)
    )

    assert fp([0.3j, -0.4j], 4, 6).is_identical(
        APyCFloatArray.from_float([0.3j, -0.4j], 4, 6)
    )

    assert fp([0.3j, -0.4], 4, 6, force_complex=True).is_identical(
        APyCFloatArray.from_complex([0.3j, -0.4], 4, 6)
    )


def test_fp_spec():
    real_spec = APyFloat.from_float(0, exp_bits=5, man_bits=3)
    real_array_spec = APyFloatArray.from_float([0], exp_bits=5, man_bits=3)
    cplx_spec = APyCFloat.from_complex(0, exp_bits=5, man_bits=3)
    cplx_array_spec = APyCFloatArray.from_complex([0], exp_bits=5, man_bits=3)

    for spec in (real_spec, real_array_spec):
        assert fp(0.3, spec=spec).is_identical(
            APyFloat.from_float(0.3, exp_bits=5, man_bits=3)
        )
        assert fp([0.3, -0.4], spec=spec).is_identical(
            APyFloatArray.from_float([0.3, -0.4], exp_bits=5, man_bits=3)
        )
        assert fp(0.3j, spec=spec).is_identical(
            APyCFloat.from_complex(0.3j, exp_bits=5, man_bits=3)
        )

    for spec in (cplx_spec, cplx_array_spec):
        assert fp(0.3, spec=spec).is_identical(
            APyCFloat.from_complex(0.3, exp_bits=5, man_bits=3)
        )
        assert fp([0.3, -0.4], spec=spec).is_identical(
            APyCFloatArray.from_complex([0.3, -0.4], exp_bits=5, man_bits=3)
        )

    with pytest.raises(ValueError, match="spec cannot be used with other specifiers"):
        fp(0.3, exp_bits=5, man_bits=3, spec=real_spec)

    with pytest.raises(ValueError, match="spec cannot be used with other specifiers"):
        fp(0.3, force_complex=True, spec=real_spec)


def test_fx_numpy():
    np = pytest.importorskip("numpy")
    a_real = np.array([[0.1, 0.2], [0.3, 0.4]])
    assert fx(a_real, 0, 9).is_identical(APyFixedArray.from_array(a_real, 0, 9))
    assert fx(a_real[0, 0], 0, 9).is_identical(APyFixed.from_float(a_real[0, 0], 0, 9))
    assert fx(a_real[0, 0], 0, 9, force_complex=True).is_identical(
        APyCFixed.from_float(a_real[0, 0], 0, 9)
    )

    a_cplx = np.array([[0.1 + 0.2j, 2j], [-1, -0.25j]])
    assert fx(a_cplx, 0, 9).is_identical(APyCFixedArray.from_complex(a_cplx, 0, 9))
    assert fx(a_cplx[0, 0], 0, 9).is_identical(
        APyCFixed.from_complex(a_cplx[0, 0], 0, 9)
    )
    assert fx(a_cplx[1, 0], 0, 9).is_identical(APyCFixed.from_float(a_cplx[1, 0], 0, 9))
    assert fx(a_cplx[1, 0], 0, 9, force_complex=True).is_identical(
        APyCFixed.from_complex(a_cplx[1, 0], 0, 9)
    )


# Integers that are exact as floats: ties for the negative `frac_bits` below, negative
# values, and values that need more than one limb.
EXACT_INTEGERS = [0, 1, -1, 2, 3, -3, 5, -6, 7, 12, -20, 2**31 - 1, -(2**32) - 2**8]
EXACT_INTEGERS += [2**53 - 1, -(2**53) + 1, 3 * 2**62, 5 * 2**70, -(2**53 - 1) * 2**75]
FX_ARGS = [
    {"int_bits": 9, "frac_bits": -1},
    {"int_bits": 20, "frac_bits": -3},
    {"int_bits": 12, "frac_bits": 4},
    {"bits": 8, "int_bits": 9},
    {"bits": 64, "frac_bits": 0},
    {"bits": 70, "frac_bits": -2},
    {"bits": 140, "frac_bits": -63},
    {"int_bits": 200, "frac_bits": -71},
]


@pytest.mark.parametrize("kwargs", FX_ARGS)
@pytest.mark.parametrize("value", EXACT_INTEGERS)
def test_fx_rounds_integers_like_floats(value, kwargs):
    assert float(value) == value
    for force_complex in (False, True):
        assert fx(value, force_complex=force_complex, **kwargs).is_identical(
            fx(float(value), force_complex=force_complex, **kwargs)
        )
    for fixed in (APyFixed, APyCFixed):
        assert fixed.from_float(value, **kwargs).is_identical(
            fixed.from_float(float(value), **kwargs)
        )


@pytest.mark.parametrize("kwargs", FX_ARGS)
def test_fx_rounds_integer_arrays_like_float_arrays(kwargs):
    floats = [float(value) for value in EXACT_INTEGERS]
    for force_complex in (False, True):
        assert fx(EXACT_INTEGERS, force_complex=force_complex, **kwargs).is_identical(
            fx(floats, force_complex=force_complex, **kwargs)
        )
    for fixed_array in (APyFixedArray, APyCFixedArray):
        assert fixed_array.from_float(EXACT_INTEGERS, **kwargs).is_identical(
            fixed_array.from_float(floats, **kwargs)
        )

    np = pytest.importorskip("numpy")
    ints = np.array([v for v in EXACT_INTEGERS if -(2**63) <= v < 2**63], dtype="int64")
    for fixed_array in (APyFixedArray, APyCFixedArray):
        assert fixed_array.from_array(ints, **kwargs).is_identical(
            fixed_array.from_array(ints.astype("float64"), **kwargs)
        )


def test_fp_numpy():
    np = pytest.importorskip("numpy")
    a = np.array([[0.1, 0.2], [0.3, 0.4]])
    assert fp(a, 3, 9).is_identical(APyFloatArray.from_array(a, 3, 9))
    assert fp(a[0, 0], 3, 9).is_identical(APyFloat.from_float(a[0, 0], 3, 9))
    assert fp(a[0, 0], 3, 9, force_complex=True).is_identical(
        APyCFloat.from_float(a[0, 0], 3, 9)
    )

    a_cplx = np.array([[0.1 + 0.2j, 2j], [-1, -0.25j]])
    assert fp(a_cplx, 3, 9).is_identical(APyCFloatArray.from_complex(a_cplx, 3, 9))
    assert fp(a_cplx[0, 0], 3, 9).is_identical(
        APyCFloat.from_complex(a_cplx[0, 0], 3, 9)
    )
    assert fp(a_cplx[1, 0], 3, 9).is_identical(
        APyCFloat.from_float(a_cplx[1, 0].real, 3, 9)
    )
    assert fp(a_cplx[1, 0], 3, 9, force_complex=True).is_identical(
        APyCFloat.from_complex(a_cplx[1, 0], 3, 9)
    )


def test_fn():
    a = APyFixed(30, 4, 6)
    assert fn(math.sqrt, a).is_identical(APyFixed(44, bits=10, int_bits=4))

    b = APyFloat(0, 3, 30, 4, 6)
    assert fn(math.sqrt, b).is_identical(APyFloat(0, 5, 14, 4, 6))

    with pytest.warns(UserWarning, match="Mix of APyFixed"):
        assert fn(math.atan2, a, b).is_identical(APyFixed(88, 4, 6))

    with pytest.warns(UserWarning, match="Mix of APyFloat"):
        assert fn(math.atan2, b, a).is_identical(APyFloat(0, 4, 35, 4, 6))


@pytest.mark.parametrize("value", [1, 256])
def test_fn_mixed_bias(value):
    a = fp(value, 4, 3, bias=5)
    b = fp(0, 4, 3, bias=10)
    expected = a + b
    assert fn(operator.add, a, b).is_identical(expected)
    assert fn(operator.add, b, a).is_identical(expected)


def test_fn_mixed_exponent_widths():
    pytest.importorskip("numpy")
    args = (fp([1], 4, 5, bias=5), fp(2, 5, 3), fp([3], 6, 4, bias=33))
    # At exponent width 6 the three biases are 23, 31 and 33.
    expected = fp([6], 6, 5, bias=29)
    for order in permutations(args):
        assert fn(lambda x, y, z: x + y + z, *order).is_identical(expected)


def test_fn_bias_overflow():
    a = fp(0, 2, 2, bias=31)
    b = fp(0, 30, 2)
    with pytest.raises(OverflowError, match="exponent bias overflow"):
        fn(operator.add, a, b)


def test_fn_numpy():
    np = pytest.importorskip("numpy")
    a = APyFixedArray([[1, 2], [3, 4]], 2, 8)
    assert fn(np.sqrt, a).is_identical(
        APyFixedArray([[16, 23], [28, 32]], bits=10, int_bits=2)
    )

    a = APyFloatArray([[0, 1], [1, 0]], [[1, 2], [3, 4]], [[1, 2], [3, 4]], 3, 4)
    assert fn(np.sin, a).is_identical(
        APyFloatArray(
            [[0, 1], [1, 0]],
            [[1, 2], [2, 2]],
            [[1, 1], [14, 3]],
            exp_bits=3,
            man_bits=4,
            bias=3,
        )
    )


def test_fn_warnings():
    np = pytest.importorskip("numpy")
    a = APyFixedArray([3], 3, 6)
    b = APyFloatArray([1], [2], [4], 3, 6)

    with pytest.warns(UserWarning, match="Mix of APyFixed"):
        fn(np.hypot, a, b)

    with pytest.warns(UserWarning, match="Mix of APyFloat"):
        fn(np.hypot, b, a)


def test_from_bits():
    with pytest.raises(
        ValueError, match="from_bits: could not determine data type from bit-specifiers"
    ):
        from_bits(1)

    with pytest.raises(
        ValueError, match="from_bits: could not determine data type from bit-specifiers"
    ):
        from_bits(1, exp_bits=2, man_bits=3, bits=2)

    assert from_bits(0b1_01111_10, exp_bits=5, man_bits=2, bias=6).is_identical(
        APyFloat.from_bits(0b1_01111_10, exp_bits=5, man_bits=2, bias=6)
    )

    assert from_bits(13, int_bits=3, frac_bits=1).is_identical(
        APyFixed(13, int_bits=3, frac_bits=1)
    )

    assert from_bits([0, 1, 2, 3], int_bits=3, frac_bits=0).is_identical(
        APyFixedArray([0, 1, 2, 3], int_bits=3, frac_bits=0)
    )

    assert from_bits([60, 61, 80, 82], exp_bits=5, man_bits=2).is_identical(
        APyFloatArray.from_bits([60, 61, 80, 82], exp_bits=5, man_bits=2)
    )

    assert from_bits(13, exp_bits=5, man_bits=3, force_complex=True).is_identical(
        APyCFloat.from_bits((13, 0), exp_bits=5, man_bits=3)
    )
    assert from_bits(
        13, exp_bits=5, man_bits=3, bias=6, force_complex=True
    ).is_identical(APyCFloat.from_bits((13, 0), exp_bits=5, man_bits=3, bias=6))

    for bit_patterns in ((13,), (13, 42)):
        assert from_bits(
            bit_patterns, exp_bits=5, man_bits=3, bias=6, force_complex=True
        ).is_identical(APyCFloat.from_bits(bit_patterns, 5, 3, 6))

    for bit_patterns, message in (
        ((), "tuple initializer with zero elements"),
        ((1.5,), "tuple initializer with non-integer element"),
        ((1, 2.5), "tuple initializer with non-integer element"),
        ((1, 2, 3), "tuple initializer with more than two elements"),
    ):
        with pytest.raises(ValueError, match=message) as expected:
            APyCFloat.from_bits(bit_patterns, 5, 3)
        with pytest.raises(ValueError, match=message) as actual:
            from_bits(bit_patterns, exp_bits=5, man_bits=3, force_complex=True)
        assert str(actual.value) == str(expected.value)

    assert from_bits([1, 2], int_bits=10, frac_bits=0, force_complex=True).is_identical(
        APyCFixedArray.from_bits([1, 2], int_bits=10, frac_bits=0)
    )

    assert from_bits(
        [[108, 112], [120, 4224]], exp_bits=8, man_bits=4, force_complex=True
    ).is_identical(APyCFloatArray.from_bits([[108, 112], [120, 4224]], 8, 4))


def test_from_bits_spec():
    fixed_spec = APyFixed.from_float(0, int_bits=5, frac_bits=2)
    fixed_array_spec = APyFixedArray.from_float([0], int_bits=5, frac_bits=2)
    cfixed_spec = APyCFixed.from_complex(0, int_bits=5, frac_bits=2)
    cfixed_array_spec = APyCFixedArray.from_complex([0], int_bits=5, frac_bits=2)
    float_spec = APyFloat.from_float(0, exp_bits=5, man_bits=3)
    float_array_spec = APyFloatArray.from_float([0], exp_bits=5, man_bits=3)
    cfloat_spec = APyCFloat.from_complex(0, exp_bits=5, man_bits=3, bias=6)
    cfloat_array_spec = APyCFloatArray.from_complex([0], exp_bits=5, man_bits=3, bias=6)

    for spec in (fixed_spec, fixed_array_spec):
        assert from_bits(13, spec=spec).is_identical(
            APyFixed(13, int_bits=5, frac_bits=2)
        )
        assert from_bits([13, 14], spec=spec).is_identical(
            APyFixedArray([13, 14], int_bits=5, frac_bits=2)
        )

    for spec in (cfixed_spec, cfixed_array_spec):
        assert from_bits(13, spec=spec).is_identical(
            APyCFixed(13, int_bits=5, frac_bits=2)
        )
        assert from_bits([13, 14], spec=spec).is_identical(
            APyCFixedArray([13, 14], int_bits=5, frac_bits=2)
        )

    for spec in (float_spec, float_array_spec):
        assert from_bits(0b1_01111_010, spec=spec).is_identical(
            APyFloat.from_bits(0b1_01111_010, exp_bits=5, man_bits=3)
        )
        assert from_bits([60, 61], spec=spec).is_identical(
            APyFloatArray.from_bits([60, 61], exp_bits=5, man_bits=3)
        )

    for spec in (cfloat_spec, cfloat_array_spec):
        assert from_bits(13, spec=spec).is_identical(
            APyCFloat.from_bits((13, 0), exp_bits=5, man_bits=3, bias=6)
        )
        assert from_bits((13, 42), spec=spec).is_identical(
            APyCFloat.from_bits((13, 42), exp_bits=5, man_bits=3, bias=6)
        )
        assert from_bits([60, 61], spec=spec).is_identical(
            APyCFloatArray.from_bits([60, 61], exp_bits=5, man_bits=3, bias=6)
        )

    with pytest.raises(ValueError, match="spec cannot be used with other specifiers"):
        from_bits(13, int_bits=5, frac_bits=2, spec=fixed_spec)

    with pytest.raises(ValueError, match="spec cannot be used with other specifiers"):
        from_bits(13, force_complex=True, spec=fixed_spec)
