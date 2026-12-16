from fractions import Fraction

import pytest

from apytypes import (
    APyCFixed,
    APyCFixedArray,
    APyFixed,
    APyFixedArray,
    APyFloat,
    QuantizationMode,
    get_fixed_quantization_seed,
    set_fixed_quantization_seed,
)


@pytest.mark.parametrize("shift", [65, 128, 129])
def test_weighted_cast_beyond_stored_limbs(shift):
    # Discarded bits beyond the stored word are copies of its sign bit.
    values = [-(1 << 31), (1 << 31) - 1, -1, 0, 1]
    short = APyFixedArray(values, bits=32, frac_bits=0)
    wide = APyFixedArray(values, bits=192, frac_bits=0)
    mode = QuantizationMode.STOCH_WEIGHTED
    previous_seed = get_fixed_quantization_seed()
    try:
        set_fixed_quantization_seed(17)
        expected = wide.cast(bits=8, frac_bits=-shift, quantization=mode)
        set_fixed_quantization_seed(17)
        result = short.cast(bits=8, frac_bits=-shift, quantization=mode)
    finally:
        set_fixed_quantization_seed(previous_seed)
    assert result.is_identical(expected)


@pytest.mark.parametrize("bits", [32, 64, 128])
def test_unbiased_jam_into_source_sign_bit(bits):
    a = APyFixedArray([1, 0, -1], bits=bits, int_bits=1)
    result = a.cast(int_bits=2, frac_bits=0, quantization=QuantizationMode.JAM_UNBIASED)
    assert result.is_identical(APyFixedArray([1, 0, -1], int_bits=2, frac_bits=0))


@pytest.mark.parametrize("bits", [1, 32, 64, 65, 128, 129])
@pytest.mark.parametrize(
    ("mode", "half"),
    [
        (QuantizationMode.RND, 0),
        (QuantizationMode.RND_ZERO, 0),
        (QuantizationMode.RND_INF, -1),
        (QuantizationMode.RND_MIN_INF, -1),
        (QuantizationMode.RND_CONV, 0),
        (QuantizationMode.RND_CONV_ODD, -1),
    ],
)
def test_rounding_at_sign_extension(bits, mode, half):
    # When all bits are discarded, only the minimum value is a tie (-0.5).
    limit = 1 << (bits - 1)
    a = APyFixedArray([-limit, 1 - limit, limit - 1], bits=bits, frac_bits=bits)
    assert a.cast(bits=2, frac_bits=0, quantization=mode).is_identical(
        APyFixedArray([half, 0, 0], bits=2, frac_bits=0)
    )
    assert a.cast(bits=2, frac_bits=-1, quantization=mode).is_identical(
        APyFixedArray([0, 0, 0], bits=2, frac_bits=-1)
    )


@pytest.mark.parametrize("bits", [32, 64, 128])
@pytest.mark.parametrize("shift", [1, 7, 31, 32, 33, 63, 64, 65, 127, 128, 129])
def test_round_to_even_near_halfway(bits, shift):
    step = 1 << shift
    limit = 1 << (bits - 1)
    values = [-limit, limit - 1]
    # Also exercise a rounding carry from the low limb into the high limb.
    for lower in [*range(-4, 4), (1 << 32) - 1, (1 << 64) - 1]:
        halfway = lower * step + step // 2
        values.extend(
            v for v in (halfway - 1, halfway, halfway + 1) if -limit <= v < limit
        )
    expected = [round(Fraction(v, step)) for v in values]
    a = APyFixedArray(values, bits=bits, frac_bits=shift)
    result = a.cast(bits=bits, frac_bits=0, quantization=QuantizationMode.RND_CONV)
    assert result.is_identical(APyFixedArray(expected, bits=bits, frac_bits=0))
    for value, rounded in zip(values, expected, strict=True):
        x = APyFixed(value, bits=bits, frac_bits=shift)
        result = x.cast(bits=bits, frac_bits=0, quantization=QuantizationMode.RND_CONV)
        assert result.is_identical(APyFixed(rounded, bits=bits, frac_bits=0))


@pytest.mark.parametrize("bits", [16, 64, 128, 192])
def test_complex_batch_cast_preserves_stochastic_draw_order(bits):
    values = [(i, -i - 1) for i in range(32)]
    a = APyCFixedArray(values, bits=bits, frac_bits=4)
    mode = QuantizationMode.STOCH_WEIGHTED
    previous_seed = get_fixed_quantization_seed()
    try:
        set_fixed_quantization_seed(17)
        expected = [
            APyCFixed(v, bits=bits, frac_bits=4).cast(4, 0, mode).to_bits()
            for v in values
        ]
        set_fixed_quantization_seed(17)
        assert a.cast(4, 0, mode).to_bits() == expected
    finally:
        set_fixed_quantization_seed(previous_seed)


def test_large_positive_integer_rounds_to_positive_binary64_bits():
    """
    The `from_float` methods uses `RND_CONV` for correct rounding. This was likely the
    original observation point for the bugs tested in this file. The original issue (GH:
    #1043) was removed by its creator from the Github issue tracker. See GH: #1045 for
    the original PR that first proposed a fix.
    """
    value = APyFloat.from_float((1 << 63) - 1, exp_bits=11, man_bits=52)
    assert value.to_bits() == 0x43E0000000000000


@pytest.mark.parametrize("bits", [10, 32, 63, 64, 65, 127, 128, 129])
@pytest.mark.parametrize(
    "mode",
    [
        "RND",  # TIES_POS
        "RND_ZERO",  # TIES_ZERO
        "RND_INF",  # TIES_AWAY
        "RND_MIN_INF",  # TIES_NEG
        "RND_CONV",  # TIES_EVEN
        "RND_CONV_ODD",  # TIES_ODD
    ],
)
def test_simple_cast_increasing_int_bits(bits: int, mode: str):
    x1 = APyFixed.from_float(0.75, bits=bits, int_bits=1)
    x2 = APyFixedArray.from_float([0.75, -0.75], bits=bits, int_bits=1)
    y1 = x1.cast(int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode))
    y2 = x2.cast(int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode))
    assert y1.to_fraction() == Fraction(1)
    assert y2[0].to_fraction() == Fraction(1)
    assert y2[1].to_fraction() == Fraction(-1)


@pytest.mark.parametrize("bits", [10, 32, 63, 64, 65, 127, 128, 129])
@pytest.mark.parametrize("mode", ["TRN"])  # TO_NEG
def test_simple_cast_increasing_int_bits_trn(bits: int, mode: str):
    x1 = APyFixed.from_float(0.75, bits=bits, int_bits=1)
    x2 = APyFixedArray.from_float([0.75, -0.75], bits=bits, int_bits=1)
    y1 = x1.cast(int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode))
    y2 = x2.cast(int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode))
    assert y1.to_fraction() == Fraction(0)
    assert y2[0].to_fraction() == Fraction(0)
    assert y2[1].to_fraction() == Fraction(-1)


@pytest.mark.parametrize("bits", [10, 32, 63, 64, 65, 127, 128, 129])
@pytest.mark.parametrize("mode", ["TRN_INF"])  # TO_POS
def test_simple_cast_increasing_int_bits_trn_inf(bits: int, mode: str):
    x1 = APyFixed.from_float(0.75, bits=bits, int_bits=1)
    x2 = APyFixedArray.from_float([0.75, -0.75], bits=bits, int_bits=1)
    y1 = x1.cast(int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode))
    y2 = x2.cast(int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode))
    assert y1.to_fraction() == Fraction(1)
    assert y2[0].to_fraction() == Fraction(1)
    assert y2[1].to_fraction() == Fraction(0)


@pytest.mark.parametrize("bits", [10, 32, 63, 64, 65, 127, 128, 129])
@pytest.mark.parametrize("mode", ["TRN_ZERO", "TRN_MAG"])  # TO_ZERO
def test_simple_cast_increasing_int_bits_trn_zero(bits: int, mode: str):
    x1 = APyFixed.from_float(0.75, bits=bits, int_bits=1)
    x2 = APyFixedArray.from_float([0.75, -0.75], bits=bits, int_bits=1)
    y1 = x1.cast(int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode))
    y2 = x2.cast(int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode))
    assert y1.to_fraction() == Fraction(0)
    assert y2[0].to_fraction() == Fraction(0)
    assert y2[1].to_fraction() == Fraction(0)


@pytest.mark.parametrize("bits", [10, 32, 63, 64, 65, 127, 128, 129])
@pytest.mark.parametrize("mode", ["TRN_AWAY"])  # TO_AWAY
def test_simple_cast_increasing_int_bits_trn_away(bits: int, mode: str):
    x1 = APyFixed.from_float(0.75, bits=bits, int_bits=1)
    x2 = APyFixedArray.from_float([0.75, -0.75], bits=bits, int_bits=1)
    y1 = x1.cast(int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode))
    y2 = x2.cast(int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode))
    assert y1.to_fraction() == Fraction(1)
    assert y2[0].to_fraction() == Fraction(1)
    assert y2[1].to_fraction() == Fraction(-1)


@pytest.mark.parametrize("bits", [10, 32, 63, 64, 65, 127, 128, 129])
@pytest.mark.parametrize("mode", ["STOCH_EQUAL", "STOCH_WEIGHTED"])  # TO_AWAY
def test_simple_cast_increasing_int_bits_stochastic(bits: int, mode: str):
    x1 = APyFixed.from_float(0.75, bits=bits, int_bits=1)
    x2 = APyFixedArray.from_float([0.75, -0.75], bits=bits, int_bits=1)
    for _ in range(100):
        # Chance to trigger bug per trial     : 0.5
        # Chance to trigger bug in 100 trials : 1.0 - 7.8e-31
        y1 = x1.cast(
            int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode)
        )
        y2 = x2.cast(
            int_bits=2, frac_bits=0, quantization=getattr(QuantizationMode, mode)
        )
        assert y1.to_fraction() in (Fraction(1), Fraction(0))
        assert y2[0].to_fraction() in (Fraction(1), Fraction(0))
        assert y2[1].to_fraction() in (Fraction(-1), Fraction(0))
