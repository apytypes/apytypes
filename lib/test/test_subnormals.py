import pickle

import pytest

import apytypes as ap

# Binary16, but without gradual underflow.
FTZ = {"exp_bits": 5, "man_bits": 10, "subnormals": False}
MIN = 2.0**-14
BELOW_ONE = 1 - 2.0**-11


@pytest.mark.parametrize(
    ("cls", "value"),
    [
        (ap.APyFloat, 1.0),
        (ap.APyCFloat, 1.0),
        (ap.APyFloatArray, [1.0]),
        (ap.APyCFloatArray, [1.0]),
    ],
)
def test_default_subnormals_matches_explicit_true(cls, value):
    # Checking the property alone missed a noncanonical true on Intel LLVM.
    expected = cls.from_float(value, 5, 10, subnormals=True)
    assert cls.from_float(value, 5, 10).is_identical(expected)
    assert cls.from_float(value, 5, 10, subnormals=None).is_identical(expected)
    assert cls.from_float(value, spec=expected).is_identical(expected)


@pytest.mark.parametrize(
    ("cls", "data"),
    [
        (ap.APyFloat, ((True, 0, 1),)),
        (ap.APyCFloat, ([(True, 0, 1), (False, 0, 0)],)),
        (ap.APyFloatArray, ([1], [(True, 0, 1)])),
        (ap.APyCFloatArray, ([1], [(True, 0, 1), (False, 0, 0)])),
    ],
)
def test_legacy_pickle_state(cls, data):
    # Before the subnormals option, all formats supported gradual underflow.
    state = ((5, 10, 15), *data)
    restored = cls.__new__(cls)
    restored.__setstate__(state)
    assert restored.subnormals
    assert restored.__getstate__() == state
    assert restored.cast(subnormals=False).__getstate__()[0] == (5, 10, 15, False)


@pytest.mark.parametrize("sign", [1, -1])
def test_flush_before_rounding(sign):
    # This midpoint rounds UP to the first normal under ties-to-even.
    tiny = sign * MIN * BELOW_ONE
    assert ap.fp(tiny, 5, 10) == sign * MIN
    x = ap.fp(sign * MIN, **FTZ)
    zero = ap.fp(sign * 0.0, **FTZ)
    for result in (
        ap.fp(tiny, **FTZ),
        ap.fp(tiny, 8, 23).cast(**FTZ),
        ap.APyFloat.from_number(ap.fx(tiny, int_bits=2, frac_bits=30), **FTZ),
        x * BELOW_ONE,
        x / 2,
        x * 1.5 - x,
        x**3,
    ):
        assert result.is_identical(zero)
    assert x.is_normal
    assert (x * 1).is_identical(x)


@pytest.mark.parametrize("bits", [0, 3, 10, 31, 52, 61])
def test_arithmetic_paths(bits):
    x = ap.APyFloat(1, 1, 0, 5, bits, subnormals=False)
    y = ap.APyFloat(0, 1, 1, 5, bits, subnormals=False) if bits else -x
    a = ap.APyFloatArray.from_float([x, -x], spec=x)
    for mode in [
        ap.QuantizationMode.TIES_EVEN,
        ap.QuantizationMode.TRN_AWAY,
        ap.QuantizationMode.STOCH_WEIGHTED,
    ]:
        with ap.APyFloatQuantizationContext(mode):
            for result in [x * 0.5, x / 2, (a * 0.5)[0], (a / 2)[0]]:
                assert result.is_zero
                assert result.sign
                assert not result.subnormals
            if bits:
                assert (x + y).is_zero
                assert (a - y)[1].is_zero
                assert (a[1] - y).sign


def test_raw_fields_and_navigation():
    zero = ap.APyFloat.zero(**FTZ)
    normal = ap.fp(MIN, **FTZ)
    assert zero.next_up().is_identical(normal)
    assert zero.next_down().is_identical(-normal)
    assert normal.next_down().is_identical(zero)
    assert (-normal).next_up().is_identical(-zero)
    assert ap.APyFloat(1, 0, 7, **FTZ).is_identical(-zero)
    assert ap.from_bits(0x8001, **FTZ).to_bits() == 0x8000
    assert ap.APyCFloat.from_bits((1, 0x8001), **FTZ).to_bits() == (0, 0x8000)
    assert (~ap.APyFloat.inf(**FTZ)).is_identical(-zero)
    assert ap.APyFloat.nan(**FTZ).is_nan
    assert ap.fullrange(-normal, normal).to_bits() == [0x8400, 0x8000, 0]


@pytest.mark.parametrize("cls", [ap.APyFloatArray, ap.APyCFloatArray])
@pytest.mark.parametrize("use_numpy", [False, True], ids=["list", "numpy"])
def test_array_formats(cls, use_numpy):
    source = [MIN, -MIN / 2]
    bits = [1, 0x8001]
    if use_numpy:
        np = pytest.importorskip("numpy")
        source = np.array(source)
        bits = np.array(bits, dtype=np.uint16)

    a = cls.from_float(source, **FTZ)
    assert a.real.to_bits() == [0x400, 0x8000]
    assert a[1].real.is_zero
    assert not a[1].subnormals
    assert not a.imag.subnormals
    a[0] = MIN / 2
    assert a[0].real.is_zero
    raw = cls.from_bits(bits, **FTZ)
    if cls is ap.APyCFloatArray:
        assert raw.shape == (1,)
        assert raw[0].to_bits() == (0, 0x8000)
    else:
        assert raw.to_bits() == [0, 0x8000]
    assert not cls.identity(2, **FTZ).subnormals
    assert not cls.eye(2, **FTZ).subnormals
    for value in (
        a,
        a[0],
        a[:],
        a.sum(),
        a.prod(),
        a.cumsum(),
        a + 1j,
        ap.zeros_like(a),
        ap.full_like(a, MIN / 2),
        ap.ones(2, spec=a),
    ):
        assert not value.subnormals
        assert "subnormals=False" in repr(value)
        assert pickle.loads(pickle.dumps(value)).is_identical(value)
        assert not value.is_identical(value.cast(subnormals=True))
        assert not value.cast(man_bits=8).subnormals
    with pytest.raises(ValueError, match="spec"):
        cls.from_float([1], spec=a, subnormals=True)


def test_promotion_and_cast():
    x = ap.fp(MIN, **FTZ)
    y = ap.fp(0.5, 5, 10)
    assert (x * y).is_subnormal
    assert (y * x).subnormals
    assert not (x * 0.5).subnormals
    assert (x * y).cast(subnormals=False).is_zero
    assert (x * y).cast(spec=x).is_zero
    assert x.cast(spec=y).subnormals
    assert ap.fp(1.0, 5, 10, bias=7).cast(subnormals=False).bias == 7
    a = ap.fp([[MIN], [-MIN]], **FTZ)
    b = ap.fp([0.5, 1], **FTZ)
    assert (a * b).to_bits() == [[0, 0x400], [0x8000, 0x8400]]
    assert (a * b.cast(subnormals=True)).subnormals


@pytest.mark.parametrize("mode", list(ap.ComplexDivisionMode))
def test_complex_components(mode):
    z = ap.fp(complex(MIN, -1), **FTZ)
    a = ap.fp([z], spec=z)
    expected = ap.fp(complex(0, -0.5), **FTZ)
    with ap.APyCFloatDivisionContext(mode):
        assert (z / 2).is_identical(expected)
        assert (a / 2)[0].is_identical(expected)
    assert (z * 0.5).is_identical(expected)
    assert (a * 0.5)[0].is_identical(expected)


def test_numpy_inputs():
    np = pytest.importorskip("numpy")
    for dtype in (np.float16, np.float32, np.float64):
        a = ap.fp(np.array([MIN, -MIN / 2], dtype=dtype), **FTZ)
        assert a.to_bits() == [0x400, 0x8000]
    signs = np.array([[0, 1], [1, 0]])
    exps = np.array([[1, 0], [0, 1]])
    mans = np.ones_like(signs)
    z = ap.APyCFloatArray(signs, exps, mans, **FTZ)
    assert z.real.to_bits() == [0x401, 0x8000]
    assert z.imag.to_bits() == [0x8000, 0x401]
    bits = np.array([[0x401, 0x8001], [0x8001, 0x401]])
    assert ap.APyCFloatArray.from_bits(bits, **FTZ).is_identical(z)


@pytest.mark.parametrize("cls", [ap.APyFloatArray, ap.APyCFloatArray])
@pytest.mark.parametrize("bits", [0, 3, 15, 29, 31, 32, 52, 61])
def test_array_underflow_blocks(cls, bits):
    # Include full SIMD blocks, a tail, and cancellation between adjacent normals.
    fmt = dict(FTZ, man_bits=bits)
    values = [MIN, -MIN, 2 * MIN, -2 * MIN, 1.0, -0.0] * 6 + [-MIN]
    a = cls.from_float(values, **fmt)
    b = cls.from_float([0.5] * len(values), **fmt)
    c = cls.from_float([MIN * (1 + 2.0 ** -min(bits, 10))] * len(values), **fmt)
    for mode in (
        ap.QuantizationMode.TIES_EVEN,
        ap.QuantizationMode.TRN_AWAY,
        ap.QuantizationMode.JAM,
    ):
        with ap.APyFloatQuantizationContext(mode):
            for result, expected in (
                (a * b, [x * y for x, y in zip(a, b, strict=True)]),
                (a - c, [x - y for x, y in zip(a, c, strict=True)]),
                (a * 0.5, [x * 0.5 for x in a]),
            ):
                assert not result.subnormals
                assert result.to_bits() == [x.to_bits() for x in expected]
    assert not (a * 2).subnormals
    assert (a * ap.fp(0.5, 5, bits)).subnormals


@pytest.mark.parametrize("cls", [ap.APyFloatArray, ap.APyCFloatArray])
def test_array_flush_before_rounding(cls):
    tiny = MIN * BELOW_ONE
    values = [tiny, -tiny, MIN, -MIN] * 9 + [-tiny]
    source = cls.from_float(values, 8, 23)
    expected = [0, 0x8000, 0x400, 0x8400] * 9 + [0x8000]
    assert source.cast(**FTZ).real.to_bits() == expected
    a = cls.from_float([MIN, -MIN] * 17, **FTZ)
    assert (a * BELOW_ONE).real.to_bits() == [0, 0x8000] * 17
    np = pytest.importorskip("numpy")
    assert cls.from_float(np.asarray(values), **FTZ).real.to_bits() == expected


@pytest.mark.parametrize("cls", [ap.APyFloatArray, ap.APyCFloatArray])
@pytest.mark.parametrize("dtype", ["float16", "float32", "float64"])
def test_numpy_underflow_blocks(cls, dtype):
    np = pytest.importorskip("numpy")
    values = np.array([MIN, -MIN / 2, -0.0, MIN / 2, -MIN] * 7, dtype=dtype)
    actual = cls.from_float(values, **FTZ)
    assert actual.real.to_bits() == [0x400, 0x8000, 0x8000, 0, 0x8400] * 7
    raw = np.array([0x400, 0x8200, 0x8000, 0x200, 0x8400] * 7, dtype=np.uint16)
    if cls is ap.APyCFloatArray:
        raw = np.column_stack((raw, np.zeros_like(raw)))
    assert cls.from_bits(raw, **FTZ).is_identical(actual)
    assert actual.cast(subnormals=True).cast(subnormals=False).is_identical(actual)


@pytest.mark.parametrize("cls", [ap.APyFloatArray, ap.APyCFloatArray])
def test_accumulator_boundaries(cls):
    a = cls.from_float([MIN, MIN], **FTZ)
    b = cls.from_float([0.5, 0.5], **FTZ)
    # Separate products underflow. A fused pair has a normal exact sum.
    assert (a @ b).real.is_zero
    with ap.APyFloatAccumulatorContext(5, 10, dot_size="full"):
        assert (a @ b).real.is_identical(ap.fp(MIN, **FTZ))
    with ap.APyFloatAccumulatorContext(5, 10, subnormals=True):
        assert (a @ b).real.is_identical(ap.fp(MIN, 5, 10))
    with ap.APyFloatAccumulatorContext(5, 10, subnormals=False):
        result = a.cast(subnormals=True) @ b
        assert result.real.is_zero
        assert not result.subnormals
