import random

import pytest

from apytypes import APyFloat, APyFloatQuantizationContext
from apytypes import QuantizationMode as Q
from apytypes._apytypes import _fma


def _integer(x: APyFloat) -> tuple[int, int]:
    """Signed integer and binary scale of a finite input."""
    n = x.man + ((x.exp != 0) << x.man_bits)
    return -n if x.sign else n, max(1, x.exp) - x.bias - x.man_bits


def _reference(a: APyFloat, b: APyFloat, c: APyFloat, dst: APyFloat, mode: Q):
    """Align in unbounded Python integers, then round the exact sum once."""
    x, xe = _integer(a)
    y, ye = _integer(b)
    z, ze = _integer(c)
    scale = min(xe + ye, ze)
    total = ((x * y) << (xe + ye - scale)) + (z << (ze - scale))
    sign = total < 0
    if not total:
        sign = c.sign if (a.sign != b.sign) == c.sign else mode == Q.TO_NEG

    bits = dst.man_bits
    exp = max(1, abs(total).bit_length() - 1 + scale + dst.bias) if total else 1
    shift = exp - dst.bias - bits - scale
    unit = 1 << max(0, shift)
    man, remainder = divmod(abs(total) << max(0, -shift), unit)
    if mode == Q.JAM or (mode == Q.JAM_UNBIASED and remainder):
        man |= 1
    elif mode in (Q.TO_AWAY, Q.TO_NEG, Q.TO_POS):
        man += bool(remainder) and (mode == Q.TO_AWAY or sign == (mode == Q.TO_NEG))
    elif mode not in (Q.TO_ZERO, Q.TRN_MAG, Q.JAM_UNBIASED):
        tie_up = mode in (
            Q.TIES_AWAY,
            Q.TIES_NEG if sign else Q.TIES_POS,
            Q.TIES_EVEN if man % 2 else Q.TIES_ODD,
        )
        man += 2 * remainder > unit or (2 * remainder == unit and tie_up)

    if man >= 2 << bits:
        man >>= 1
        exp += 1
    if man < 1 << bits:
        exp = 0
    maximum = (1 << dst.exp_bits) - 1
    if exp >= maximum:
        saturate = mode in (
            Q.TO_ZERO,
            Q.JAM,
            Q.JAM_UNBIASED,
            Q.TO_POS if sign else Q.TO_NEG,
        )
        exp, man = (maximum - 1, (1 << bits) - 1) if saturate else (maximum, 0)
    return APyFloat(sign, exp, man % (1 << bits), dst.exp_bits, bits, dst.bias)


@pytest.mark.parametrize(
    "mode", [m for m in Q if m not in (Q.STOCH_EQUAL, Q.STOCH_WEIGHTED)]
)
def test_fma_integer_reference(mode: Q):
    rng = random.Random(9173)

    def finite(width: int):
        bits = rng.choice([1, 2, 5, 23, 52, 60, 61])
        return APyFloat(
            rng.randrange(2),
            rng.randrange((1 << width) - 1),
            rng.getrandbits(bits),
            width,
            bits,
            rng.randrange(1 << width),
        )

    with APyFloatQuantizationContext(mode):
        for width in (3, 5, 10):
            for _ in range(250):
                a, b, c, dst = (finite(width) for _ in range(4))
                result = _fma(a, b, c, dst)
                expected = _reference(a, b, c, dst, mode)
                assert result.is_identical(expected), (a, b, c, result, expected)


def test_fma_cancellation():
    # (1 + 2**-61) * (1 - 2**-61) - 1 = -2**-122.
    a = APyFloat(0, 127, 1, 8, 61)
    b = APyFloat(0, 126, (1 << 61) - 2, 8, 61)
    one = APyFloat(0, 127, 0, 8, 61)
    assert _fma(a, b, -one, one).is_identical(APyFloat(1, 5, 0, 8, 61))


def test_fma_range_boundaries():
    largest = APyFloat(0, 14, 7, 4, 3)
    two = APyFloat(0, 8, 0, 4, 3)
    assert _fma(largest, two, -largest, largest).is_identical(largest)
    # Half a subnormal ulp added to the largest subnormal rounds to normal.
    tiny = APyFloat(0, 0, 1, 4, 3)
    half = APyFloat(0, 6, 0, 4, 3)
    sub = APyFloat(0, 0, 7, 4, 3)
    assert _fma(tiny, half, sub, tiny).is_identical(APyFloat(0, 1, 0, 4, 3))


def test_fma_tie_without_explicit_mantissa():
    one = APyFloat(0, 7, 0, 4, 0)
    half = APyFloat(0, 6, 0, 4, 0)
    two = APyFloat(0, 8, 0, 4, 0)
    with APyFloatQuantizationContext(Q.TIES_EVEN):
        assert _fma(one, one, half, one).is_identical(two)
    with APyFloatQuantizationContext(Q.TIES_ODD):
        assert _fma(one, one, half, one).is_identical(one)


def test_fma_extreme_exponent_gaps():
    tiny = APyFloat(0, 0, 1, 30, 61)
    one = APyFloat(0, 7, 0, 4, 3)
    halfway = APyFloat(0, 7, 1, 4, 4)
    above = APyFloat(0, 7, 1, 4, 3)
    below = APyFloat(0, 6, 7, 4, 3)
    assert _fma(halfway, one, tiny, one).is_identical(above)
    assert _fma(tiny, -tiny, halfway, one).is_identical(one)
    with APyFloatQuantizationContext(Q.TO_ZERO):
        assert _fma(-tiny, tiny, one, one).is_identical(below)
    with APyFloatQuantizationContext(Q.TO_POS):
        assert _fma(one, one, tiny, one).is_identical(above)


def test_fma_special_values():
    zero = APyFloat(0, 0, 0, 4, 3)
    one = APyFloat(0, 7, 0, 4, 3)
    inf = APyFloat(0, 15, 0, 4, 3)
    nan = APyFloat(0, 15, 1, 4, 3)
    largest = APyFloat(0, 14, 7, 4, 3)
    for args in [
        (inf, zero, one),
        (zero, inf, inf),
        (inf, one, -inf),
        (nan, one, inf),
        (one, nan, one),
        (one, one, nan),
    ]:
        assert _fma(*args, one).is_nan
    assert _fma(largest, largest, -inf, one).is_identical(-inf)
    assert _fma(-inf, -one, inf, one).is_identical(inf)
    assert _fma(-zero, one, -zero, one).is_identical(-zero)
    assert _fma(-one, zero, zero, one).is_identical(zero)
    assert _fma(one, one, -one, one).is_identical(zero)
    with APyFloatQuantizationContext(Q.TO_NEG):
        assert _fma(one, one, -one, one).is_identical(-zero)
        assert _fma(one, zero, zero, one).is_identical(zero)
    with APyFloatQuantizationContext(Q.JAM):
        assert _fma(one, one, -one, one).is_identical(APyFloat(0, 0, 1, 4, 3))


@pytest.mark.parametrize(
    ("mode", "expected"), [(Q.STOCH_EQUAL, 2000), (Q.STOCH_WEIGHTED, 1000)]
)
def test_fma_stochastic(mode: Q, expected: int):
    one = APyFloat(0, 7, 0, 4, 3)
    quarter_ulp = APyFloat(0, 2, 0, 4, 3)
    with APyFloatQuantizationContext(mode, seed=17):
        rounded = [_fma(one, one, quarter_ulp, one).man for _ in range(4000)]
    assert set(rounded) == {0, 1}
    assert abs(sum(rounded) - expected) < 150


def test_fma_weighted_low_bits():
    # Match the first 64 discarded bits to the complemented first mt19937_64
    # draw. The next four bits must then decide the result, not a sticky flag.
    threshold = (1 << 64) - 1 - 14514284786278117030
    one = APyFloat(0, 7, 0, 4, 2)
    b = APyFloat(0, 127, threshold >> 5, 8, 61)
    for tail, expected in [(1, 0), (15, 1)]:
        c = APyFloat(0, 0, ((threshold & 31) << 4) + tail, 7, 9, 62)
        with APyFloatQuantizationContext(Q.STOCH_WEIGHTED, seed=5489):
            assert _fma(one, b, c, one).man == expected
