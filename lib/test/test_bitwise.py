import operator

import pytest

from apytypes import (
    APyCFixed,
    APyCFixedArray,
    APyCFloatArray,
    APyFixed,
    APyFixedArray,
    APyFixedCastContext,
    APyFloatArray,
    APyFloatQuantizationContext,
    QuantizationMode,
)


@pytest.fixture(params=[operator.and_, operator.or_, operator.xor])
def op(request):
    return request.param


@pytest.mark.parametrize(
    ("lhs_spec", "rhs_spec"),
    [
        ((4, 0), (4, 0)),
        ((3, 1), (6, 0)),
        ((-2, 6), (7, -3)),
        ((32, 1), (2, 32)),
        ((65, 3), (3, 130)),
    ],
)
def test_fixed_extension(op, lhs_spec, rhs_spec):
    int_bits = max(lhs_spec[0], rhs_spec[0])
    frac_bits = max(lhs_spec[1], rhs_spec[1])

    def expected(x, y):
        return op(x << (frac_bits - lhs_spec[1]), y << (frac_bits - rhs_spec[1]))

    for cls, x, y, bits in [
        (APyFixed, -3, 5, expected(-3, 5)),
        (APyCFixed, (-3, 6), (5, -2), (expected(-3, 5), expected(6, -2))),
    ]:
        lhs, rhs = cls(x, *lhs_spec), cls(y, *rhs_spec)
        ref = cls(bits, int_bits, frac_bits)
        # Extension must not use a quantizer that jams the low bit.
        with APyFixedCastContext(quantization=QuantizationMode.JAM):
            assert op(lhs, rhs).is_identical(ref)
            assert op(rhs, lhs).is_identical(ref)


@pytest.mark.parametrize("cls", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize("width", [5, 65, 132])
def test_fixed_array_bitwise(op, cls, width):
    if cls is APyCFixedArray:
        lhs = cls.from_complex([[-2 + 1j], [1 - 1j]], int_bits=width, frac_bits=0)
        rhs = cls.from_complex([0.5j, -1.25 - 1j, 1.75], int_bits=2, frac_bits=width)
    else:
        lhs = cls.from_float([[-2], [1]], int_bits=width, frac_bits=0)
        rhs = cls.from_float([0.5, -1.25, 1.75], int_bits=2, frac_bits=width)
    check_broadcast(op, lhs, rhs)
    zeros = cls.zeros(lhs.shape, spec=lhs)
    assert op(lhs, ~lhs).is_identical(zeros if op is operator.and_ else ~zeros)


@pytest.mark.parametrize("cls", [APyFloatArray, APyCFloatArray])
def test_float_array_bitwise(op, cls):
    a = [0x80, 0x75]
    b = [0x21, 0xB4, 0x01]
    if cls is APyCFloatArray:
        a = [(x, x ^ 0x72) for x in a]
        b = [(x, x ^ 0x93) for x in b]
    lhs = cls.from_bits([[x] for x in a], exp_bits=3, man_bits=4, bias=2)
    rhs = cls.from_bits(b, exp_bits=4, man_bits=3)
    check_broadcast(op, lhs, rhs)
    check_broadcast(op, lhs, cls.from_bits(b, exp_bits=3, man_bits=4, bias=2))


@pytest.mark.parametrize("cls", [APyFloatArray, APyCFloatArray])
@pytest.mark.parametrize("bias", [3, 5])
def test_float_subnormal_extension(op, cls, bias):
    # Widen the mantissa by one bit. With bias 5 the smallest normal
    # exponent also becomes subnormal in the common format (bias 4).
    bits = [1, 5, 0x0D, 0x41]
    masks = [0xFF, 0, 0xA5, 0x5A]
    if cls is APyCFloatArray:
        bits = [(x, x ^ 0x40) for x in bits]
        masks = [(x, x ^ 0xFF) for x in masks]
    a = cls.from_bits(bits, exp_bits=3, man_bits=3, bias=bias)
    b = cls.from_bits(masks, exp_bits=3, man_bits=4)
    common_bias = (bias + 3) // 2
    expected = op(a.cast(3, 4, common_bias), b.cast(3, 4, common_bias))
    assert op(a, b).is_identical(expected)
    for i in range(len(bits)):
        assert op(a[i], b[i]).is_identical(expected[i])


def test_float_bitwise_uses_current_quantization():
    # Rebiasing to 4 halves both subnormal significands before the OR.
    a = APyCFloatArray.from_bits([(1, 3), (3, 1)], 3, 3, bias=5)
    zeros = APyCFloatArray.from_bits([(0, 0)], 3, 3, bias=3)
    for mode, expected in [
        (QuantizationMode.TO_NEG, [(0, 1), (1, 0)]),
        (QuantizationMode.TO_POS, [(1, 2), (2, 1)]),
    ]:
        with APyFloatQuantizationContext(mode):
            assert (a | zeros).to_bits() == expected
            assert (zeros | a).to_bits() == expected
            assert (a[0] | zeros[0]).to_bits() == expected[0]


@pytest.mark.parametrize(
    "mode", [QuantizationMode.STOCH_EQUAL, QuantizationMode.STOCH_WEIGHTED]
)
def test_bitwise_broadcast_rounding_order(mode):
    repeated = APyCFloatArray.from_bits([(1, 3), (3, 1)], 3, 3, bias=5).reshape((2, 1))
    zeros = APyCFloatArray.from_bits([(0, 0)] * 8, 3, 3, bias=3)
    with APyFloatQuantizationContext(mode, seed=42):
        left, right = repeated | zeros, zeros | repeated
    with APyFloatQuantizationContext(mode, seed=42):
        full = repeated.broadcast_to((2, 8))
        assert left.is_identical(full | zeros)
        assert right.is_identical(zeros | full)


def check_broadcast(op, lhs, rhs):
    actual = op(lhs, rhs)
    assert actual.shape == (2, 3)
    assert op(rhs, lhs).is_identical(actual)
    for row in range(2):
        scalar = lhs[row, 0]
        assert op(scalar, rhs).is_identical(actual[row])
        assert op(rhs, scalar).is_identical(actual[row])
        for col in range(3):
            assert actual[row, col].is_identical(op(scalar, rhs[col]))
    with pytest.raises(ValueError, match="shape mismatch"):
        op(lhs.reshape((2,)), rhs)


def test_cfloat_array_invert():
    bits = [(0x00, 0x80), (0x70, 0xFF), (0x01, 0x74)]
    a = APyCFloatArray.from_bits(bits, exp_bits=3, man_bits=4, bias=2)
    expected = [(x ^ 0xFF, y ^ 0xFF) for x, y in bits]
    assert (~a).to_bits() == expected
    assert (~~a).is_identical(a)
