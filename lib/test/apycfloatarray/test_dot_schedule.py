import pytest

from apytypes import (
    APyCFloat,
    APyCFloatArray,
    APyFloat,
    APyFloatAccumulatorContext,
    APyFloatArray,
    DotSize,
    QuantizationMode,
)


def test_complex_fma_rounds_each_component_once():
    # Each partial product overflows binary16. Fusing two real FMAs in
    # sequence would already lose the cancellation in the first component.
    h = 2**15
    x = APyCFloatArray.from_complex([complex(h, h)], 5, 10)
    y = APyCFloatArray.from_complex([2 + 2j], 5, 10)
    z = APyCFloatArray.from_complex([2 - 2j], 5, 10)
    assert (x @ y).real.is_nan
    assert (x @ z).imag.is_nan
    with APyFloatAccumulatorContext(5, 10, dot_size=DotSize.FMA):
        assert (x @ y).real == 0
        assert (x @ y).imag.is_inf
        assert (x @ z).real.is_inf
        assert (x @ z).imag == 0
    assert (x @ y).real.is_nan


def test_complex_group_includes_incoming_sum():
    h = 2**15
    a = APyCFloatArray.from_complex([complex(h, -h), 0, -h, 0], 5, 10)
    b = APyCFloatArray.from_complex([1, 0, 2 - 2j, 0], 5, 10)
    with APyFloatAccumulatorContext(5, 10, dot_size=2):
        assert (a @ b).is_identical(APyCFloat.from_complex(complex(-h, h), 5, 10))


@pytest.mark.parametrize("bits", [10, 61])
@pytest.mark.parametrize("width", [None, "fma", 2, "full"])
def test_complex_wide_accumulator(bits, width):
    a = APyCFloatArray.from_complex([1 + 1j, 0, 2**-63, 0], 8, bits)
    b = APyCFloatArray.from_complex([1, 1, 1 - 1j, 1], 8, bits)
    with APyFloatAccumulatorContext(
        8,
        61,
        dot_size=width,
        accumulators=5,
        reduction="tree",
        quantization=QuantizationMode.TO_POS,
    ):
        result = a @ b
    assert result.real.is_identical(APyFloat(0, 127, 1, 8, 61))
    assert result.imag.is_identical(APyFloat(0, 127, 0, 8, 61))


def test_complex_full_sparse_cancellation():
    h = 2**900
    t = 2**-900
    x = APyCFloatArray.from_complex(
        [complex(h, h), complex(t, -t), complex(-h, -h)], 11, 61
    )
    y = APyCFloatArray.from_complex([complex(h, -h), 1 + 2j, complex(h, -h)], 11, 61)
    with APyFloatAccumulatorContext(11, 61, dot_size=DotSize.FULL):
        assert (x @ y).is_identical(APyCFloat.from_complex(complex(3 * t, t), 11, 61))


def test_complex_group_special_values():
    inf = float("inf")
    x = APyCFloatArray.from_complex([complex(inf, 1), complex(-inf, 1)], 5, 10)
    y = APyCFloatArray.from_complex([1 + 1j, 1 - 1j], 5, 10)
    with APyFloatAccumulatorContext(5, 10, dot_size="full"):
        result = x @ y
        assert result.real.is_nan
        assert result.imag.is_inf
        assert not result.imag.sign
        # Infinity times zero is invalid only in the component using that product.
        result = x[:1] @ APyCFloatArray.from_complex([1j], 5, 10)
        assert result.real.is_nan
        assert result.imag.is_inf


def test_complex_empty_and_signed_zero():
    empty = APyCFloatArray.from_complex([], 5, 10)
    x = APyCFloatArray.from_complex([1 + 1j, -1 - 1j], 5, 10)
    y = APyCFloatArray.from_complex([1, 1], 5, 10)
    with APyFloatAccumulatorContext(
        5, 10, dot_size="full", quantization=QuantizationMode.TO_NEG
    ):
        result = x @ y
        assert result.real.sign
        assert result.imag.sign
        assert result == 0
        result = empty @ empty
        assert not result.real.sign
        assert not result.imag.sign
        assert result == 0


@pytest.mark.parametrize(
    "mode", [QuantizationMode.STOCH_EQUAL, QuantizationMode.STOCH_WEIGHTED]
)
def test_complex_stochastic_component_order(mode):
    x = APyCFloatArray.from_complex([14 + 5j, 7 - 3j], 5, 10)
    y = APyCFloatArray.from_complex([3 + 2j, 4 + 1j], 5, 10)
    # Expand the exact real and imaginary expressions independently.
    lhs = APyFloatArray.from_float([14, 5, 7, -3], 5, 10)
    real = APyFloatArray.from_float([3, -2, 4, -1], 5, 10)
    imag = APyFloatArray.from_float([2, 3, 1, 4], 5, 10)
    ctx = APyFloatAccumulatorContext(8, 3, dot_size="full", quantization=mode, seed=7)
    with ctx:
        results = [x @ y for _ in range(32)]
    assert len({r.real.man for r in results}) == 2
    assert len({r.imag.man for r in results}) == 2
    with ctx:
        for result in results:
            assert result.real.is_identical(lhs @ real)
            assert result.imag.is_identical(lhs @ imag)


@pytest.mark.parametrize("width", [None, 1, 2, "full"])
def test_complex_stochastic_matrix_order(width):
    a = APyCFloatArray.from_complex([[17 + 3j, 3j, -5, 7, 9j]] * 4, 5, 10)
    b = APyCFloatArray.from_complex([[5, 7j, 11 - 1j, 1, 3]] * 5, 5, 10).T
    ctx = APyFloatAccumulatorContext(
        8,
        3,
        dot_size=width,
        accumulators=3,
        reduction="tree",
        quantization=QuantizationMode.STOCH_WEIGHTED,
        seed=23,
    )
    with ctx:
        result = a @ b
    with ctx:
        for i in range(4):
            for j in range(5):
                assert result[i, j].is_identical(a[i] @ b[:, j])


def test_complex_threaded_matmul():
    h = 2**15
    a = APyCFloatArray.from_complex([[h, -h] * 63 + [i, 1j] for i in range(128)], 5, 10)
    b = APyCFloatArray.from_complex(
        [[2 + 2j] * 126 + [1, j] for j in range(128)], 5, 10
    ).T
    expected = APyCFloatArray.from_complex(
        [[complex(i, j) for j in range(128)] for i in range(128)], 5, 10
    )
    with APyFloatAccumulatorContext(
        5, 10, dot_size=2, accumulators=5, reduction="tree"
    ):
        assert (a @ b).is_identical(expected)
