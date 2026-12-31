import pytest

from apytypes import (
    APyCFixed,
    APyCFixedArray,
    APyFixed,
    APyFixedArray,
    APyFixedCastContext,
    OverflowMode,
    QuantizationMode,
    get_fixed_overflow_mode,
)


@pytest.mark.parametrize("bits", [1, 3, 31, 32, 33, 63, 64, 65, 127, 128, 129])
@pytest.mark.parametrize("extra", [1, 130])
def test_error_cast_boundaries(bits, extra):
    limit = 1 << (bits - 1)
    target = {"bits": bits, "frac_bits": 0, "overflow": OverflowMode.ERROR}
    valid = APyFixedArray([-limit, limit - 1], bits=bits + extra, frac_bits=0)
    assert valid.cast(**target).is_identical(
        APyFixedArray([-limit, limit - 1], bits=bits, frac_bits=0)
    )
    for value in (-limit - 1, limit):
        x = APyFixed(value, bits=bits + extra, frac_bits=0)
        z = APyCFixed((0, value), bits=bits + extra, frac_bits=0)
        a = APyFixedArray([0, value], bits=bits + extra, frac_bits=0)
        c = APyCFixedArray([(0, 0), (0, value)], bits=bits + extra, frac_bits=0)
        for obj in (x, z, a, c):
            with pytest.raises(OverflowError):
                obj.cast(**target)


def test_error_cast_context_after_quantization():
    x = APyFixed.from_float(3.75, bits=5, frac_bits=2)
    previous = get_fixed_overflow_mode()
    with APyFixedCastContext(overflow=OverflowMode.ERROR):
        assert get_fixed_overflow_mode() is OverflowMode.ERROR
        assert x.cast(bits=3, frac_bits=0, quantization=QuantizationMode.TRN) == 3
        with APyFixedCastContext(quantization=QuantizationMode.RND_CONV):
            assert x.cast(bits=3, frac_bits=0, overflow=OverflowMode.WRAP) == -4
            with pytest.raises(OverflowError):
                x.cast(bits=3, frac_bits=0)
    assert get_fixed_overflow_mode() is previous


@pytest.mark.parametrize("bits", [8, 32, 64, 65, 128, 129])
def test_error_cast_rescaling(bits):
    a = APyFixedArray([0, 1], bits=bits, frac_bits=0)
    with APyFixedCastContext(overflow=OverflowMode.ERROR):
        assert a[0].cast(bits=bits, frac_bits=256) == 0
        with pytest.raises(OverflowError):
            a.cast(bits=bits, frac_bits=256)
        # Rounding up carries into the destination sign bit.
        x = APyFixed((1 << bits) - 1, bits=bits + 1, frac_bits=1)
        with pytest.raises(OverflowError):
            x.cast(bits=bits, frac_bits=0, quantization=QuantizationMode.RND)


@pytest.mark.parametrize("bits", [32, 64, 128])
@pytest.mark.parametrize("shift", [1, 64, 129])
def test_wrap_left_shift_preserves_jam(bits, shift):
    values = [0, 1, -1, 1 << (bits - 2), -(1 << (bits - 1))]
    mask = (1 << bits) - 1
    expected = [((value << shift) | 1) & mask for value in values]
    a = APyFixedArray(values, bits=bits, frac_bits=0)
    result = a.cast(
        bits=bits,
        frac_bits=shift,
        quantization=QuantizationMode.JAM,
        overflow=OverflowMode.WRAP,
    )
    assert result.to_bits() == expected


@pytest.mark.parametrize("dst_bits", [1, 8, 32, 64])
@pytest.mark.parametrize("shift", [1, 7, 31, 63, 64, 129])
@pytest.mark.parametrize("mode", [QuantizationMode.TRN, QuantizationMode.JAM])
def test_saturating_left_shift_at_source_cutoffs(dst_bits, shift, mode):
    limit = 1 << (dst_bits - 1)
    lo, hi = -(limit >> shift), (limit - 1) >> shift
    values = [lo - 1, lo, lo + 1, -1, 0, 1, hi - 1, hi, hi + 1]
    jam = int(mode == QuantizationMode.JAM)
    expected = [max(-limit, min(limit - 1, (v << shift) | jam)) for v in values]
    kwargs = {
        "bits": dst_bits,
        "frac_bits": shift,
        "quantization": mode,
        "overflow": OverflowMode.SAT,
    }
    a = APyFixedArray(values, bits=64, frac_bits=0)
    assert a.cast(**kwargs).is_identical(
        APyFixedArray(expected, bits=dst_bits, frac_bits=shift)
    )
    for v, saturated in zip(values, expected, strict=True):
        x = APyFixed(v, bits=64, frac_bits=0)
        assert x.cast(**kwargs).is_identical(
            APyFixed(saturated, bits=dst_bits, frac_bits=shift)
        )


@pytest.mark.parametrize(
    ("value", "src_int_bits", "src_frac_bits", "dst_frac_bits"),
    [(8, 10, 66, 2), (1000, 70, 0, 0), (8, 10, 54, 2)],
)
def test_wrap_cast_normalizes_stored_value(
    value, src_int_bits, src_frac_bits, dst_frac_bits
):
    x = APyFixed.from_float(value, int_bits=src_int_bits, frac_bits=src_frac_bits)
    a = APyFixedArray.from_float(
        [value, -value], int_bits=src_int_bits, frac_bits=src_frac_bits
    )
    y = x.cast(int_bits=4, frac_bits=dst_frac_bits, overflow=OverflowMode.WRAP)
    b = a.cast(int_bits=4, frac_bits=dst_frac_bits, overflow=OverflowMode.WRAP)

    assert y.to_bits() == 8 << dst_frac_bits
    assert float(y) == -8.0
    assert str(y) == "-8"
    assert y < 0
    assert y + APyFixed(1, int_bits=4, frac_bits=0) == -7
    assert b.is_identical(
        APyFixedArray.from_float([-8, -8], int_bits=4, frac_bits=dst_frac_bits)
    )
    assert b[0] + APyFixed(1, int_bits=4, frac_bits=0) == -7


@pytest.mark.parametrize("bits", [1, 8, 32, 63, 64, 127, 128, 129])
def test_saturation_after_rounding_carry(bits):
    # Rounding the largest positive value up needs one more bit than truncation.
    limit = 1 << (bits - 1)
    values = [4 * limit - 1, -4 * limit]
    a = APyFixedArray(values, bits=bits + 2, frac_bits=2)
    for extra in (0, 1):
        rounded = a.cast(
            bits=bits + extra,
            frac_bits=0,
            quantization=QuantizationMode.RND_CONV,
            overflow=OverflowMode.SAT,
        )
        expected = APyFixedArray(
            [limit - 1 + extra, -limit], bits=bits + extra, frac_bits=0
        )
        assert rounded.is_identical(expected)


@pytest.mark.parametrize(
    ("fixed_type", "array_type"),
    [(APyFixed, APyFixedArray), (APyCFixed, APyCFixedArray)],
)
@pytest.mark.parametrize("src_bits", [32, 64, 65, 128, 192])
@pytest.mark.parametrize("dst_bits", [1, 6, 32, 33, 64, 65, 96])
@pytest.mark.parametrize("shift", [-4, 0, 1, 4, 65])
@pytest.mark.parametrize(
    "overflow", [OverflowMode.WRAP, OverflowMode.SAT, OverflowMode.NUMERIC_STD]
)
def test_cast_overflow_matches_integer_arithmetic(
    fixed_type, array_type, src_bits, dst_bits, shift, overflow
):
    src_frac_bits = 4
    dst_frac_bits = src_frac_bits + shift
    src_limit = 1 << (src_bits - 1)
    dst_limit = 1 << (dst_bits - 1)
    threshold = 1 << max(0, dst_bits - 1 - shift)
    values = [
        0,
        1,
        -1,
        1000,
        -1000,
        src_limit - 1,
        -src_limit,
        src_limit // 2,
        -src_limit // 2,
    ]
    values += [
        value
        for value in [-threshold - 1, -threshold, threshold - 1, threshold]
        if -src_limit <= value < src_limit
    ]

    expected = []
    for value in values:
        scaled = value << shift if shift >= 0 else value >> -shift
        if overflow == OverflowMode.SAT:
            scaled = min(dst_limit - 1, max(-dst_limit, scaled))
        elif overflow == OverflowMode.NUMERIC_STD:
            scaled = (scaled & (dst_limit - 1)) | (dst_limit if scaled < 0 else 0)
        expected.append(scaled & ((1 << dst_bits) - 1))

    if fixed_type is APyCFixed:
        values = list(zip(values, reversed(values), strict=True))
        expected = list(zip(expected, reversed(expected), strict=True))

    for value, bits in zip(values, expected, strict=True):
        x = fixed_type(value, bits=src_bits, frac_bits=src_frac_bits)
        y = x.cast(
            bits=dst_bits,
            frac_bits=dst_frac_bits,
            quantization=QuantizationMode.TRN,
            overflow=overflow,
        )
        reference = fixed_type(bits, bits=dst_bits, frac_bits=dst_frac_bits)
        assert y.to_bits() == reference.to_bits()
        assert y.is_identical(reference)

    a = array_type(values, bits=src_bits, frac_bits=src_frac_bits)
    b = a.cast(
        bits=dst_bits,
        frac_bits=dst_frac_bits,
        quantization=QuantizationMode.TRN,
        overflow=overflow,
    )
    reference = array_type(expected, bits=dst_bits, frac_bits=dst_frac_bits)
    assert b.to_bits() == reference.to_bits()
    assert b.is_identical(reference)
