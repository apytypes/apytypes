import pytest

from apytypes import APyCFloatArray, APyFixed, APyFloat, APyFloatArray


@pytest.mark.float_array
def test_constructor_raises():
    with pytest.raises(ValueError, match=r"APyFloatArray\.__init__: shape mismatch"):
        _ = APyFloatArray([1], [5, 2], [4], 10, 10)
    with pytest.raises(TypeError, match=r"APyFloatArray\.__init__: unexpected type"):
        _ = APyFloatArray([1, 2], [5, 2], [4, "str"], 10, 10)
    with pytest.raises(TypeError, match=r"APyFloatArray\.__init__: unexpected type"):
        _ = APyFloatArray(["foo"], [5], [4], 10, 10)
    with pytest.raises(TypeError, match=r"APyFloatArray\.__init__: unexpected type"):
        _ = APyFloatArray([1], ["foo"], [4], 10, 10)
    with pytest.raises(TypeError, match=r"APyFloatArray\.__init__: unexpected type"):
        _ = APyFloatArray([1], [5], ["foo"], 10, 10)
    with pytest.raises(
        TypeError, match=r"APyFloatArray\.__init__: unexpected type when traversing"
    ):
        _ = APyFloatArray([1.0], [4], [4], 10, 10)
    with pytest.raises(
        TypeError, match=r"APyFloatArray\.__init__: unexpected type when traversing"
    ):
        _ = APyFloatArray([True], [range], [4], 10, 10)
    with pytest.raises(
        TypeError, match=r"APyFloatArray\.__init__: unexpected type when traversing"
    ):
        _ = APyFloatArray([True], [4], [APyFloatArray], 10, 10)
    with pytest.raises(
        ValueError,
        match=r"APyFloatArray\.__init__: exponent bits must be between 1 and 30 but 300 was given",
    ):
        _ = APyFloatArray([0], [0], [0], 300, 5)
    with pytest.raises(
        ValueError,
        match=r"APyFloatArray\.__init__: exponent bits must be between 1 and 30 but -300 was given",
    ):
        _ = APyFloatArray([0], [0], [0], -300, 5)
    # Too many mantissa bits
    with pytest.raises(
        ValueError,
        match=r"APyFloatArray.__init__: mantissa bits must be a non-negative integer less or equal to .. but 300 was given",
    ):
        _ = APyFloatArray([0], [0], [0], 5, 300)
    with pytest.raises(
        ValueError,
        match=r"APyFloatArray.__init__: mantissa bits must be a non-negative integer less or equal to .. but -300 was given",
    ):
        _ = APyFloatArray([0], [0], [0], 5, -300)


@pytest.mark.float_array
def test_explicit_constructor():
    arr = APyFloatArray([1], [2], [3], 4, 5)
    assert len(arr) == 1
    assert arr.shape == (1,)
    assert arr.exp_bits == 4
    assert arr.man_bits == 5
    assert arr.bias == 7  # Default when using 4 exponent bits

    arr2d = APyFloatArray(
        [[False, 1], [0, True]], [[2, 3], [2, 3]], [[4, 5], [4, 5]], 6, 7
    )
    assert len(arr2d) == 2
    assert arr2d.shape == (2, 2)
    assert arr2d.exp_bits == 6
    assert arr2d.man_bits == 7
    assert arr2d.bias == 31  # Default for 6 bits


@pytest.mark.float_array
def test_explicit_constructor_numpy_array():
    np = pytest.importorskip("numpy")
    arr = APyFloatArray(np.array([1]), np.array([2]), np.array([3]), 4, 5)
    assert len(arr) == 1
    assert arr.shape == (1,)
    assert arr.exp_bits == 4
    assert arr.man_bits == 5
    assert arr.bias == 7  # Default when using 4 exponent bits

    arr2d = APyFloatArray(
        np.array([[False, True], [False, True]]),
        np.array([[2, 3], [2, 3]]),
        np.array([[4, 5], [4, 5]]),
        exp_bits=6,
        man_bits=7,
    )
    assert len(arr2d) == 2
    assert arr2d.shape == (2, 2)
    assert arr2d.exp_bits == 6
    assert arr2d.man_bits == 7
    assert arr2d.bias == 31  # Default for 6 bits

    arr2d = APyFloatArray(
        np.array([[0, 1], [0, 1]]),
        np.array([[2, 3], [2, 3]]),
        np.array([[4, 5], [4, 5]]),
        exp_bits=6,
        man_bits=7,
    )
    assert len(arr2d) == 2
    assert arr2d.shape == (2, 2)
    assert arr2d.exp_bits == 6
    assert arr2d.man_bits == 7
    assert arr2d.bias == 31  # Default for 6 bits


@pytest.mark.float_array
def test_from_float():
    a = APyFloatArray.from_float([1.0, 1.25, 1.5], exp_bits=5, man_bits=2)
    assert a.is_identical(APyFloatArray([0, 0, 0], [15, 15, 15], [0, 1, 2], 5, 2))

    # (2 x 3 matrix) initialized from floating-point values.
    b = APyFloatArray.from_float(
        [
            [1.0, 2.0, 3.0],
            [-4.0, -5.0, -6.0],
        ],
        exp_bits=5,
        man_bits=2,
    )

    assert b.is_identical(
        APyFloatArray(
            [[0, 0, 0], [1, 1, 1]],
            [[15, 16, 16], [17, 17, 17]],
            [[0, 0, 2], [0, 1, 2]],
            5,
            2,
        )
    )


@pytest.mark.float_array
def test_from_float_one_shot_iterables():
    rows = [[1.0, -0.0], [1 << 70, APyFixed(3, bits=4, int_bits=3)]]
    actual = APyFloatArray.from_float((iter(row) for row in rows), 8, 3, bias=100)
    assert actual.is_identical(APyFloatArray.from_float(rows, 8, 3, bias=100))
    empty = APyFloatArray.from_float((iter(()) for _ in range(2)), 5, 2)
    assert empty.shape == (2, 0)


@pytest.mark.parametrize("rows", [[[1], []], [[], [1]], [1, [1]], [[1], 1]])
def test_from_float_ragged_iterator(rows):
    with pytest.raises(ValueError, match="inhomogeneous sequence shape"):
        APyFloatArray.from_float(iter(rows), 5, 2)


def test_from_float_preserves_binary64_fields():
    np = pytest.importorskip("numpy")
    bits = [0x8000000000000000, 1, 0x7FF0000000000000, 0xFFF8000000000042]
    values = np.array(bits, dtype=np.uint64).view(np.float64)
    for source in (values, values.tolist()):
        assert APyFloatArray.from_float(source, 11, 52).to_bits() == bits


def test_from_array_binary32_fields():
    np = pytest.importorskip("numpy")
    bits = [0x80000000, 1, 0x7FFFFF, 0x800000, 0x7F7FFFFF, 0x7F800000, 0xFFC00042]
    values = np.array(bits, dtype=np.uint32).view(np.float32)
    # NaN payloads are interpreted after widening to binary64. The widened
    # payload does not fit in 23 bits, so retain the sign and use payload 1.
    expected = [*bits[:-1], 0xFF800001]
    assert APyFloatArray.from_array(values, 8, 23).to_bits() == expected
    assert APyFloatArray.from_float(values, 8, 23).to_bits() == expected


@pytest.mark.parametrize("dtype", ["float32", "float64"])
@pytest.mark.parametrize("spec", [(3, 0, 3), (3, 2, 4), (8, 23, 127), (12, 51, 1024)])
def test_from_array_matches_scalar_rounding(dtype, spec):
    np = pytest.importorskip("numpy")
    # Even and odd ties, a carry to infinity, and the subnormal boundary.
    values = np.array(
        [
            [-0.0, 2.0**-1074, 0.015625, 0.109375, 0.125],
            [1.125, -1.375, 1.5, 1.875, 1.0 + 2.0**-52],
            [7.5, -12.0, float("inf"), float("-inf"), float("nan")],
        ],
        dtype=dtype,
    )
    expected = [
        [APyFloat.from_float(x, *spec).to_bits() for x in row]
        for row in values.tolist()
    ]
    assert APyFloatArray.from_array(values, *spec).to_bits() == expected


@pytest.mark.float_array
def test_from_float_sequence_of_apyfixed():
    vals = [
        APyFixed(3, int_bits=2, frac_bits=1),
        APyFixed(7, int_bits=3, frac_bits=2),
    ]

    arr = APyFloatArray.from_float(vals, exp_bits=6, man_bits=8)

    assert arr.shape == (2,)
    assert arr.is_identical(
        APyFloatArray.from_float([1.5, 1.75], exp_bits=6, man_bits=8)
    )


@pytest.mark.parametrize(
    "dt",
    [
        "int64",
        "int32",
        "int16",
        "int8",
        "uint64",
        "uint32",
        "uint16",
        "uint8",
        "float64",
        "float32",
    ],
)
def test_numpy_creation(dt):
    np = pytest.importorskip("numpy")
    anp = np.array([[1, 2, 3, 4]], dtype=dt)

    a = APyFloatArray.from_float(anp, 4, 2)

    assert np.all(a.to_numpy() == anp.astype(np.float64))


@pytest.mark.parametrize(
    "dt",
    [
        "int64",
        "int32",
        "int16",
        "int8",
        "uint64",
        "uint32",
        "uint16",
        "uint8",
        "float64",
        "float32",
    ],
)
def test_numpy_array_creation(dt):
    np = pytest.importorskip("numpy")
    anp = np.array([[1, 2, 3, 4]], dtype=dt)

    a = APyFloatArray.from_array(anp, 4, 2)

    assert np.all(a.to_numpy() == anp.astype(np.float64))


def test_special_value_numpy_from_double():
    np = pytest.importorskip("numpy")
    a = np.asarray([[1e-323, float("inf")], [float("nan"), 0.0]])
    payload = int(a.view(np.uint64)[1, 0]) & ((1 << 52) - 1)
    b = APyFloatArray.from_float(a, 14, 60)
    c = APyFloatArray(
        [[0, 0], [0, 0]],
        [[7118, 16383], [16383, 0]],
        [[0, 0], [payload, 0]],
        exp_bits=14,
        man_bits=60,
        bias=8191,
    )
    assert b.is_identical(c)


@pytest.mark.parametrize("backend", ["numpy", "torch"])
def test_bfloat16_widen_nan_payloads(backend):
    # Construct the signaling NaN, quiet NaN and infinity without rounding.
    bits = [0x7F81, 0x7FC2, 0x7F80]
    if backend == "torch":
        torch = pytest.importorskip("torch")
        values = torch.tensor(bits, dtype=torch.int16).view(torch.bfloat16)
    else:
        np = pytest.importorskip("numpy")
        bfloat16 = pytest.importorskip("ml_dtypes").bfloat16
        values = np.array(bits, dtype=np.uint16).view(bfloat16)

    # Widening sets the quiet bit but preserves the rest of each payload.
    result = APyFloatArray.from_array(values, exp_bits=11, man_bits=52)
    assert result.to_bits() == [
        0x7FF8200000000000,
        0x7FF8400000000000,
        0x7FF0000000000000,
    ]


@pytest.mark.parametrize("array_type", [APyFloatArray, APyCFloatArray])
@pytest.mark.parametrize("dtype", ["float16", "bfloat16"])
def test_from_numpy_16bit_floats(array_type, dtype):
    np = pytest.importorskip("numpy")
    if dtype == "bfloat16":
        dtype = pytest.importorskip("ml_dtypes").bfloat16
        native = (8, 7, 127)
    else:
        native = (5, 10, 15)

    # Cover all encodings, including subnormals, signed zeros and NaN payloads.
    values = np.arange(65536, dtype=np.uint16).view(dtype).reshape(256, 256)
    with np.errstate(invalid="ignore"):
        widened = values.astype(np.float64)
    if dtype == "float16":
        # NumPy may quiet signaling NaNs when widening on ARM. Binary16 input
        # preserves the sign and all ten mantissa bits, including the quiet bit.
        bits = values.view(np.uint16)
        nan = (bits & 0x7FFF) > 0x7C00
        raw = bits[nan].astype(np.uint64)
        widened.view(np.uint64)[nan] = (
            ((raw & 0x8000) << 48) | 0x7FF0000000000000 | ((raw & 0x3FF) << 42)
        )
    for spec in (native, (4, 3, 5), (11, 52, 1023)):
        expected = array_type.from_array(widened, *spec)
        assert array_type.from_array(values, *spec).is_identical(expected)

    # The iterable entry point must also handle non-contiguous arrays.
    actual = array_type.from_float(values.T, *native)
    assert actual.is_identical(array_type.from_array(widened.T, *native))

    sample = values[1, :8]
    reference = array_type.from_array(widened[1, :8], *native)
    sample.flags.writeable = False
    assert array_type.from_array(sample, *native).is_identical(reference)
    swapped = sample.astype(sample.dtype.newbyteorder())
    assert array_type.from_array(swapped, *native).is_identical(reference)


def test_from_numpy_raises():
    np = pytest.importorskip("numpy")
    a = np.asarray([True, False])
    with pytest.raises(TypeError, match=r"APyFloatArray::from_array\(\): unsupported"):
        APyFloatArray.from_float(a, 14, 60)


def test_c_striding():
    np = pytest.importorskip("numpy")
    a = np.array([[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]])

    # `from_float()`
    assert APyFloatArray.from_float(a, man_bits=10, exp_bits=10).is_identical(
        APyFloatArray.from_float([[1, 2, 3], [4, 5, 6]], man_bits=10, exp_bits=10)
    )
    assert APyFloatArray.from_float(a.T, man_bits=10, exp_bits=10).is_identical(
        APyFloatArray.from_float([[1, 4], [2, 5], [3, 6]], man_bits=10, exp_bits=10)
    )

    # `from_array()`
    assert APyFloatArray.from_array(a, man_bits=10, exp_bits=10).is_identical(
        APyFloatArray.from_float([[1, 2, 3], [4, 5, 6]], man_bits=10, exp_bits=10)
    )
    assert APyFloatArray.from_array(a.T, man_bits=10, exp_bits=10).is_identical(
        APyFloatArray.from_float([[1, 4], [2, 5], [3, 6]], man_bits=10, exp_bits=10)
    )


@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
@pytest.mark.parametrize("np_dt", ["int8", "int16", "int32", "int64"])
def test_issue_818_mre2(float_array: type[APyCFloatArray], np_dt: str):
    """
    MRE2: https://github.com/apytypes/apytypes/issues/818
    """
    np = pytest.importorskip("numpy")
    err_msg = r"APyC?FloatArray\.__init__: zero-dimensional arrays not supported"
    with pytest.raises(ValueError, match=err_msg):
        _ = float_array(
            np.array(-1, dtype=np_dt),
            np.array(-1, dtype=np_dt),
            np.array(-1, dtype=np_dt),
            exp_bits=11,
            man_bits=52,
        )

    err_msg = r"APyC?FloatArray\.from_array: zero-dimensional arrays not supported"
    with pytest.raises(ValueError, match=err_msg):
        _ = float_array.from_float(np.array(-1, dtype=np_dt), exp_bits=11, man_bits=52)

    err_msg = r"APyC?FloatArray\.from_array: zero-dimensional arrays not supported"
    with pytest.raises(ValueError, match=err_msg):
        _ = float_array.from_array(np.array(-1, dtype=np_dt), exp_bits=11, man_bits=52)


@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
@pytest.mark.parametrize(
    "sign_dt",
    [
        "bool",
        "int8",
        "int16",
        "int32",
        "int64",
        "uint8",
        "uint16",
        "uint32",
        "uint64",
        "float64",
    ],
)
@pytest.mark.parametrize(
    "exp_dt",
    ["bool", "int8", "int16", "int32", "int64", "uint8", "uint16", "uint32", "uint64"],
)
@pytest.mark.parametrize(
    "man_dt",
    ["bool", "int8", "int16", "int32", "int64", "uint8", "uint16", "uint32", "uint64"],
)
def test_constructor_with_numpy_array(
    float_array: type[APyCFloatArray], sign_dt: str, man_dt: str, exp_dt: str
):
    np = pytest.importorskip("numpy")
    sign = np.array([0, 1, 1], dtype=sign_dt)
    exp = np.array([10, 11, 12], dtype=exp_dt)
    man = np.array([50, 51, 52], dtype=man_dt)

    if sign_dt == "float64":
        match = r"APyC?FloatArray::_set_sign_bits_from_ndarray\(\): "
        match += r"unsupported `dtype`, expecting bool or integer"
        with pytest.raises(TypeError, match=match):
            _ = float_array(sign, exp, man, exp_bits=5, man_bits=10)
    elif exp_dt == "bool":
        match = r"APyC?FloatArray::_set_exp_bits_from_ndarray\(\): "
        match += r"unsupported `dtype`, expecting integer"
        with pytest.raises(TypeError, match=match):
            _ = float_array(sign, exp, man, exp_bits=5, man_bits=10)
    elif man_dt == "bool":
        match = r"APyC?FloatArray::_set_man_bits_from_ndarray\(\): "
        match += r"unsupported `dtype`, expecting integer"
        with pytest.raises(TypeError, match=match):
            _ = float_array(sign, exp, man, exp_bits=5, man_bits=10)
    else:
        # Must not throw...
        _ = float_array(sign, exp, man, exp_bits=5, man_bits=10)


@pytest.mark.parametrize("float_array", [APyFloatArray, APyCFloatArray])
def test_constructor_with_mixed_iterable_raises(float_array: type[APyCFloatArray]):
    np = pytest.importorskip("numpy")
    sign = np.array([0, 1, 1])
    exp = np.array([10, 11, 12])
    man = [50, 51, 52]

    match = "APyC?FloatArray.__init__: if any input iterable is ndarray, than all "
    match += "input iterables must be ndarray"
    with pytest.raises(ValueError, match=match):
        _ = float_array(sign, exp, man, exp_bits=5, man_bits=10)
