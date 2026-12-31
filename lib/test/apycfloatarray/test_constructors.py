import pytest

from apytypes import APyCFixed, APyCFloat, APyCFloatArray, APyFixed, APyFloat


@pytest.mark.float_array
def test_constructor_raises():
    with pytest.raises(ValueError, match=r"APyCFloatArray\.__init__: shape mismatch"):
        _ = APyCFloatArray([1], [5, 2, 5], [4], 10, 10)
    with pytest.raises(TypeError, match=r"APyCFloatArray\.__init__: unexpected type"):
        _ = APyCFloatArray([1, 2], [5, 2], [4, "str"], 10, 10)
    with pytest.raises(TypeError, match=r"APyCFloatArray\.__init__: unexpected type"):
        _ = APyCFloatArray(["foo"], [5], [4], 10, 10)
    with pytest.raises(TypeError, match=r"APyCFloatArray\.__init__: unexpected type"):
        _ = APyCFloatArray([1], ["foo"], [4], 10, 10)
    with pytest.raises(TypeError, match=r"APyCFloatArray\.__init__: unexpected type"):
        _ = APyCFloatArray([1], [5], ["foo"], 10, 10)
    with pytest.raises(
        TypeError, match=r"APyCFloatArray\.__init__: unexpected type when traversing"
    ):
        _ = APyCFloatArray([1.0], [4], [4], 10, 10)
    with pytest.raises(
        TypeError, match=r"APyCFloatArray\.__init__: unexpected type when traversing"
    ):
        _ = APyCFloatArray([True], [range], [4], 10, 10)
    with pytest.raises(
        TypeError, match=r"APyCFloatArray\.__init__: unexpected type when traversing"
    ):
        _ = APyCFloatArray([True], [4], [APyCFloatArray], 10, 10)
    with pytest.raises(
        ValueError,
        match=r"APyCFloatArray\.__init__: exponent bits must be a non-negative integer "
        + r"less or equal to .. but 300 was given",
    ):
        _ = APyCFloatArray([0], [0], [0], 300, 5)
    with pytest.raises(
        ValueError,
        match=r"APyCFloatArray\.__init__: exponent bits must be a non-negative integer "
        + "less or equal to .. but -300 was given",
    ):
        _ = APyCFloatArray([0], [0], [0], -300, 5)
    # Too many mantissa bits
    with pytest.raises(
        ValueError,
        match=r"APyCFloatArray.__init__: mantissa bits must be a non-negative integer "
        + "less or equal to .. but 300 was given",
    ):
        _ = APyCFloatArray([0], [0], [0], 5, 300)
    with pytest.raises(
        ValueError,
        match=r"APyCFloatArray.__init__: mantissa bits must be a non-negative integer "
        + "less or equal to .. but -300 was given",
    ):
        _ = APyCFloatArray([0], [0], [0], 5, -300)


@pytest.mark.float_array
def test_explicit_constructor():
    arr = APyCFloatArray([1], [2], [3], 4, 5)
    assert len(arr) == 1
    assert arr.shape == (1,)
    assert arr.exp_bits == 4
    assert arr.man_bits == 5
    assert arr.bias == 7  # Default when using 4 exponent bits

    arr2d = APyCFloatArray(
        [[False, 1, 1], [0, True, 1]],
        [[2, 3, 4], [2, 3, 4]],
        [[4, 5, 4], [4, 5, 4]],
        6,
        7,
    )
    assert len(arr2d) == 2
    assert arr2d.shape == (2, 3)
    assert arr2d.exp_bits == 6
    assert arr2d.man_bits == 7
    assert arr2d.bias == 31  # Default for 6 bits


@pytest.mark.float_array
def test_from_float():
    a = APyCFloatArray.from_float([1.0, 1.25, 1.5], exp_bits=5, man_bits=2)
    assert a.is_identical(APyCFloatArray([0, 0, 0], [15, 15, 15], [0, 1, 2], 5, 2))

    # (2 x 3 matrix) initialized from floating-point values.
    b = APyCFloatArray.from_float(
        [
            [1.0, 2.0, 3.0],
            [-4.0, -5.0, -6.0],
        ],
        exp_bits=5,
        man_bits=2,
    )

    assert b.is_identical(
        APyCFloatArray(
            [[0, 0, 0], [1, 1, 1]],
            [[15, 16, 16], [17, 17, 17]],
            [[0, 0, 2], [0, 1, 2]],
            5,
            2,
        )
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
def test_numpy_creation(dt: str):
    np = pytest.importorskip("numpy")
    anp = np.array([[1, 2, 3, 4]], dtype=dt)

    a = APyCFloatArray.from_float(anp, 4, 2)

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
        "complex64",
        "complex128",
    ],
)
def test_numpy_array_creation(dt):
    np = pytest.importorskip("numpy")
    anp = np.array([[1, 2, 3, 4]], dtype=dt)

    a = APyCFloatArray.from_array(anp, 4, 2)

    assert np.all(a.to_numpy() == anp.astype(np.complex128))


def test_special_value_numpy_from_double():
    np = pytest.importorskip("numpy")
    a = np.asarray([[1e-323, float("inf")], [float("nan"), 0.0]])
    payload = int(a.view(np.uint64)[1, 0]) & ((1 << 52) - 1)
    b = APyCFloatArray.from_float(a, 14, 60)
    c = APyCFloatArray(
        [[(0, 0), (0, 0)], [(0, 0), (0, 0)]],
        [[(7118, 0), (16383, 0)], [(16383, 0), (0, 0)]],
        [[(0, 0), (0, 0)], [(payload, 0), (0, 0)]],
        exp_bits=14,
        man_bits=60,
    )
    assert b.is_identical(c)


def test_from_numpy_raises():
    np = pytest.importorskip("numpy")
    a = np.asarray([[1e-323, float("inf")], [float("nan"), 0.0]], dtype="half")
    with pytest.raises(TypeError, match=r"APyCFloatArray\.from_array"):
        APyCFloatArray.from_float(a, 14, 60)


def test_c_striding():
    np = pytest.importorskip("numpy")
    a = np.array([[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]])

    # `from_float()`
    assert APyCFloatArray.from_float(a, man_bits=10, exp_bits=10).is_identical(
        APyCFloatArray.from_float([[1, 2, 3], [4, 5, 6]], man_bits=10, exp_bits=10)
    )
    assert APyCFloatArray.from_float(a.T, man_bits=10, exp_bits=10).is_identical(
        APyCFloatArray.from_float([[1, 4], [2, 5], [3, 6]], man_bits=10, exp_bits=10)
    )

    # `from_array()`
    assert APyCFloatArray.from_array(a, man_bits=10, exp_bits=10).is_identical(
        APyCFloatArray.from_float([[1, 2, 3], [4, 5, 6]], man_bits=10, exp_bits=10)
    )
    assert APyCFloatArray.from_array(a.T, man_bits=10, exp_bits=10).is_identical(
        APyCFloatArray.from_float([[1, 4], [2, 5], [3, 6]], man_bits=10, exp_bits=10)
    )


def test_from_fixed_without_intermediate_double_rounding():
    # 1.125 + 2**-65 rounds to 1.25 with two mantissa bits. A binary64
    # intermediate would lose the low bit and round the resulting tie to 1.0.
    above_midpoint = (9 << 62) + 1
    real = APyFixed(above_midpoint, int_bits=2, frac_bits=65)
    cplx = APyCFixed((-above_midpoint, above_midpoint), int_bits=2, frac_bits=65)

    assert APyCFloatArray.from_complex(
        [real, cplx], exp_bits=5, man_bits=2, bias=10
    ).is_identical(
        APyCFloatArray.from_complex(
            [1.25, -1.25 + 1.25j], exp_bits=5, man_bits=2, bias=10
        )
    )


def test_from_complex_one_shot_iterables():
    rows = [[complex(-0.0, -0.0), 1.25j], [(1 << 60) + 1, -3]]
    actual = APyCFloatArray.from_complex((iter(row) for row in rows), 11, 60, bias=1000)
    assert actual.is_identical(APyCFloatArray.from_complex(rows, 11, 60, bias=1000))
    assert actual[1, 0].real.man == 1  # The integer didn't pass through binary64.
    empty = APyCFloatArray.from_complex((iter(()) for _ in range(2)), 5, 2)
    assert empty.shape == (2, 0)


@pytest.mark.parametrize("rows", [[[1j], []], [[], [1j]], [1j, [1j]], [[1j], 1j]])
def test_from_complex_ragged_iterator(rows):
    with pytest.raises(ValueError, match="inhomogeneous sequence shape"):
        APyCFloatArray.from_complex(iter(rows), 5, 2)


def test_from_complex_preserves_binary64_fields():
    np = pytest.importorskip("numpy")
    bits = [(0x8000000000000000, 1), (0x7FF0000000000000, 0xFFF8000000000042)]
    values = np.array(bits, dtype=np.uint64).view(np.complex128).ravel()
    for source in (values, values.tolist()):
        assert APyCFloatArray.from_complex(source, 11, 52).to_bits() == bits


@pytest.mark.parametrize("dtype", ["complex64", "complex128"])
def test_from_complex_ndarray_components(dtype):
    np = pytest.importorskip("numpy")
    values = np.array([[complex(-0.0, 1.125), complex(-1.375, -0.0)]], dtype=dtype).T
    expected = APyCFloatArray.from_complex(
        [[complex(-0.0, 1.0)], [complex(-1.5, -0.0)]], 5, 2, bias=10
    )
    assert APyCFloatArray.from_array(values, 5, 2, bias=10).is_identical(expected)


def test_from_complex():
    fx = APyFixed.from_float(-1.25, int_bits=10, frac_bits=5)
    cfx = APyCFixed.from_complex(-2.0 + 3.5j, int_bits=7, frac_bits=3)
    fl = APyFloat.from_float(-4.125, exp_bits=7, man_bits=8)
    cfl = APyCFloat.from_complex(5.0 - 2.0j, exp_bits=7, man_bits=8)
    arr = APyCFloatArray.from_complex(
        [[1, 2.0, (3.0 + 4.0j), fx], [cfx, fl, cfl, -1.0]], exp_bits=20, man_bits=20
    )
    assert arr.is_identical(
        APyCFloatArray(
            [[(0, 0), (0, 0), (0, 0), (1, 0)], [(1, 0), (1, 0), (0, 1), (1, 0)]],
            [
                [(524287, 0), (524288, 0), (524288, 524289), (524287, 0)],
                [(524288, 524288), (524289, 0), (524289, 524288), (524287, 0)],
            ],
            [
                [(0, 0), (0, 0), (524288, 0), (262144, 0)],
                [(0, 786432), (32768, 0), (262144, 0), (0, 0)],
            ],
            exp_bits=20,
            man_bits=20,
        )
    )


@pytest.mark.parametrize(
    ("sign", "exp", "man", "ref"),
    [
        (
            [False],
            [511],
            [0],
            APyCFloatArray.from_complex([1], exp_bits=10, man_bits=20),
        ),
        (
            [False, False],
            [511, 512],
            [0, 0],
            APyCFloatArray.from_complex([1 + 2j], exp_bits=10, man_bits=20),
        ),
        (
            [False, False, False],
            [511, 512, 513],
            [0, 2**19, 0],
            APyCFloatArray.from_complex([1, 3, 4], exp_bits=10, man_bits=20),
        ),
        (
            [[False], [False]],
            [[511], [512]],
            [[0], [0]],
            APyCFloatArray.from_complex([[1], [2]], exp_bits=10, man_bits=20),
        ),
        (
            [[False, False], [False, False]],
            [[511, 512], [512, 513]],
            [[0, 0], [2**19, 0]],
            APyCFloatArray.from_complex([1 + 2j, 3 + 4j], exp_bits=10, man_bits=20),
        ),
        (
            [[[False, False]], [[False, False]]],
            [[[511, 512]], [[512, 513]]],
            [[[0, 0]], [[2**19, 0]]],
            APyCFloatArray.from_complex([[1 + 2j], [3 + 4j]], exp_bits=10, man_bits=20),
        ),
    ],
)
@pytest.mark.parametrize(
    "dt",
    [None, "int64", "int32", "int16", "int8", "uint64", "uint32", "uint16", "uint8"],
)
def test_constructor_complex_collapse_from_list(
    sign: list[list[bool] | bool],
    exp: list[list[int] | int],
    man: list[list[int] | int],
    ref: APyCFloatArray,
    dt: str | None,
):
    if dt is None:
        assert APyCFloatArray(sign, exp, man, 10, 20).is_identical(ref)
    else:
        np = pytest.importorskip("numpy")
        sign_np = np.array(sign)
        exp_np = np.array(exp)
        man_np = np.array(man)
        assert APyCFloatArray(sign_np, exp_np, man_np, 10, 20).is_identical(ref)
