import pytest

from apytypes import APyCFixed, APyCFixedArray, APyFixed, APyFixedArray, APyFloat


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_from_float_tuple(fixed_array):
    result = fixed_array.from_float((1.25, -0.5, 0.0), int_bits=4, frac_bits=2)
    expected = fixed_array([5, -2, 0], int_bits=4, frac_bits=2)
    assert result.is_identical(expected)


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize("bits", [20, 100])
def test_from_float_one_shot_iterables(fixed_array, bits):
    rows = [[1 << 75, APyFixed.from_float(1.25, 4, 4)], [-3, -0.5]]
    if fixed_array is APyCFixedArray:
        rows[1] = [1.5 - 2.25j, APyCFixed.from_complex(3 - 0.5j, 4, 4)]
    result = fixed_array.from_float(
        (iter(row) for row in rows), int_bits=bits - 2, bits=bits
    )
    assert result.is_identical(
        fixed_array.from_float(rows, int_bits=bits - 2, bits=bits)
    )
    empty = fixed_array.from_float((iter(()) for _ in range(2)), 1, 19)
    assert empty.shape == (2, 0)
    with pytest.raises(ValueError, match="inhomogeneous sequence shape"):
        fixed_array.from_float(iter([[1], []]), 1, 19)


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_from_large_integers_wraps_to_single_limb(fixed_array):
    values = [2**255 + 3, -(2**255 + 3), 2**255]
    expected = fixed_array([12, (-12) % 2**20, 0], bits=20, frac_bits=2)
    assert fixed_array.from_float(values, bits=20, frac_bits=2).is_identical(expected)


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize(
    ("bits", "frac_bits"),
    [(20, 3), (32, -2), (64, 0), (65, 16), (100, 96), (193, 128), (193, 1073)],
)
@pytest.mark.parametrize("dtype", ["float32", "float64"])
def test_float_conversion_rounding_and_wrap(fixed_array, bits, frac_bits, dtype):
    np = pytest.importorskip("numpy")
    # Include shifts on both sides of limb boundaries and subnormal inputs.
    values = np.array(
        [
            0.0,
            np.finfo(dtype).smallest_subnormal,
            0.0625,
            0.5,
            1.5,
            2.0,
            2**31 + 0.5,
            2**52 + 1,
            2**63,
            2**64,
            np.finfo(dtype).max,
        ],
        dtype=dtype,
    )
    values = np.concatenate((values, -values))

    def rounded(x):
        num, den = abs(x).as_integer_ratio()
        num <<= max(0, frac_bits)
        den <<= max(0, -frac_bits)
        magnitude = (2 * num + den) // (2 * den)
        return -magnitude if x < 0 else magnitude

    numbers = values.tolist()
    raw = [rounded(x) for x in numbers]
    expected = fixed_array(raw, bits=bits, frac_bits=frac_bits)
    for data in (values, numbers):
        assert fixed_array.from_float(
            data, bits=bits, frac_bits=frac_bits
        ).is_identical(expected)
    if fixed_array is APyFixedArray:
        for x, pattern in zip(numbers, raw):
            assert APyFixed.from_float(x, bits=bits, frac_bits=frac_bits).is_identical(
                APyFixed(pattern, bits=bits, frac_bits=frac_bits)
            )


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize("frac_bits", [-3, 0, 7, 20, 23])
@pytest.mark.parametrize("dtype", ["uint64", "int64"])
def test_from_numpy_integer_scales_and_wraps(fixed_array, frac_bits, dtype):
    np = pytest.importorskip("numpy")
    values = np.array([0, 3, 2**64 - 17, 2**63 + 1], dtype="uint64").view(dtype)

    def scale(x):
        if frac_bits >= 0:
            return x << frac_bits
        half = 1 << (-frac_bits - 1)  # round to nearest, ties away from zero
        return (x + half) >> -frac_bits if x >= 0 else -((half - x) >> -frac_bits)

    scaled = [scale(int(x)) % 2**20 for x in values]
    expected = [(x, 0) for x in scaled] if fixed_array is APyCFixedArray else scaled
    assert (
        fixed_array.from_array(values, bits=20, frac_bits=frac_bits).to_bits()
        == expected
    )


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_homogeneous_shape(fixed_array: type[APyCFixedArray]):
    """
    Test that array shapes work as intended (must be homogeneous)
    """
    _ = fixed_array([], bits=10, int_bits=10)
    _ = fixed_array([1], bits=10, int_bits=10)
    _ = fixed_array([range(3), (3, 4, 5), [6, 7, 8]], bits=10, int_bits=10)
    _ = fixed_array([[range(2)], [range(2)], [range(2)]], bits=10, int_bits=10)

    with pytest.raises(ValueError, match=r"APyC?FixedArray.__init__: inhomogeneous"):
        _ = fixed_array([[1, 2], [3]], bits=10, int_bits=10)
    with pytest.raises(ValueError, match=r"APyC?FixedArray.__init__: inhomogeneous"):
        _ = fixed_array([[1, 2], 3], bits=10, int_bits=10)
    with pytest.raises(ValueError, match=r"APyC?FixedArray.__init__: inhomogeneous"):
        _ = fixed_array([range(3), [3, 4], (6, 7, 8)], bits=10, int_bits=10)
    with pytest.raises(ValueError, match=r"APyC?FixedArray.__init__: inhomogeneous"):
        _ = fixed_array([range(3), [3, 4, 5], (7, 8)], bits=10, int_bits=10)
    with pytest.raises(ValueError, match=r"APyC?FixedArray.__init__: inhomogeneous"):
        _ = fixed_array([range(4), [3, 4, 5], (6, 7, 8)], bits=10, int_bits=10)
    with pytest.raises(TypeError, match=r"APyC?FixedArray.__init__: unexpected type"):
        _ = fixed_array(["a", 5], bits=10, int_bits=10)
    with pytest.raises(ValueError, match=r"APyC?FixedArray.__init__: inhomogeneous"):
        _ = fixed_array([1, 2, 3, [4, 5]], bits=10, int_bits=10)


@pytest.mark.parametrize(
    "dt",
    [None, "int64", "int32", "int16", "int8", "uint64", "uint32", "uint16", "uint8"],
)
@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize("vals", [[1], [1, -2, 3], [[1, -3, 1], [-4, -2, 0]]])
def test_simple_constructor(
    dt: str | None, fixed_array: type[APyCFixedArray], vals: list[list[int] | int]
):
    if dt is None:
        assert fixed_array(vals, int_bits=20, frac_bits=0).is_identical(
            fixed_array.from_float(vals, int_bits=20, frac_bits=0)
        )
    else:
        np = pytest.importorskip("numpy")
        assert fixed_array(np.array(vals), int_bits=20, frac_bits=0).is_identical(
            fixed_array.from_float(vals, int_bits=20, frac_bits=0)
        )


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_array_floating_point_construction(fixed_array: type[APyCFixedArray]):
    """
    Test the `APyFixedArray.from_float` construction method
    """
    a = fixed_array.from_float([1.0, 1.25, 2.99], bits=4, frac_bits=1)
    assert a.is_identical(fixed_array([2, 3, 6], bits=4, frac_bits=1))

    a = fixed_array.from_float([-1.0, -1.25, -2.99], bits=4, frac_bits=1)
    assert a.is_identical(fixed_array([-2, -3, -6], bits=4, frac_bits=1))

    with pytest.raises(TypeError, match=r"APyC?FixedArray.from_[a-z]+: unexpected"):
        _ = fixed_array.from_float([1.0, 2.0, None], int_bits=13, frac_bits=12)

    a = fixed_array.from_float([-1.0, -2.0, -3.0, -4.0], bits=4, frac_bits=0)
    b = fixed_array.from_float([-1, -2, -3.0, -4], bits=4, frac_bits=0)
    assert a.is_identical(fixed_array([15, 14, 13, 12], bits=4, frac_bits=0))
    assert a.is_identical(b)

    a = fixed_array.from_float([-1.0, -2.0, -3.0, -4.0], bits=4, frac_bits=1)
    b = fixed_array.from_float([-1, -2, -3.0, -4], bits=4, frac_bits=1)
    assert a.is_identical(fixed_array([14, 12, 10, 8], bits=4, frac_bits=1))
    assert a.is_identical(b)

    a = fixed_array.from_float([-1.0, -2.0, -3.0, -4.0], bits=4, frac_bits=-1)
    b = fixed_array.from_float([-1, -2, -3.0, -4], bits=4, frac_bits=-1)
    assert a.is_identical(b)

    a = fixed_array.from_float([100.0, -200.0, -300.0, -400.0], bits=4, frac_bits=0)
    b = fixed_array.from_float([100, -200, -300, -400], bits=4, frac_bits=0)
    assert a.is_identical(b)

    # Python long integer (256 bits)
    int_val = 2**257 - 1
    assert fixed_array.from_float([int_val], bits=257, int_bits=257).is_identical(
        fixed_array([int_val], bits=257, int_bits=257)
    )

    int_val = 2**64 - 1
    assert fixed_array.from_float([int_val], bits=65, int_bits=65).is_identical(
        fixed_array([int_val], bits=65, int_bits=65)
    )

    ##
    # From APyFloat
    #

    assert fixed_array.from_float(
        [APyFloat(0, 0, 0, 5, 7)], bits=4, int_bits=3
    ).is_identical(fixed_array([0], bits=4, int_bits=3))  # 0

    assert fixed_array.from_float(
        [APyFloat(1, 0, 0, 5, 7)], bits=4, int_bits=3
    ).is_identical(fixed_array([0], bits=4, int_bits=3))  # 0

    assert fixed_array.from_float(
        [APyFloat(0, 15, 2, 5, 2)], bits=3, int_bits=2
    ).is_identical(fixed_array([3], bits=3, int_bits=2))  # 1.5

    assert fixed_array.from_float(
        [APyFloat(1, 15, 2, 5, 2)], bits=4, int_bits=3
    ).is_identical(fixed_array([13], bits=4, int_bits=3))  # -1.5

    assert fixed_array.from_float(
        [APyFloat(0, 60, 4, 7, 3)], bits=3, int_bits=-1
    ).is_identical(fixed_array([3], bits=3, int_bits=-1))  # 0.1875

    assert fixed_array.from_float(
        [APyFloat(0, 1, 1, 8, 10)], bits=12, int_bits=2
    ).is_identical(fixed_array([0], bits=12, int_bits=2))  # Quantize to zero

    assert fixed_array.from_float(
        [APyFloat(0, 0, 1, 11, 54)],
        int_bits=1,
        frac_bits=1076,  # Smallest subnormal
    ).is_identical(fixed_array([1], int_bits=1, frac_bits=1076))

    ##
    # From APyFixed
    #

    assert fixed_array.from_float(
        [APyFixed(0, bits=10, int_bits=8)], bits=4, int_bits=3
    ).is_identical(fixed_array([0], bits=4, int_bits=3))  # 0

    assert fixed_array.from_float(
        [APyFixed(8, bits=4, int_bits=4)], bits=2, int_bits=2
    ).is_identical(fixed_array([0], bits=2, int_bits=2))  # 0

    assert fixed_array.from_float(
        [APyFixed(9, bits=4, int_bits=4)], bits=2, int_bits=2
    ).is_identical(fixed_array([1], bits=2, int_bits=2))  # Too big, becomes 1

    assert fixed_array.from_float(
        [APyFixed(13, int_bits=2, frac_bits=3)], int_bits=2, frac_bits=2
    ).is_identical(fixed_array([7], int_bits=2, frac_bits=2))  # Rounds to 1.75


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize("bits", [8, 32, 64, 65])
@pytest.mark.parametrize("frac_bits", [1, 0, -1, -2, -32, -64, -65, -130])
@pytest.mark.parametrize(
    "dt",
    [None, "int8", "int16", "int32", "int64", "uint8", "uint16", "uint32", "uint64"],
)
def test_integer_creation_rounds_ties_away(fixed_array, bits, frac_bits, dt):
    np = pytest.importorskip("numpy")
    step = 1 << max(0, -frac_bits)
    values = [0, 1, 2, 3, 5, 6, 7]
    values += [step // 2 + offset for offset in (-1, 0, 1)]
    values += [3 * step // 2 + offset for offset in (-1, 0, 1)]
    values += [2**width - 1 for width in (31, 32, 63, 64, 129, 257)]
    values += [-value for value in values]
    if dt is not None:
        limits = np.iinfo(dt)
        values += [int(limits.min), int(limits.max)]
        values = [value for value in values if limits.min <= value <= limits.max]
    values = sorted(set(values))

    # Compute the expected bit patterns with exact integer arithmetic.
    if frac_bits < 0:
        rounded = [
            (-1 if value < 0 else 1) * ((abs(value) + step // 2) // step)
            for value in values
        ]
    else:
        rounded = [value << frac_bits for value in values]
    expected = fixed_array(rounded, bits=bits, frac_bits=frac_bits)

    if dt is None:
        fixed_scalar = APyFixed if fixed_array is APyFixedArray else APyCFixed
        for value, raw in zip(values, rounded):
            assert fixed_scalar.from_float(
                value, bits=bits, frac_bits=frac_bits
            ).is_identical(fixed_scalar(raw, bits=bits, frac_bits=frac_bits))
        data = values
    else:
        data = np.array(values, dtype=dt)
        assert fixed_array.from_array(
            data, bits=bits, frac_bits=frac_bits
        ).is_identical(expected)
    assert fixed_array.from_float(data, bits=bits, frac_bits=frac_bits).is_identical(
        expected
    )


def test_from_float_sequence_of_apyfixed_scalars():
    vals = [
        APyFixed(3, bits=3, int_bits=2),
        APyFixed(13, bits=4, int_bits=3),
    ]
    arr = APyFixedArray.from_float(vals, bits=6, int_bits=4)
    assert arr.is_identical(APyFixedArray.from_float([1.5, -1.5], bits=6, int_bits=4))


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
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
def test_numpy_creation(fixed_array: type[APyCFixedArray], dt: str):
    np = pytest.importorskip("numpy")
    if np.issubdtype(dt, np.signedinteger) or np.issubdtype(dt, np.floating):
        anp = np.array([[1, 2, -3, 4]], dtype=dt)
    else:
        anp = np.array([[1, 2, 3, 4]], dtype=dt)
    a = fixed_array.from_float(anp, 5, 4)
    assert np.all(a.to_numpy() == anp.astype(np.double))

    if dt == "uint64":
        anp = np.asarray([2**64 - 1], dtype=dt)
        assert fixed_array.from_array(anp, bits=65, int_bits=65).is_identical(
            fixed_array([2**64 - 1], bits=65, int_bits=65)
        )


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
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
def test_numpy_creation_from_array(fixed_array: type[APyCFixedArray], dt: str):
    np = pytest.importorskip("numpy")
    if np.issubdtype(dt, np.signedinteger) or np.issubdtype(dt, np.floating):
        anp = np.array([[1, 2, -3, 4]], dtype=dt)
    else:
        anp = np.array([[1, 2, 3, 4]], dtype=dt)
    a = fixed_array.from_array(anp, 5, 4)
    assert np.all(a.to_numpy() == anp.astype(np.double))


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_incorrect_double_construction(fixed_array: type[APyCFixedArray]):
    with pytest.raises(ValueError, match="Cannot convert nan to fixed-point"):
        fixed_array.from_float([float("NaN"), 0.3], 4, 4)

    with pytest.raises(ValueError, match="Cannot convert inf to fixed-point"):
        fixed_array.from_float([0.3, float("inf")], 4, 4)


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_incorrect_double_construction_from_numpy(fixed_array):
    np = pytest.importorskip("numpy")
    with pytest.raises(ValueError, match="Cannot convert nan to fixed-point"):
        fixed_array.from_float(np.asarray([float("NaN"), 0.3]), 4, 4)

    with pytest.raises(ValueError, match="Cannot convert inf to fixed-point"):
        fixed_array.from_float(np.asarray([0.3, float("inf")]), 4, 4)


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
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
    ],
)
def test_base_constructor_ndarray(fixed_array: type[APyCFixedArray], dt: str):
    np = pytest.importorskip("numpy")
    if np.issubdtype(dt, np.signedinteger) or np.issubdtype(dt, np.floating):
        np_ndarray = np.array(
            [
                [1, 2, -3],
                [4, 5, 6],
            ],
            dtype=dt,
        )
        assert fixed_array(np_ndarray, bits=100, int_bits=50).is_identical(
            fixed_array(
                [
                    [1, 2, -3],
                    [4, 5, 6],
                ],
                bits=100,
                int_bits=50,
            )
        )
    else:
        np_ndarray = np.array(
            [
                [1, 2, 3],
                [4, 5, 6],
            ],
            dtype=dt,
        )
        assert fixed_array(np_ndarray, bits=100, int_bits=50).is_identical(
            fixed_array(
                [
                    [1, 2, 3],
                    [4, 5, 6],
                ],
                bits=100,
                int_bits=50,
            )
        )


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize("dtype", ["float16", "bfloat16"])
def test_from_numpy_16bit_floats(fixed_array, dtype):
    np = pytest.importorskip("numpy")
    if dtype == "bfloat16":
        dtype = pytest.importorskip("ml_dtypes").bfloat16

    # All finite encodings, including subnormals, ties and values that wrap.
    values = np.arange(65536, dtype=np.uint16).view(dtype)
    with np.errstate(invalid="ignore"):
        widened = values.astype(np.float64)
    finite = np.isfinite(widened)
    values = values[finite].reshape(256, -1)
    widened = widened[finite].reshape(values.shape)
    for spec in ((4, 3), (129, 133)):
        expected = fixed_array.from_array(widened, *spec)
        assert fixed_array.from_array(values, *spec).is_identical(expected)

    actual = fixed_array.from_float(values.T, 4, 3)
    assert actual.is_identical(fixed_array.from_array(widened.T, 4, 3))
    sample = np.array([1.25, -0.5, 3.75], dtype=dtype)
    reference = fixed_array.from_float(sample.tolist(), 4, 3)
    assert fixed_array.from_float(list(sample), 4, 3).is_identical(reference)
    sample.flags.writeable = False
    assert fixed_array.from_array(sample, 4, 3).is_identical(reference)
    swapped = sample.astype(sample.dtype.newbyteorder())
    assert fixed_array.from_array(swapped, 4, 3).is_identical(reference)

    for value in ("nan", "inf"):
        with pytest.raises(ValueError, match=f"Cannot convert {value} to fixed-point"):
            fixed_array.from_array(np.array([float(value)], dtype=dtype), 4, 3)


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_from_numpy_raises(fixed_array: type[APyCFixedArray]):
    np = pytest.importorskip("numpy")
    a = np.asarray([[False, True]])
    with pytest.raises(TypeError, match=r"APyC?FixedArray\.from_array: unsupported"):
        fixed_array.from_array(a, 14, 4)
    a = np.asarray([[0.0, 1.0]])
    with pytest.raises(TypeError, match=r"APyC?FixedArray\.__init__: unsupported"):
        fixed_array(a, 14, 4)


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_c_striding(fixed_array: type[APyCFixedArray]):
    np = pytest.importorskip("numpy")
    a = np.array([[1, 2, 3, 4], [5, 6, 7, 8], [9, 10, 11, 12]])

    # `from_float()`
    assert fixed_array.from_float(a, int_bits=10, frac_bits=0).is_identical(
        fixed_array(
            [[1, 2, 3, 4], [5, 6, 7, 8], [9, 10, 11, 12]], int_bits=10, frac_bits=0
        )
    )
    assert fixed_array.from_float(a.T, int_bits=10, frac_bits=0).is_identical(
        fixed_array(
            [[1, 5, 9], [2, 6, 10], [3, 7, 11], [4, 8, 12]], int_bits=10, frac_bits=0
        )
    )

    # `from_array()`
    assert fixed_array.from_array(a, int_bits=10, frac_bits=0).is_identical(
        fixed_array(
            [[1, 2, 3, 4], [5, 6, 7, 8], [9, 10, 11, 12]], int_bits=10, frac_bits=0
        )
    )
    assert fixed_array.from_array(a.T, int_bits=10, frac_bits=0).is_identical(
        fixed_array(
            [[1, 5, 9], [2, 6, 10], [3, 7, 11], [4, 8, 12]], int_bits=10, frac_bits=0
        )
    )

    # `__init__()`
    assert fixed_array(a, int_bits=10, frac_bits=0).is_identical(
        fixed_array(
            [[1, 2, 3, 4], [5, 6, 7, 8], [9, 10, 11, 12]], int_bits=10, frac_bits=0
        )
    )
    assert fixed_array(a.T, int_bits=10, frac_bits=0).is_identical(
        fixed_array(
            [[1, 5, 9], [2, 6, 10], [3, 7, 11], [4, 8, 12]], int_bits=10, frac_bits=0
        )
    )


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_issue_487(fixed_array: type[APyCFixedArray]):
    """
    Test for GitHub issue #487
    https://github.com/apytypes/apytypes/issues/487
    """
    np = pytest.importorskip("numpy")

    fl = 1.2124003311558797e-16
    fl2fxa = fixed_array.from_float([fl], int_bits=1, frac_bits=11)
    npa2fxa = fixed_array.from_array(np.array([fl]), int_bits=1, frac_bits=11)
    assert fl2fxa.is_identical(fixed_array([0], int_bits=1, frac_bits=11))
    assert npa2fxa.is_identical(fixed_array([0], int_bits=1, frac_bits=11))

    fl = 1.25e16
    fl2fxa = fixed_array.from_float([fl], int_bits=60, frac_bits=0)
    npa2fxa = fixed_array.from_array(np.array([fl]), int_bits=60, frac_bits=0)
    assert fl2fxa.to_numpy() == np.array([fl])
    assert npa2fxa.to_numpy() == np.array([fl])

    fl = 1.25e160
    fl2fxa = fixed_array.from_float([fl], int_bits=60, frac_bits=0)
    npa2fxa = fixed_array.from_array(np.array([fl]), int_bits=60, frac_bits=0)
    assert fl2fxa.to_numpy() == np.array([0])
    assert npa2fxa.to_numpy() == np.array([0])


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_fizz_fuzz(fixed_array: type[APyCFixedArray]):
    """
    Tests discovered through some fuzzing
    """
    np = pytest.importorskip("numpy")

    # 1
    fl = [4.06997806e-09]
    a = fixed_array.from_float(fl, int_bits=16, frac_bits=16)
    b = fixed_array.from_array(np.array(fl), int_bits=16, frac_bits=16)
    assert a.is_identical(b)


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize("int_bits", [10, 100, 1000])
@pytest.mark.parametrize("frac_bits", [-5, 0, 10])
@pytest.mark.parametrize("dt", ["int8", "int16", "int32", "int64"])
def test_issue_818_mre1_pt1(
    fixed_array: type[APyCFixedArray], int_bits: int, frac_bits: int, dt: str
):
    """
    MRE1: https://github.com/apytypes/apytypes/issues/818
    """
    np = pytest.importorskip("numpy")
    assert fixed_array.from_array(np.array([-1], dtype=dt), int_bits, frac_bits) == -1
    assert fixed_array.from_array(np.array([1], dtype=dt), int_bits, frac_bits) == 1


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize("int_bits", [10, 100, 1000])
@pytest.mark.parametrize("frac_bits", [-5, 0, 10])
@pytest.mark.parametrize("dt", ["uint8", "uint16", "uint32", "uint64"])
def test_issue_818_mre1_pt2(
    fixed_array: type[APyCFixedArray], int_bits: int, frac_bits: int, dt: str
):
    """
    MRE1: https://github.com/apytypes/apytypes/issues/818
    """
    np = pytest.importorskip("numpy")
    assert fixed_array.from_array(np.array([1], dtype=dt), int_bits, frac_bits) == 1
    assert fixed_array.from_array(np.array([255], dtype=dt), int_bits, frac_bits) == 255


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
@pytest.mark.parametrize("int_bits", [10, 100, 1000])
@pytest.mark.parametrize("np_dt", ["int8", "int16", "int32", "int64"])
def test_issue_818_mre2(fixed_array: type[APyCFixedArray], int_bits: int, np_dt: str):
    """
    MRE2: https://github.com/apytypes/apytypes/issues/818
    """
    np = pytest.importorskip("numpy")
    err_msg = r"APyC?FixedArray\.__init__: zero-dimensional arrays not supported"
    with pytest.raises(ValueError, match=err_msg):
        _ = fixed_array(np.array(-1, dtype=np_dt), int_bits, frac_bits=0)

    err_msg = r"APyC?FixedArray\.from_array: zero-dimensional arrays not supported"
    with pytest.raises(ValueError, match=err_msg):
        _ = fixed_array.from_float(np.array(-1, dtype=np_dt), int_bits, frac_bits=0)

    err_msg = r"APyC?FixedArray\.from_array: zero-dimensional arrays not supported"
    with pytest.raises(ValueError, match=err_msg):
        _ = fixed_array.from_array(np.array(-1, dtype=np_dt), int_bits, frac_bits=0)


@pytest.mark.parametrize("fixed_array", [APyFixedArray, APyCFixedArray])
def test_shape_overflow_raises(fixed_array: type[APyCFixedArray]):
    """
    A shape whose element count overflows `size_t` must raise instead of silently
    wrapping around into an undersized allocation (regression test for `checked_size_mul`).

    Each dimension is kept well below 2**32 so it survives truncation on platforms
    with a 32-bit `size_t` (e.g. wasm32), while the product of all dimensions still
    overflows any `size_t` width (32- or 64-bit).
    """
    huge_shape = (1 << 17,) * 4  # product == 2**68
    with pytest.raises(ValueError, match="size overflow"):
        _ = fixed_array.zeros(huge_shape, bits=10, int_bits=10)
