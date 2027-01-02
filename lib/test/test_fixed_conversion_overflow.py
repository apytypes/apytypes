import pytest

import apytypes as ap
from apytypes import OverflowMode


@pytest.mark.parametrize(
    "convert",
    [
        ap.APyFixed.from_float,
        ap.APyFixed.from_number,
        ap.APyCFixed.from_float,
        ap.APyCFixed.from_complex,
        ap.APyCFixed.from_number,
        ap.fx,
    ],
)
def test_conversion_after_rounding(convert):
    spec = ap.fx(0, 2, 2)
    assert convert(1.875, spec=spec) == -2
    for value, expected in [
        (1.875, 1.75),
        (-2.125, -2),
        (0.125, 0.25),
        (-0.125, -0.25),
    ]:
        assert convert(value, spec=spec, overflow_mode=OverflowMode.SAT) == expected
    assert convert(1.874, spec=spec, overflow_mode=OverflowMode.ERROR) == 1.75
    assert convert(-2.124, spec=spec, overflow_mode=OverflowMode.ERROR) == -2
    for value in (1.875, -2.125, 1 << 250, -(1 << 250), 1e300, -1e300):
        with pytest.raises(OverflowError):
            convert(value, spec=spec, overflow_mode=OverflowMode.ERROR)
    for value in (float("nan"), float("inf")):
        with pytest.raises(ValueError, match="Cannot convert"):
            convert(value, spec=spec, overflow_mode=OverflowMode.SAT)


@pytest.mark.parametrize("bits", [1, 7, 32, 63, 64, 65, 100, 128, 137])
@pytest.mark.parametrize("frac_bits", [-3, 0, 4, 150])
def test_integer_conversion_widths(bits, frac_bits):
    fmt = {"bits": bits, "frac_bits": frac_bits}
    bound = 1 << (bits - 1)
    for value in (0, 1, -1, 4, -4, 2**64 - 1, -(2**64), 2**300 + 9, -(2**300) - 9):
        if frac_bits < 0:
            mag = (abs(value) + (1 << (-frac_bits - 1))) >> -frac_bits
            scaled = -mag if value < 0 else mag
        else:
            scaled = value << frac_bits
        saturated = max(-bound, min(bound - 1, scaled))
        signed = (scaled & (bound - 1)) - (bound if scaled < 0 else 0)
        for mode, expected in (
            (OverflowMode.SAT, saturated),
            (OverflowMode.NUMERIC_STD, signed),
        ):
            assert ap.fx(value, **fmt, overflow_mode=mode).to_bits() == expected % (
                2 * bound
            )
            assert ap.fx([value], **fmt, overflow_mode=mode).to_bits() == [
                expected % (2 * bound)
            ]
        if scaled != saturated:
            with pytest.raises(OverflowError):
                ap.fx(value, **fmt, overflow_mode=OverflowMode.ERROR)
        else:
            assert ap.fx(
                value, **fmt, overflow_mode=OverflowMode.ERROR
            ).to_bits() == scaled % (2 * bound)


@pytest.mark.parametrize("cls", [ap.APyFixedArray, ap.APyCFixedArray])
@pytest.mark.parametrize(
    "dtype", ["float16", "float32", "float64", "int8", "int64", "uint64"]
)
def test_ndarray_overflow(cls, dtype):
    np = pytest.importorskip("numpy")
    if dtype.startswith("float"):
        values = [1.874, 1.875, -2.125, -0.125, np.finfo(dtype).max]
    else:
        info = np.iinfo(dtype)
        values = [0, 1, info.min, info.max, 2]
    data = np.array([values] * 5, dtype=dtype)
    for convert in (cls.from_array, cls.from_float):
        for mode in (OverflowMode.SAT, OverflowMode.NUMERIC_STD, OverflowMode.WRAP):
            actual = convert(data, 2, 2, overflow_mode=mode)
            expected = cls.from_float(data.tolist(), 2, 2, overflow_mode=mode)
            assert actual.is_identical(expected)
        with pytest.raises(OverflowError):
            convert(data, 2, 2, overflow_mode=OverflowMode.ERROR)


@pytest.mark.parametrize("cls", [ap.APyFixedArray, ap.APyCFixedArray])
@pytest.mark.parametrize(
    ("dtype", "bits", "frac_bits"),
    [
        ("float16", 1, 0),
        ("float16", 32, 24),
        ("float32", 20, 12),
        ("float32", 33, 149),
        ("float64", 64, 48),
        ("float64", 65, 64),
        ("float64", 100, 96),
        ("float64", 128, 1074),
        ("int16", 32, -2),
        ("int32", 20, -32),
        ("uint32", 32, -1),
        ("int64", 64, -64),
        ("uint64", 65, -1),
        ("int64", 100, 36),
        ("uint64", 128, 64),
    ],
)
def test_ndarray_blocks_and_tail(cls, dtype, bits, frac_bits):
    np = pytest.importorskip("numpy")
    if dtype.startswith("float"):
        info = np.finfo(dtype)
        half = 2.0 ** (-frac_bits - 1)
        bound = 2.0 ** (bits - frac_bits - 1)
        values = [0, -0.0, info.smallest_subnormal, half, bound, info.max, 1.5]
        values += [-v for v in values]
    else:
        info = np.iinfo(dtype)
        values = [0, 1, 2, 3, 6, info.min, info.min + 1, info.max]
    # Include full blocks, a partial block and a nontrivial real-to-complex stride.
    data = np.resize(np.array(values, dtype=dtype), 51).reshape(3, 17)
    for mode in OverflowMode:
        kwargs = {"bits": bits, "frac_bits": frac_bits, "overflow_mode": mode}
        try:
            expected = cls.from_float(data.tolist(), **kwargs)
        except OverflowError:
            with pytest.raises(OverflowError):
                cls.from_array(data, **kwargs)
        else:
            assert cls.from_array(data, **kwargs).is_identical(expected)


@pytest.mark.parametrize("dtype", ["complex64", "complex128"])
@pytest.mark.parametrize("bits", [20, 100])
def test_interleaved_ndarray_conversion(dtype, bits):
    np = pytest.importorskip("numpy")
    convert = ap.APyCFixedArray.from_complex
    data = np.resize(np.array([1.875 - 3j, 1 + 1.875j, -4 + 0.125j], dtype=dtype), 33)
    for mode in OverflowMode:
        kwargs = {"bits": bits, "frac_bits": bits - 4, "overflow_mode": mode}
        assert convert(data, **kwargs).is_identical(convert(data.tolist(), **kwargs))

    # A block may contain both errors. Report the first component in input order.
    for value, error in [
        (complex(8, np.nan), OverflowError),
        (complex(np.inf, 8), ValueError),
    ]:
        data[9] = value
        with pytest.raises(error):
            convert(
                data, bits=bits, frac_bits=bits - 4, overflow_mode=OverflowMode.ERROR
            )


def test_complex_components():
    values = [1.875 - 3j, 1 + 1.875j, -4 + 0.125j]
    expected = ap.fx([1.75 - 2j, 1 + 1.75j, -2 + 0.25j], 2, 2)
    for convert in (
        ap.APyCFixedArray.from_float,
        ap.APyCFixedArray.from_complex,
        ap.fx,
    ):
        assert convert(values, 2, 2, overflow_mode=OverflowMode.SAT).is_identical(
            expected
        )
        with pytest.raises(OverflowError):
            convert([1 + 1.875j], 2, 2, overflow_mode=OverflowMode.ERROR)
    np = pytest.importorskip("numpy")
    for dtype in (np.complex64, np.complex128):
        data = np.array(values, dtype=dtype)
        actual = ap.APyCFixedArray.from_array(
            data, 2, 2, overflow_mode=OverflowMode.SAT
        )
        assert actual.is_identical(expected)
        with pytest.raises(OverflowError):
            ap.APyCFixedArray.from_array(
                data[1:], 2, 2, overflow_mode=OverflowMode.ERROR
            )


def test_existing_apytypes_inputs():
    for value in (ap.fx(1.875, 90, 50), ap.fp(1.875, 5, 10)):
        for force_complex in (False, True):
            with pytest.raises(OverflowError):
                ap.fx(
                    value,
                    2,
                    2,
                    force_complex=force_complex,
                    overflow_mode=OverflowMode.ERROR,
                )
            assert (
                ap.fx(
                    [value],
                    2,
                    2,
                    force_complex=force_complex,
                    overflow_mode=OverflowMode.SAT,
                )[0]
                == 1.75
            )
    z = ap.fx(1 + 1.875j, 80, 60)
    assert (
        ap.APyCFixed.from_number(z, 2, 2, overflow_mode=OverflowMode.SAT) == 1 + 1.75j
    )
    with pytest.raises(OverflowError):
        ap.APyCFixedArray.from_complex([z], 2, 2, overflow_mode=OverflowMode.ERROR)


def test_decimal_conversion():
    convert = ap.APyFixed.from_str
    with pytest.raises(OverflowError):
        convert("1.875", 2, 2, overflow_mode=OverflowMode.ERROR)
    assert (
        convert("-2.12499999999999999999", 2, 2, overflow_mode=OverflowMode.ERROR) == -2
    )
    assert convert("1.875", 2, 2, overflow_mode=OverflowMode.SAT) == 1.75
    assert convert("6", 5, -2, overflow_mode=OverflowMode.ERROR) == 8
    assert convert("-6", 5, -2) == -8


def test_conversion_context():
    get = ap.get_fixed_conversion_overflow_mode
    set_mode = ap.set_fixed_conversion_overflow_mode
    assert get() == OverflowMode.WRAP
    ctx = ap.APyFixedConversionContext(OverflowMode.ERROR)
    try:
        set_mode(OverflowMode.SAT)
        assert ap.fx(3, 2, 2) == 1.75
        with ctx:
            assert get() == OverflowMode.ERROR
            assert ap.fx(3, 2, 2, overflow_mode=OverflowMode.WRAP) == -1
            assert ap.APyFixed(15, 2, 2) == -0.25
            assert ap.APyCFixedArray.from_bits([(15, 15)], 2, 2)[0] == -0.25 - 0.25j
            assert ap.fx(3, 4, 2).cast(2, 2) == -1
            with ap.APyFixedCastContext(
                overflow=OverflowMode.WRAP, quantization=ap.QuantizationMode.TRN
            ):
                assert ap.fx(0.125, 2, 2) == 0.25
                assert get() == OverflowMode.ERROR
            with ctx:
                set_mode(OverflowMode.WRAP)
            assert get() == OverflowMode.ERROR
        with pytest.raises(OverflowError), ctx:
            ap.fx([1, 2], 2, 2, overflow_mode=None)
        assert get() == OverflowMode.SAT
    finally:
        set_mode(OverflowMode.WRAP)
