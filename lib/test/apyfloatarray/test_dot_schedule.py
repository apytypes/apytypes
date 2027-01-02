import pytest

from apytypes import (
    AccumulatorDistribution,
    AccumulatorReduction,
    APyCFloatArray,
    APyFloat,
    APyFloatAccumulatorContext,
    APyFloatArray,
    DotSize,
    QuantizationMode,
    convolve,
)


def _round(value: int) -> int:
    """Round an integer to four significant binary digits, ties to even."""
    unit = 1 << max(0, value.bit_length() - 4)
    q, r = divmod(value, unit)
    return (q + (2 * r > unit or (2 * r == unit and q % 2))) * unit


def _reference(a, b, width, count, distribution, reduction):
    # These inputs are exact integers with no exponent overflow or underflow.
    products = [x * y for x, y in zip(a, b, strict=True)]
    return _accumulate(products, width, count, distribution, reduction)


def _complex_reference(x, y, width, count, distribution, reduction):
    real, imag = [], []
    for lhs, rhs in zip(x, y, strict=True):
        a, b = int(lhs.real), int(lhs.imag)
        c, d = int(rhs.real), int(rhs.imag)
        ac, bd, ad, bc = a * c, b * d, a * d, b * c
        if width is None:
            ac, bd, ad, bc = map(_round, (ac, bd, ad, bc))
        real.append(ac - bd)
        imag.append(ad + bc)
    return complex(
        _accumulate(real, width, count, distribution, reduction),
        _accumulate(imag, width, count, distribution, reduction),
    )


def _accumulate(products, width, count, distribution, reduction):
    if width is None:
        updates = list(map(_round, products))
    else:
        step = len(products) if width == "full" else width
        updates = [sum(products[i : i + step]) for i in range(0, len(products), step)]

    active = min(count, len(updates))
    if distribution == "blocked":
        q, r = divmod(len(updates), active)
        partitions = [
            updates[i * q + min(i, r) : (i + 1) * q + min(i + 1, r)]
            for i in range(active)
        ]
    else:
        partitions = [updates[i::active] for i in range(active)]
    sums = []
    for partition in partitions:
        current = 0
        for update in partition:
            current = _round(current + update)
        sums.append(current)
    while len(sums) > 1:
        if reduction == "tree":
            pairs = [_round(x + y) for x, y in zip(sums[::2], sums[1::2], strict=False)]
            sums = pairs + (sums[-1:] if len(sums) % 2 else [])
        else:
            sums[:2] = [_round(sums[0] + sums[1])]
    return sums[0]


@pytest.mark.parametrize("width", [None, 1, 2, 3, "full", 2**31 - 1])
@pytest.mark.parametrize("count", [1, 3, 5, 2**31 - 1])
@pytest.mark.parametrize("distribution", ["interleaved", "blocked"])
@pytest.mark.parametrize("reduction", ["sequential", "tree"])
def test_dot_schedules(width, count, distribution, reduction):
    a = [17, 7, -9, 1, 4, 33, 5, -12, -63, 2, 11, 6, 8, 15, -3, 9, 1]
    b = [5, -11, 8, 3, -17, 5, 1, 13, -2, 9, -4, 13, -7, 5, 11, 2, 3]
    expected = _reference(a, b, width, count, distribution, reduction)
    with APyFloatAccumulatorContext(
        8,
        3,
        bias=120,
        dot_size=width,
        accumulators=count,
        distribution=distribution,
        reduction=reduction,
    ):
        for bits in (10, 61):
            x = APyFloatArray.from_float(a, 6, bits, bias=27)
            y = APyFloatArray.from_float(b, 5, 7, bias=14)
            assert (x @ y).is_identical(APyFloat.from_float(expected, 8, 3, bias=120))


def test_dot_rounding_and_nested_contexts():
    h = 2**15
    a = APyFloatArray.from_float([h, h, -h, 1], 5, 10)
    b = APyFloatArray.from_float([1, 1, 2, 1], 5, 10)
    assert (a @ b).is_nan
    with APyFloatAccumulatorContext(5, 10, dot_size=DotSize.FMA):
        assert (a @ b).is_inf
        assert a[1:3] @ b[1:3] == -h
        with APyFloatAccumulatorContext(5, 10, dot_size=DotSize.FULL):
            assert a @ b == 1
        assert (a @ b).is_inf
    assert (a @ b).is_nan
    with APyFloatAccumulatorContext(5, 10, dot_size=2):
        assert a[1:3] @ b[1:3] == -h
        assert a[1:3] @ APyFloatArray.from_float([2, 2], 5, 10) == 0


@pytest.mark.parametrize("width", [None, 1, 2, 3, "full"])
@pytest.mark.parametrize("count", [1, 3, 5, 100])
@pytest.mark.parametrize("distribution", ["interleaved", "blocked"])
@pytest.mark.parametrize("reduction", ["sequential", "tree"])
def test_complex_dot_schedules(width, count, distribution, reduction):
    rows = [
        [17 - 9j, 7j, -9 + 3j, 1, 4j, 33 - 5j, 5 + 3j, -12, -63j, 2, 11 - 7j],
        [3j, -21, 17 + 5j, 11j, 2 - 7j, 1, 4, -7j, 19, -13j, 1 + 1j],
    ]
    cols = [
        [5j, -11 + 3j, 8, 3j, -17, 5, 1 - 4j, 13, -2j, 9 + 3j, -4],
        [9, 3j, -2, 6, 4j, -5, 1, 5, 3j, 2, -1 + 3j],
        [1 - 1j] * 11,
    ]
    expected = APyCFloatArray.from_complex(
        [
            [
                _complex_reference(x, y, width, count, distribution, reduction)
                for y in cols
            ]
            for x in rows
        ],
        8,
        3,
        bias=120,
    )
    a = APyCFloatArray.from_complex(rows, 6, 10, bias=27)
    b = APyCFloatArray.from_complex(cols, 5, 7, bias=14).T
    with APyFloatAccumulatorContext(
        8,
        3,
        bias=120,
        dot_size=width,
        accumulators=count,
        distribution=distribution,
        reduction=reduction,
    ):
        assert (a @ b).is_identical(expected)
        assert (a @ b[:, 0]).is_identical(expected[:, 0])
        assert (a[1] @ b).is_identical(expected[1])
        assert (a[0] @ b[:, 1]).is_identical(expected[0, 1])


@pytest.mark.parametrize("width", [None, 1, 2, 3, "full"])
@pytest.mark.parametrize("distribution", ["interleaved", "blocked"])
def test_complex_convolution_regroups_each_overlap(width, distribution):
    x = [33j, 3, -13 - 3j, -21j, 17, 9j, 8, -31, 1, 7 - 5j, 9]
    y = [3 - 1j, 9j, -11, -7j, 5j, 1, 11, 2, -3]
    a = APyCFloatArray.from_complex(x, 6, 61, bias=25)
    b = APyCFloatArray.from_complex(y, 5, 7, bias=14)
    expected = []
    for k in range(len(x) + len(y) - 1):
        indices = range(max(0, k - len(y) + 1), min(len(x), k + 1))
        expected.append(
            _complex_reference(
                [x[i] for i in indices],
                [y[k - i] for i in indices],
                width,
                3,
                distribution,
                "tree",
            )
        )
    with APyFloatAccumulatorContext(
        8,
        3,
        dot_size=width,
        accumulators=3,
        distribution=distribution,
        reduction="tree",
    ):
        for mode, skip in [("full", 0), ("same", 4), ("valid", 8)]:
            ref = APyCFloatArray.from_complex(
                expected[skip : len(expected) - skip], 8, 3
            )
            assert convolve(a, b, mode=mode).is_identical(ref)
            assert convolve(b, a, mode=mode).is_identical(ref)


def test_separate_products_can_be_distributed_and_reduced():
    h = 2**15
    a = APyFloatArray.from_float([h, h, -h, -h], 5, 10)
    b = APyFloatArray.from_float([1] * 4, 5, 10)
    with APyFloatAccumulatorContext(5, 10, accumulators=2):
        assert a @ b == 0
    with APyFloatAccumulatorContext(
        5, 10, accumulators=2, distribution=AccumulatorDistribution.BLOCKED
    ):
        assert (a @ b).is_nan
    a = APyFloatArray.from_float([2048, 1, 1, -2048], 5, 10)
    with APyFloatAccumulatorContext(5, 10, accumulators=4):
        assert a @ b == 0
    with APyFloatAccumulatorContext(
        5, 10, accumulators=4, reduction=AccumulatorReduction.TREE
    ):
        assert a @ b == 1
    with APyFloatAccumulatorContext(5, 10, dot_size="full"):
        assert a @ b == 2


@pytest.mark.parametrize("width", [None, "fma", 2, "full"])
def test_matrix_output_order_and_strides(width):
    rows = [[17, -31, 5, 9, -1, 4, 2], [1, -3, 4, 9, 11, 7, -8]]
    cols = [[5, 1, 3, 5, -4, 11, 7], [9, 3, -2, 6, 4, -5, 1], [1] * 7]
    a = APyFloatArray.from_float(rows, 5, 10)
    b = APyFloatArray.from_float(cols, 6, 12).T
    expected = APyFloatArray.from_float(
        [
            [
                _reference(x, y, 1 if width == "fma" else width, 3, "blocked", "tree")
                for y in cols
            ]
            for x in rows
        ],
        8,
        3,
    )
    with APyFloatAccumulatorContext(
        8, 3, dot_size=width, accumulators=3, distribution="blocked", reduction="tree"
    ):
        assert (a @ b).is_identical(expected)
        assert (a[0] @ b).is_identical(expected[0])
        assert (a @ b[:, 1]).is_identical(expected[:, 1])


@pytest.mark.parametrize("width", [None, 1, 2, 3, "full"])
@pytest.mark.parametrize("distribution", ["interleaved", "blocked"])
def test_convolution_regroups_each_overlap(width, distribution):
    a = [33, 3, -13, -21, 17, 9, 8, -31, 1, 7, 9]
    b = [3, 9, -11, -7, 5, 1, 11, 2, -3]
    x = APyFloatArray.from_float(a, 6, 10, bias=25)
    y = APyFloatArray.from_float(b, 5, 7, bias=14)
    expected = []
    for k in range(len(a) + len(b) - 1):
        indices = range(max(0, k - len(b) + 1), min(len(a), k + 1))
        expected.append(
            _reference(
                [a[i] for i in indices],
                [b[k - i] for i in indices],
                width,
                3,
                distribution,
                "tree",
            )
        )
    with APyFloatAccumulatorContext(
        8,
        3,
        dot_size=width,
        accumulators=3,
        distribution=distribution,
        reduction="tree",
    ):
        for mode, skip in [("full", 0), ("same", 4), ("valid", 8)]:
            ref = APyFloatArray.from_float(expected[skip : len(expected) - skip], 8, 3)
            assert convolve(x, y, mode=mode).is_identical(ref)
            assert convolve(y, x, mode=mode).is_identical(ref)


@pytest.mark.parametrize("width", [None, 1, 3, "full"])
@pytest.mark.parametrize(
    "mode", [QuantizationMode.STOCH_EQUAL, QuantizationMode.STOCH_WEIGHTED]
)
@pytest.mark.parametrize("cls", [APyFloatArray, APyCFloatArray])
def test_stochastic_matrix_follows_row_major_dots(width, mode, cls):
    imag = 1j if cls is APyCFloatArray else 0
    a = cls.from_float([[1 + i * imag, 3, 5, 7, 9] for i in range(5)], 5, 10)
    b = cls.from_float([[5, 7, 11 + j * imag, 1, 3 + j] for j in range(7)], 5, 10).T
    ctx = APyFloatAccumulatorContext(
        8,
        3,
        quantization=mode,
        seed=13,
        dot_size=width,
        accumulators=3,
        reduction="tree",
    )
    with ctx:
        result = a @ b
    with ctx:
        for i in range(5):
            for j in range(7):
                assert result[i, j].is_identical(a[i] @ b[:, j])


@pytest.mark.parametrize("width", [None, 1, 2, "full"])
def test_empty_scheduled_dot(width):
    a = APyFloatArray([], [], [], 5, 10)
    with APyFloatAccumulatorContext(
        8, 23, dot_size=width, accumulators=5, quantization=QuantizationMode.JAM
    ):
        assert (a @ a).is_identical(APyFloat(0, 0, 0, 8, 23))


@pytest.mark.parametrize("width", [None, 1, 2])
@pytest.mark.parametrize("bits", [10, 61])
def test_wide_reduction_uses_accumulator_rounding(width, bits):
    # Each lane gets a single exact nonzero contribution. Their sum lies
    # strictly between 1 and its successor in the accumulator format.
    a = APyFloatArray.from_float([1, 0, 2**-63, 0], 8, bits)
    b = APyFloatArray.from_float([1] * 4, 8, bits)
    with APyFloatAccumulatorContext(
        8,
        61,
        dot_size=width,
        accumulators=5,
        reduction="tree",
        quantization=QuantizationMode.TO_POS,
    ):
        assert (a @ b).is_identical(APyFloat(0, 127, 1, 8, 61))


def test_threaded_matrix_restarts_every_output():
    # Products overflow binary16 individually, but cancel inside every pair.
    # Only the last pair contributes, with a different value per row/column.
    h = 2**15
    a = APyFloatArray.from_float([[h, -h] * 63 + [i, 1] for i in range(128)], 5, 10)
    b = APyFloatArray.from_float([[2, 2] * 63 + [1, j] for j in range(128)], 5, 10).T
    expected = APyFloatArray.from_float(
        [[i + j for j in range(128)] for i in range(128)], 5, 10
    )
    with APyFloatAccumulatorContext(
        5, 10, dot_size=2, accumulators=5, reduction="tree"
    ):
        assert (a @ b).is_identical(expected)
