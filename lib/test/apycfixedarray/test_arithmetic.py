import math

import pytest

from apytypes import APyCFixed, APyCFixedArray, APyFixed, APyFixedArray, fx


def test_division_reuses_prepared_real_divisor():
    bits = 193
    # Vary the significant length and normalization shift between elements.
    divisors = [-(2**140 + 7), 3, 2**80 + 1, -(2**192), 2**153 - 5]
    values = [(2**131 + i, -17 - i) for i in range(len(divisors))]
    x = APyCFixedArray(values, bits=bits, int_bits=bits)
    y = APyFixedArray(divisors, bits=bits, int_bits=bits)

    def quotient(value, den):
        magnitude = (abs(value) << bits) // abs(den)
        return -magnitude if (value < 0) != (den < 0) else magnitude

    def expected(denominators):
        return APyCFixedArray(
            [
                (quotient(a, d), quotient(b, d))
                for (a, b), d in zip(values, denominators)
            ],
            bits=2 * bits + 1,
            int_bits=bits + 1,
        )

    scalar = y[0]
    assert (x / y).is_identical(expected(divisors))
    assert (x / scalar).is_identical(expected([divisors[0]] * len(values)))
    assert (x[0] / scalar).is_identical(expected(divisors)[0])
    assert y.is_identical(APyFixedArray(divisors, bits=bits, int_bits=bits))
    assert scalar.is_identical(y[0])


# Exercise one- and two-limb quotients in the wide path for both limb sizes.
@pytest.mark.parametrize("bits", [11, 21, 22, 42, 64, 65, 128, 193, 512])
def test_division_signed_denominator_squares(bits: int):
    limit = 1 << (bits - 1)
    a, b = limit - 1, -limit
    divisors = [(-limit, -limit), (-1, 0), (0, -limit), (a, -a), (-a, 1)]
    x = APyCFixedArray([(a, b)] * len(divisors), bits=bits, int_bits=bits)
    y = APyCFixedArray(divisors, bits=bits, int_bits=bits)

    def quotient(p, den):
        magnitude = (abs(p) << bits) // den
        return -magnitude if p < 0 else magnitude

    expected = []
    for c, d in divisors:
        den = c * c + d * d
        expected.append((quotient(a * c + b * d, den), quotient(b * c - a * d, den)))
    result = APyCFixedArray(expected, bits=2 * bits + 1, int_bits=bits + 1)
    assert (x / y).is_identical(result)
    assert (x[0] / y[0]).is_identical(result[0])
    for i, value in enumerate(expected):
        assert (x / y[i]).is_identical(
            APyCFixedArray(
                [value] * len(divisors), bits=result.bits, int_bits=result.int_bits
            )
        )


def test_wide_add_sub_partial_block():
    # Cross multiple scratch blocks and finish with a partial one.
    n = 2051
    a = APyCFixedArray([(i, -i) for i in range(n)], bits=64, int_bits=60)
    b = APyCFixedArray([(-i, i + 1) for i in range(n)], bits=96, int_bits=96)
    for sign, result in [(1, a + b), (-1, a - b)]:
        expected = [(i - sign * (i << 4), -i + sign * ((i + 1) << 4)) for i in range(n)]
        assert result.is_identical(APyCFixedArray(expected, int_bits=97, frac_bits=4))


@pytest.mark.parametrize(
    ("m", "n"),
    [
        (32, 31),
        (33, 7),
        (33, 30),
        (65, 8),
        (65, 65),
        (127, 127),
        (128, 128),
        (191, 63),
    ],
)
def test_signed_complex_product_limb_boundaries(m: int, n: int):
    a, b = 1 << (m - 1), 1 << (n - 1)
    lhs = [(-a, -a), (-a, a - 1), (a - 1, -a), (0, -1)]
    rhs = [(-b, -b), (b - 1, -b), (-b, b - 1), (-1, 0)]
    x = APyCFixedArray(lhs, bits=m, int_bits=7)
    y = APyCFixedArray(rhs, bits=n, int_bits=3)
    products = [(u * s - v * t, u * t + v * s) for (u, v), (s, t) in zip(lhs, rhs)]
    expected = APyCFixedArray(products, bits=m + n + 1, int_bits=11)
    assert (x * y).is_identical(expected)
    assert (x[0] * y[0]).is_identical(expected[0])
    dot = APyCFixed(tuple(map(sum, zip(*products))), bits=m + n + 3, int_bits=13)
    assert (x @ y).is_identical(dot)
    assert (y @ x).is_identical(dot)

    # A fold overwrites its accumulator. Both components must use the old value.
    acc_re, acc_im = 1, 0
    partials = []
    for u, v in lhs:
        acc_re, acc_im = acc_re * u - acc_im * v, acc_re * v + acc_im * u
        partials.append((acc_re, acc_im))
    integers = APyCFixedArray(lhs, bits=m, int_bits=m)
    width = 4 * (m - 1) + 4
    assert integers.prod().is_identical(
        APyCFixed(partials[-1], bits=width, int_bits=width)
    )
    assert integers.cumprod().is_identical(
        APyCFixedArray(partials, bits=width, int_bits=width)
    )


@pytest.mark.parametrize(
    ("m", "n"), [(31, 32), (33, 30), (30, 33), (65, 8), (8, 65), (128, 128)]
)
def test_complex_real_products(m: int, n: int):
    a, b = 1 << (m - 1), 1 << (n - 1)
    lhs = [(-a, a - 1), (a - 1, -a), (-1, 0), (0, 1), (1, -1)]
    rhs = [b - 1, -b, 1, -1, 0]
    x = APyCFixedArray(lhs, bits=m, int_bits=7)
    y = APyFixedArray(rhs, bits=n, int_bits=3)
    products = [(u * k, v * k) for (u, v), k in zip(lhs, rhs)]
    assert (x * y).is_identical(APyCFixedArray(products, bits=m + n, int_bits=10))
    dot = APyCFixed(tuple(map(sum, zip(*products))), bits=m + n + 3, int_bits=13)
    assert (x @ y).is_identical(dot)
    assert (y @ x).is_identical(dot)
    products = [(u * rhs[0], v * rhs[0]) for u, v in lhs]
    assert (x * y[0]).is_identical(APyCFixedArray(products, bits=m + n, int_bits=10))


def test_prod():
    # Single limb
    a = APyCFixedArray.from_complex(
        [1, 2 + 1j, 3 + 3j, -4 + 1j, 5 - 2j, 6 - 3j], int_bits=6, frac_bits=0
    )
    assert a.prod().is_identical(
        APyCFixed.from_float(-1395 - 225j, bits=35, int_bits=35)
    )

    # Multi limb
    b = APyCFixedArray.from_complex(
        [1, 2 + 1j, 3 + 3j, -4 + 1j, 5 - 2j, 6 - 3j], int_bits=15, frac_bits=0
    )
    assert b.prod().is_identical(
        APyCFixed.from_float(-1395 - 225j, bits=89, int_bits=89)
    )


def test_add_python_int():
    # A conversion through double would lose the low bit.
    n = 2**53 + 1
    a = APyCFixedArray([(1, -3), (-2, 1)], int_bits=56, frac_bits=1)
    expected = APyCFixedArray(
        [(1 + 2 * n, -3), (-2 + 2 * n, 1)], int_bits=57, frac_bits=1
    )
    assert (a + n).is_identical(expected)


def test_arithmetic_float():
    a = APyCFixedArray.from_complex(
        [1, 2 + 1j, 3 + 3j, -4 + 1j, 5 - 2j, 6 - 3j], int_bits=6, frac_bits=0
    )
    assert (a + 1.0).is_identical(
        APyCFixedArray.from_complex(
            [2, 3 + 1j, 4 + 3j, -3 + 1j, 6 - 2j, 7 - 3j], int_bits=7, frac_bits=0
        )
    )
    assert (1.0 + a).is_identical(
        APyCFixedArray.from_complex(
            [2, 3 + 1j, 4 + 3j, -3 + 1j, 6 - 2j, 7 - 3j], int_bits=7, frac_bits=0
        )
    )


@pytest.mark.parametrize("frac_bits", range(10, 68))
def test_array_multiplication_with_different_frac_bits(frac_bits: int):
    v1 = 1 / 3 + 1j * math.pi
    v2 = math.pi + 1j / 7
    v3 = -math.pi - 1j * math.sqrt(2)
    v4 = -23 / 11 + 1j * 5 / 13
    a = fx(v1, int_bits=3, frac_bits=frac_bits)
    b = fx(v2, int_bits=3, frac_bits=frac_bits)
    c = fx(v3, int_bits=3, frac_bits=frac_bits)
    d = fx(v4, int_bits=3, frac_bits=frac_bits)

    av = APyCFixedArray.from_complex([v1, v2, v3, v4], int_bits=3, frac_bits=frac_bits)
    bv = APyCFixedArray.from_complex([v4, v1, v2, v3], int_bits=3, frac_bits=frac_bits)
    res = av * bv
    assert res[0].is_identical(a * d)
    assert res[1].is_identical(b * a)
    assert res[2].is_identical(c * b)
    assert res[3].is_identical(d * c)


@pytest.mark.parametrize("frac_bits", range(10, 68))
def test_array_multiplication_with_different_frac_bits_and_int_bit_offset(
    frac_bits: int,
):
    v1 = 1 / 3 + 1j * math.pi
    v2 = math.pi + 1j / 7
    v3 = -math.pi - 1j * math.sqrt(2)
    v4 = -23 / 11 + 1j * 5 / 13
    a = fx(v1, int_bits=3, frac_bits=frac_bits)
    b = fx(v2, int_bits=3, frac_bits=frac_bits)
    c = fx(v3, int_bits=3, frac_bits=frac_bits)
    d = fx(v4, int_bits=3, frac_bits=frac_bits)

    al = fx(v1, int_bits=3, frac_bits=frac_bits + 20)
    bl = fx(v2, int_bits=3, frac_bits=frac_bits + 20)
    cl = fx(v3, int_bits=3, frac_bits=frac_bits + 20)
    dl = fx(v4, int_bits=3, frac_bits=frac_bits + 20)

    av = APyCFixedArray.from_complex([v1, v2, v3, v4], int_bits=3, frac_bits=frac_bits)
    bv = APyCFixedArray.from_complex(
        [v4, v1, v2, v3], int_bits=3, frac_bits=frac_bits + 20
    )
    res = av * bv
    assert res[0].is_identical(a * dl)
    assert res[1].is_identical(b * al)
    assert res[2].is_identical(c * bl)
    assert res[3].is_identical(d * cl)

    res = bv * av
    assert res[0].is_identical(a * dl)
    assert res[1].is_identical(b * al)
    assert res[2].is_identical(c * bl)
    assert res[3].is_identical(d * cl)


@pytest.mark.parametrize("frac_bits", range(10, 68))
def test_scalar_array_multiplication_with_different_frac_bits(frac_bits: int):
    v1 = 1 / 3 + 1j * math.pi
    v2 = math.pi + 1j / 7
    v3 = -math.pi - 1j * math.sqrt(2)
    v4 = -23 / 11 + 1j * 5 / 13
    a = fx(v1, int_bits=3, frac_bits=frac_bits)
    b = fx(v2, int_bits=3, frac_bits=frac_bits)
    c = fx(v3, int_bits=3, frac_bits=frac_bits)
    d = fx(v4, int_bits=3, frac_bits=frac_bits)

    av = APyCFixedArray.from_complex([v1, v2, v3, v4], int_bits=3, frac_bits=frac_bits)
    res = b * av

    assert res[0].is_identical(b * a)
    assert res[1].is_identical(b * b)
    assert res[2].is_identical(b * c)
    assert res[3].is_identical(b * d)


@pytest.mark.parametrize("frac_bits", range(10, 68))
def test_scalar_array_multiplication_with_different_frac_bits_and_int_bit_offset(
    frac_bits: int,
):
    v1 = 1 / 3 + 1j * math.pi
    v2 = math.pi + 1j / 7
    v3 = -math.pi - 1j * math.sqrt(2)
    v4 = -23 / 11 + 1j * 5 / 13
    a = fx(v1, int_bits=3, frac_bits=frac_bits)
    b = fx(v2, int_bits=3, frac_bits=frac_bits)
    c = fx(v3, int_bits=3, frac_bits=frac_bits)
    d = fx(v4, int_bits=3, frac_bits=frac_bits)

    bl = fx(v2, int_bits=3, frac_bits=frac_bits + 20)

    av = APyCFixedArray.from_complex([v1, v2, v3, v4], int_bits=3, frac_bits=frac_bits)
    res = bl * av

    assert res[0].is_identical(bl * a)
    assert res[1].is_identical(bl * b)
    assert res[2].is_identical(bl * c)
    assert res[3].is_identical(bl * d)


def test_unary_arith():
    a = APyCFixedArray.from_complex(
        [1, 2 + 1j, 3 + 3j, -4 + 1j, 5 - 2j, 6 - 3j], int_bits=6, frac_bits=0
    )
    nega = APyCFixedArray.from_complex(
        [-1, -2 - 1j, -3 - 3j, 4 - 1j, -5 + 2j, -6 + 3j], int_bits=7, frac_bits=0
    )
    assert (-a).is_identical(nega)
    assert (+a).is_identical(a)


def test_arithmetic_with_apyfixed():
    a = APyCFixedArray.from_complex([1 + 2j, -4, 3.5 - 2j], int_bits=7, frac_bits=3)
    b = APyFixed.from_float(3.0, int_bits=5, frac_bits=0)
    assert (a + b).is_identical(
        APyCFixedArray.from_complex([4 + 2j, -1, 6.5 - 2j], int_bits=8, frac_bits=3)
    )
    assert (a - b).is_identical(
        APyCFixedArray.from_complex([-2 + 2j, -7, 0.5 - 2j], int_bits=8, frac_bits=3)
    )
    assert (a * b).is_identical(
        APyCFixedArray.from_complex([3 + 6j, -12, 10.5 - 6j], int_bits=12, frac_bits=3)
    )
    assert (a / b).is_identical(
        APyCFixedArray([(85, 170), (65195, 0), (298, 65366)], int_bits=8, frac_bits=8)
    )
    assert (b + a).is_identical(a + b)
    assert (b * a).is_identical(a * b)
    assert (b - a).is_identical((-(a - b)).cast(int_bits=8, frac_bits=3))
    assert (b / a).is_identical(
        APyCFixedArray([(76, 65383), (65440, 0), (82, 47)], int_bits=9, frac_bits=7)
    )

    np = pytest.importorskip("numpy")
    assert np.all(a != b)
    assert np.all(b != a)
    assert not (np.all(a == b))
    assert not (np.all(b == a))


def test_arithmetic_with_apyfixedarray():
    a = APyCFixedArray.from_complex([1 + 2j, -4, 3.5 - 2j], int_bits=7, frac_bits=3)
    b = APyFixedArray.from_float([3.0, -1.0, 4.0], int_bits=5, frac_bits=0)
    assert (a + b).is_identical(
        APyCFixedArray.from_complex([4 + 2j, -5, 7.5 - 2j], int_bits=8, frac_bits=3)
    )
    assert (a - b).is_identical(
        APyCFixedArray.from_complex([-2 + 2j, -3, -0.5 - 2j], int_bits=8, frac_bits=3)
    )
    assert (a * b).is_identical(
        APyCFixedArray.from_complex([3 + 6j, 4, 14 - 8j], int_bits=12, frac_bits=3)
    )
    assert (a / b).is_identical(
        APyCFixedArray([(85, 170), (1024, 0), (224, 65408)], int_bits=8, frac_bits=8)
    )
    assert (b + a).is_identical(a + b)
    assert (b * a).is_identical(a * b)
    assert (b - a).is_identical((-(a - b)).cast(int_bits=8, frac_bits=3))
    assert (b / a).is_identical(
        APyCFixedArray([(76, 65383), (32, 0), (110, 63)], int_bits=9, frac_bits=7)
    )

    np = pytest.importorskip("numpy")
    assert np.all(a != b)
    assert np.all(b != a)
    assert not (np.all(a == b))
    assert not (np.all(b == a))


@pytest.mark.parametrize("int_bits_1", [10, 20, 30, 34, 50, 100, 300])
@pytest.mark.parametrize("int_bits_2", [10, 20, 30, 34, 50, 100, 300])
def test_arrays_raises_on_zero_div(int_bits_1: int, int_bits_2: int):
    a = APyCFixedArray.from_complex([0.0, 1.0, 2.0], int_bits=int_bits_1, frac_bits=0)
    b = APyCFixedArray.from_complex([0.0, 0.0, 1.0], int_bits=int_bits_2, frac_bits=0)
    with pytest.raises(ZeroDivisionError):
        _ = a / b
    with pytest.raises(ZeroDivisionError):
        _ = b / a

    a = APyCFixedArray.from_complex([0.0, 1.0, 2.0], int_bits=int_bits_1, frac_bits=0)
    b = APyFixedArray.from_float([0.0, 1.0, 0.0], int_bits=int_bits_2, frac_bits=0)
    with pytest.raises(ZeroDivisionError):
        _ = a / b
    with pytest.raises(ZeroDivisionError):
        _ = b / a

    a = APyCFixedArray.from_complex([0.0, 1.0, 2.0], int_bits=int_bits_1, frac_bits=0)
    b = APyCFixed.from_complex(0.0, int_bits=int_bits_2, frac_bits=0)
    with pytest.raises(ZeroDivisionError):
        _ = a / b
    with pytest.raises(ZeroDivisionError):
        _ = b / a

    a = APyCFixedArray.from_complex([0.0, 1.0, 2.0], int_bits=int_bits_1, frac_bits=0)
    b = APyFixed.from_float(0.0, int_bits=int_bits_2, frac_bits=0)
    with pytest.raises(ZeroDivisionError):
        _ = a / b
    with pytest.raises(ZeroDivisionError):
        _ = b / a


@pytest.mark.parametrize("bits", range(10, 200, 10))
def test_array_scalar_multiplication_with_different_bits(bits: int):
    a = APyCFixedArray([(1, 1), (2, -2), (-3, 5)], bits=8, frac_bits=2)
    b = APyCFixed((-1, 1), bits=bits, frac_bits=2)

    assert (a * b).is_identical(
        APyCFixedArray([(-2, 0), (0, 4), (-2, -8)], bits=bits + 9, frac_bits=4)
    )

    assert (b * a).is_identical(
        APyCFixedArray([(-2, 0), (0, 4), (-2, -8)], bits=bits + 9, frac_bits=4)
    )

    a = APyCFixedArray([(1, 1), (2, -2), (-3, 5)], bits=bits, frac_bits=2)
    b = APyCFixed((-1, 1), bits=8, frac_bits=2)

    assert (a * b).is_identical(
        APyCFixedArray([(-2, 0), (0, 4), (-2, -8)], bits=bits + 9, frac_bits=4)
    )

    assert (b * a).is_identical(
        APyCFixedArray([(-2, 0), (0, 4), (-2, -8)], bits=bits + 9, frac_bits=4)
    )


def test_single_limb_division_just_below_integer():
    # The scaled real numerator equals 4463617 * (100000**2 + 1) - 1.
    # Binary64 division rounds up to 4463617; fixed-point must truncate.
    num = (212841, 84458)
    den = (100000, 1)
    nums = APyCFixedArray([num, (-num[0], -num[1]), num], bits=21, frac_bits=0)
    dens = APyCFixedArray([den, den, den], bits=21, frac_bits=0)
    signed_dens = APyCFixedArray([den, (-den[0], -den[1]), den], bits=21, frac_bits=0)
    expected = APyCFixedArray(
        [(4463616, 1771167), (-4463616, -1771167), (4463616, 1771167)],
        int_bits=22,
        frac_bits=21,
    )
    assert (nums / dens).is_identical(expected)
    assert (nums / APyCFixed(den, bits=21, frac_bits=0)).is_identical(expected)
    assert (APyCFixed(num, bits=21, frac_bits=0) / signed_dens).is_identical(expected)


@pytest.mark.parametrize("frac_bits", range(10, 200, 10))
def test_array_scalar_division_with_different_bits(frac_bits: int):
    a1 = fx(math.pi, 4, frac_bits, force_complex=True)
    a2 = fx(1j * math.sqrt(2), 4, frac_bits, force_complex=True)
    a3 = fx(5 - 1j * 5, 4, frac_bits, force_complex=True)
    a = fx([math.pi, 1j * math.sqrt(2), 5 - 1j * 5], 4, frac_bits, force_complex=True)
    b = fx(3 + 1j * 4 / 7, 4, frac_bits)
    res = a / b
    assert (res[0]).is_identical(a1 / b)
    assert (res[1]).is_identical(a2 / b)
    assert (res[2]).is_identical(a3 / b)

    res = b / a
    assert (res[0]).is_identical(b / a1)
    assert (res[1]).is_identical(b / a2)
    assert (res[2]).is_identical(b / a3)


@pytest.mark.parametrize("frac_bits", range(5, 200, 5))
def test_array_scalar_division_with_different_bits_in_numerator(frac_bits: int):
    a1 = fx(math.pi, 4, frac_bits, force_complex=True)
    a2 = fx(1j * math.sqrt(2), 4, frac_bits, force_complex=True)
    a3 = fx(5 - 1j * 5, 4, frac_bits, force_complex=True)
    a = fx([math.pi, 1j * math.sqrt(2), 5 - 1j * 5], 4, frac_bits, force_complex=True)
    b = fx(3 + 1j * 4 / 7, 4, 4)
    res = a / b
    assert (res[0]).is_identical(a1 / b)
    assert (res[1]).is_identical(a2 / b)
    assert (res[2]).is_identical(a3 / b)

    res = b / a
    assert (res[0]).is_identical(b / a1)
    assert (res[1]).is_identical(b / a2)
    assert (res[2]).is_identical(b / a3)

    b = fx(3 + 1j * 4 / 7, 4, 10)
    res = a / b
    assert (res[0]).is_identical(a1 / b)
    assert (res[1]).is_identical(a2 / b)
    assert (res[2]).is_identical(a3 / b)

    res = b / a
    assert (res[0]).is_identical(b / a1)
    assert (res[1]).is_identical(b / a2)
    assert (res[2]).is_identical(b / a3)

    b = fx(3 + 1j * 4 / 7, 4, 29)
    res = a / b
    assert (res[0]).is_identical(a1 / b)
    assert (res[1]).is_identical(a2 / b)
    assert (res[2]).is_identical(a3 / b)

    res = b / a
    assert (res[0]).is_identical(b / a1)
    assert (res[1]).is_identical(b / a2)
    assert (res[2]).is_identical(b / a3)

    b = fx(3 + 1j * 4 / 7, 4, 63)
    res = a / b
    assert (res[0]).is_identical(a1 / b)
    assert (res[1]).is_identical(a2 / b)
    assert (res[2]).is_identical(a3 / b)

    res = b / a
    assert (res[0]).is_identical(b / a1)
    assert (res[1]).is_identical(b / a2)
    assert (res[2]).is_identical(b / a3)


@pytest.mark.parametrize("frac_bits", range(10, 200, 10))
def test_array_division_with_different_bits(frac_bits: int):
    a1 = fx(math.pi, 4, frac_bits, force_complex=True)
    a2 = fx(1j * math.sqrt(2), 4, frac_bits, force_complex=True)
    a3 = fx(5 - 1j * 5, 4, frac_bits, force_complex=True)
    a = fx([math.pi, 1j * math.sqrt(2), 5 - 1j * 5], 4, frac_bits, force_complex=True)
    b1 = fx(3 + 1j * 4 / 7, 4, frac_bits, force_complex=True)
    b2 = fx(-3 - 1j * 4 / 9, 4, frac_bits, force_complex=True)
    b3 = fx(3 / 7 - 1j * 4 / 13, 4, frac_bits, force_complex=True)
    b = fx(
        [3 + 1j * 4 / 7, -3 - 1j * 4 / 9, 3 / 7 - 1j * 4 / 13],
        4,
        frac_bits,
        force_complex=True,
    )
    res = a / b
    assert (res[0]).is_identical(a1 / b1)
    assert (res[1]).is_identical(a2 / b2)
    assert (res[2]).is_identical(a3 / b3)

    res = b / a
    assert (res[0]).is_identical(b1 / a1)
    assert (res[1]).is_identical(b2 / a2)
    assert (res[2]).is_identical(b3 / a3)


@pytest.mark.parametrize("frac_bits", range(10, 200, 5))
def test_array_division_with_different_bits_in_numerator(frac_bits: int):
    a1 = fx(math.pi, 4, frac_bits, force_complex=True)
    a2 = fx(1j * math.sqrt(2), 4, frac_bits, force_complex=True)
    a3 = fx(5 - 1j * 5, 4, frac_bits, force_complex=True)
    a = fx([math.pi, 1j * math.sqrt(2), 5 - 1j * 5], 4, frac_bits, force_complex=True)
    b1 = fx(3 + 1j * 4 / 7, 4, 4, force_complex=True)
    b2 = fx(-3 - 1j * 4 / 9, 4, 4, force_complex=True)
    b3 = fx(3 / 7 - 1j * 4 / 13, 4, 4, force_complex=True)
    b = fx(
        [3 + 1j * 4 / 7, -3 - 1j * 4 / 9, 3 / 7 - 1j * 4 / 13],
        4,
        4,
        force_complex=True,
    )
    res = a / b
    assert (res[0]).is_identical(a1 / b1)
    assert (res[1]).is_identical(a2 / b2)
    assert (res[2]).is_identical(a3 / b3)

    res = b / a
    assert (res[0]).is_identical(b1 / a1)
    assert (res[1]).is_identical(b2 / a2)
    assert (res[2]).is_identical(b3 / a3)


@pytest.mark.parametrize("offset", range(-9, 10, 2))
@pytest.mark.parametrize("frac_bits", range(10, 200, 5))
def test_array_scalar_division_with_different_bits_and_offset(
    offset: int, frac_bits: int
):
    a1 = fx(math.pi, 4, frac_bits, force_complex=True)
    a2 = fx(1j * math.sqrt(2), 4, frac_bits, force_complex=True)
    a3 = fx(5 - 1j * 5, 4, frac_bits, force_complex=True)
    a = fx([math.pi, 1j * math.sqrt(2), 5 - 1j * 5], 4, frac_bits, force_complex=True)
    b = fx(3 + 1j * 4 / 7, 4, frac_bits + offset)
    res = a / b
    assert (res[0]).is_identical(a1 / b)
    assert (res[1]).is_identical(a2 / b)
    assert (res[2]).is_identical(a3 / b)

    res = b / a
    assert (res[0]).is_identical(b / a1)
    assert (res[1]).is_identical(b / a2)
    assert (res[2]).is_identical(b / a3)


@pytest.mark.parametrize("offset", range(-9, 10, 2))
@pytest.mark.parametrize("frac_bits", range(10, 200, 5))
def test_array_division_with_different_bits_and_offset(offset: int, frac_bits: int):
    a1 = fx(math.pi, 4, frac_bits, force_complex=True)
    a2 = fx(1j * math.sqrt(2), 4, frac_bits, force_complex=True)
    a3 = fx(5 - 1j * 5, 4, frac_bits, force_complex=True)
    a = fx([math.pi, 1j * math.sqrt(2), 5 - 1j * 5], 4, frac_bits, force_complex=True)
    b1 = fx(3 + 1j * 4 / 7, 4, frac_bits + offset, force_complex=True)
    b2 = fx(-3 - 1j * 4 / 9, 4, frac_bits + offset, force_complex=True)
    b3 = fx(3 / 7 - 1j * 4 / 13, 4, frac_bits + offset, force_complex=True)
    b = fx(
        [3 + 1j * 4 / 7, -3 - 1j * 4 / 9, 3 / 7 - 1j * 4 / 13],
        4,
        frac_bits + offset,
        force_complex=True,
    )
    res = a / b
    assert (res[0]).is_identical(a1 / b1)
    assert (res[1]).is_identical(a2 / b2)
    assert (res[2]).is_identical(a3 / b3)

    res = b / a
    assert (res[0]).is_identical(b1 / a1)
    assert (res[1]).is_identical(b2 / a2)
    assert (res[2]).is_identical(b3 / a3)


@pytest.mark.parametrize("frac_bits", range(10, 200, 5))
def test_array_real_scalar_multiplication_different_wordlengths(frac_bits: int):
    a = fx([1, 2 + 1j, -3 + 5j, -1j], 7, frac_bits, force_complex=True)
    b = fx(3, 4, frac_bits)
    ref = fx([3, 6 + 3j, -9 + 15j, -3j], 11, 2 * frac_bits, force_complex=True)
    assert (a * b).is_identical(ref)
    assert (b * a).is_identical(ref)

    b = fx(3, 4, 0)
    ref = fx([3, 6 + 3j, -9 + 15j, -3j], 11, frac_bits, force_complex=True)
    assert (a * b).is_identical(ref)
    assert (b * a).is_identical(ref)

    b = fx(3, 4, 20)
    ref = fx([3, 6 + 3j, -9 + 15j, -3j], 11, frac_bits + 20, force_complex=True)
    assert (a * b).is_identical(ref)
    assert (b * a).is_identical(ref)

    b = fx(3, 4, 40)
    ref = fx([3, 6 + 3j, -9 + 15j, -3j], 11, frac_bits + 40, force_complex=True)
    assert (a * b).is_identical(ref)
    assert (b * a).is_identical(ref)

    b = fx(3, 4, 100)
    ref = fx([3, 6 + 3j, -9 + 15j, -3j], 11, frac_bits + 100, force_complex=True)
    assert (a * b).is_identical(ref)
    assert (b * a).is_identical(ref)


@pytest.mark.parametrize("frac_bits", range(10, 200, 5))
def test_array_real_array_multiplication_different_wordlengths(frac_bits: int):
    a = fx([[1, 2 + 1j], [-3 + 5j, -1j]], 7, frac_bits, force_complex=True)
    b = fx([3, -2], 4, frac_bits)
    ref = fx([[3, -4 - 2j], [-9 + 15j, 2j]], 11, 2 * frac_bits, force_complex=True)
    assert (a * b).is_identical(ref)
    assert (b * a).is_identical(ref)

    b = fx([3, -2], 4, 0)
    ref = fx([[3, -4 - 2j], [-9 + 15j, 2j]], 11, frac_bits, force_complex=True)
    assert (a * b).is_identical(ref)
    assert (b * a).is_identical(ref)

    b = fx([3, -2], 4, 20)
    ref = fx([[3, -4 - 2j], [-9 + 15j, 2j]], 11, frac_bits + 20, force_complex=True)
    assert (a * b).is_identical(ref)
    assert (b * a).is_identical(ref)

    b = fx([3, -2], 4, 40)
    ref = fx([[3, -4 - 2j], [-9 + 15j, 2j]], 11, frac_bits + 40, force_complex=True)
    assert (a * b).is_identical(ref)
    assert (b * a).is_identical(ref)

    b = fx([3, -2], 4, 100)
    ref = fx([[3, -4 - 2j], [-9 + 15j, 2j]], 11, frac_bits + 100, force_complex=True)
    assert (a * b).is_identical(ref)
    assert (b * a).is_identical(ref)


@pytest.mark.parametrize("real_int_bits", [3, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("real_frac_bits", [0, 5, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_int_bits", [4, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_frac_bits", [0, 5, 20, 40, 100, 10000])
def test_complex_real_scalar_division_different_wordlengths_different_fracbits(
    real_int_bits: int,
    real_frac_bits: int,
    complex_int_bits: int,
    complex_frac_bits: int,
):
    a = APyCFixedArray.from_complex(
        [1 + 1j, 0, -1 - 1j, -4j, 6],
        int_bits=complex_int_bits,
        frac_bits=complex_frac_bits,
    )
    b = APyFixed.from_float(2, int_bits=real_int_bits, frac_bits=real_frac_bits)
    ref = APyCFixedArray.from_complex(
        [0.5 + 0.5j, 0, -0.5 - 0.5j, -2j, 3],
        int_bits=complex_int_bits + real_frac_bits + 1,
        frac_bits=complex_frac_bits + real_int_bits,
    )
    assert (a / b).is_identical(ref)


@pytest.mark.parametrize("real_int_bits", [6, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("real_frac_bits", [0, 5, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_int_bits", [4, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_frac_bits", [0, 5, 20, 40, 100, 10000])
def test_complex_real_array_division_different_wordlengths_different_fracbits(
    real_int_bits: int,
    real_frac_bits: int,
    complex_int_bits: int,
    complex_frac_bits: int,
):
    a = APyCFixedArray.from_complex(
        [1 + 1j, 0, -1 - 1j, -4j, 6],
        int_bits=complex_int_bits,
        frac_bits=complex_frac_bits,
    )
    b = APyFixedArray.from_float(
        [2, 3, 1, -2, 3], int_bits=real_int_bits, frac_bits=real_frac_bits
    )
    ref = APyCFixedArray.from_complex(
        [0.5 + 0.5j, 0, -1 - 1j, 2j, 2],
        int_bits=complex_int_bits + real_frac_bits + 1,
        frac_bits=complex_frac_bits + real_int_bits,
    )
    assert (a / b).is_identical(ref)


@pytest.mark.parametrize("real_int_bits", [6, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("real_frac_bits", [0, 5, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_int_bits", [4, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_frac_bits", [0, 5, 20, 40, 100, 10000])
def test_real_complex_array_division_different_wordlengths_different_fracbits(
    real_int_bits: int,
    real_frac_bits: int,
    complex_int_bits: int,
    complex_frac_bits: int,
):
    a = APyFixedArray.from_float(
        [2, 0, 25, 2, 6], int_bits=real_int_bits, frac_bits=real_frac_bits
    )
    b = APyCFixedArray.from_complex(
        [1j, 3, -3 - 4j, -4j, 3], int_bits=complex_int_bits, frac_bits=complex_frac_bits
    )
    ref = APyCFixedArray.from_complex(
        [-2j, 0, -3 + 4j, 0.5j, 2],
        int_bits=real_int_bits + complex_frac_bits + 1,
        frac_bits=real_frac_bits + complex_int_bits,
    )
    assert (a / b).is_identical(ref)


@pytest.mark.parametrize("real_int_bits", [6, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("real_frac_bits", [0, 5, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_int_bits", [4, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_frac_bits", [0, 5, 20, 40, 100, 10000])
def test_complex_real_array_broadcasting_division_different_wordlengths_different_fracbits(
    real_int_bits: int,
    real_frac_bits: int,
    complex_int_bits: int,
    complex_frac_bits: int,
):
    a = APyCFixedArray.from_complex(
        [[1 + 1j, 0], [-2 - 2j, -4j]],
        int_bits=complex_int_bits,
        frac_bits=complex_frac_bits,
    )
    b = APyFixedArray.from_float(
        [2, -1], int_bits=real_int_bits, frac_bits=real_frac_bits
    )
    ref = APyCFixedArray.from_complex(
        [[0.5 + 0.5j, 0], [-1 - 1j, 4j]],
        int_bits=complex_int_bits + real_frac_bits + 1,
        frac_bits=complex_frac_bits + real_int_bits,
    )
    assert (a / b).is_identical(ref)


@pytest.mark.parametrize("real_int_bits", [6, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("real_frac_bits", [0, 5, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_int_bits", [4, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_frac_bits", [0, 5, 20, 40, 100, 10000])
def test_real_complex_array_broadcasting_division_different_wordlengths_different_fracbits(
    real_int_bits: int,
    real_frac_bits: int,
    complex_int_bits: int,
    complex_frac_bits: int,
):
    a = APyFixedArray.from_float(
        [[2, 0], [-5, 25]], int_bits=real_int_bits, frac_bits=real_frac_bits
    )
    b = APyCFixedArray.from_complex(
        [1j, -3 - 4j], int_bits=complex_int_bits, frac_bits=complex_frac_bits
    )
    ref = APyCFixedArray.from_complex(
        [[-2j, 0], [5j, -3 + 4j]],
        int_bits=real_int_bits + complex_frac_bits + 1,
        frac_bits=real_frac_bits + complex_int_bits,
    )
    assert (a / b).is_identical(ref)


@pytest.mark.parametrize("real_int_bits", [6, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("real_frac_bits", [0, 5, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_int_bits", [4, 10, 20, 40, 100, 10000])
@pytest.mark.parametrize("complex_frac_bits", [0, 5, 20, 40, 100, 10000])
def test_real_scalar_complex_array_division_different_wordlengths_different_fracbits(
    real_int_bits: int,
    real_frac_bits: int,
    complex_int_bits: int,
    complex_frac_bits: int,
):
    a = APyFixed.from_float(25, int_bits=real_int_bits, frac_bits=real_frac_bits)
    b = APyCFixedArray.from_complex(
        [1j, 2, -3 - 4j, -4j], int_bits=complex_int_bits, frac_bits=complex_frac_bits
    )
    ref = APyCFixedArray.from_complex(
        [-25j, 12.5, -3 + 4j, 6.25j],
        int_bits=real_int_bits + complex_frac_bits + 1,
        frac_bits=real_frac_bits + complex_int_bits,
    )
    assert (a / b).is_identical(ref)


@pytest.mark.parametrize("array_int_bits", [11, 31, 51, 101, 301])
@pytest.mark.parametrize("array_frac_bits", [0, 2, 25, 45, 95, 255])
@pytest.mark.parametrize("scalar_int_bits", [10, 25, 42, 90, 300])
@pytest.mark.parametrize("scalar_frac_bits", [0, 5, 20, 49, 99, 299])
def test_array_scalar_operations_different_wordlengths(
    array_int_bits: int,
    array_frac_bits: int,
    scalar_int_bits: int,
    scalar_frac_bits: int,
):
    a = APyCFixedArray.from_complex(
        [1.0j, 1.0, -1.0 - 1.0j, -2.0j],
        int_bits=array_int_bits,
        frac_bits=array_frac_bits,
    )
    b = APyCFixed.from_complex(
        1.0 - 1.0j, int_bits=scalar_int_bits, frac_bits=scalar_frac_bits
    )
    res = a * b
    assert res.is_identical(
        APyCFixedArray.from_float(
            [1 + 1j, 1 - 1j, -2 + 0j, -2 - 2j],
            int_bits=array_int_bits + scalar_int_bits + 1,
            frac_bits=array_frac_bits + scalar_frac_bits,
        )
    )
    assert res.is_identical(b * a)
    res = a + b
    assert res.is_identical(
        APyCFixedArray.from_float(
            [1 + 0j, 2 - 1j, 0 - 2j, 1 - 3j],
            int_bits=max(array_int_bits, scalar_int_bits) + 1,
            frac_bits=max(array_frac_bits, scalar_frac_bits),
        )
    )
    assert res.is_identical(b + a)
    res = a - b
    assert res.is_identical(
        APyCFixedArray.from_float(
            [-1 + 2j, 0 + 1j, -2 + 0j, -1 - 1j],
            int_bits=max(array_int_bits, scalar_int_bits) + 1,
            frac_bits=max(array_frac_bits, scalar_frac_bits),
        )
    )
    res = b - a
    assert res.is_identical(
        APyCFixedArray.from_float(
            [1 - 2j, 0 - 1j, 2 + 0j, 1 + 1j],
            int_bits=max(array_int_bits, scalar_int_bits) + 1,
            frac_bits=max(array_frac_bits, scalar_frac_bits),
        )
    )

    res = a / b
    assert res.is_identical(
        APyCFixedArray.from_float(
            [-0.5 + 0.5j, 0.5 + 0.5j, 0 - 1j, 1 - 1j],
            int_bits=array_int_bits + scalar_frac_bits + 1,
            frac_bits=array_frac_bits + scalar_int_bits,
        )
    )

    res = b / a

    assert res.is_identical(
        APyCFixedArray.from_float(
            [-1 - 1j, 1 - 1j, 0 + 1j, 0.5 + 0.5j],
            int_bits=scalar_int_bits + array_frac_bits + 1,
            frac_bits=scalar_frac_bits + array_int_bits,
        )
    )


def test_operation_with_integers():
    a = APyCFixedArray([5], 6, 2)
    one = APyFixedArray([4], 6, 2)
    zero = APyFixedArray([0], 6, 2)

    # Integer identities
    assert (_ := a + 0).is_identical(_ := a + zero)
    assert (_ := 0 + a).is_identical(_ := zero + a)
    assert (_ := a - 0).is_identical(_ := a - zero)
    assert (_ := 0 - a).is_identical(_ := zero - a)
    assert (_ := a * 1).is_identical(_ := a * one)
    assert (_ := 1 * a).is_identical(_ := one * a)
    assert (_ := a / 1).is_identical(_ := a / one)

    # Other integer operations
    neg_two = APyFixedArray([248], bits=8, int_bits=6)
    assert (_ := a + (-2)).is_identical(_ := a + neg_two)
    assert (_ := (-2) + a).is_identical(_ := neg_two + a)
    assert (_ := a - (-2)).is_identical(_ := a - neg_two)
    assert (_ := (-2) - a).is_identical(_ := neg_two - a)
    assert (_ := a * (-2)).is_identical(_ := a * neg_two)
    assert (_ := (-2) * a).is_identical(_ := neg_two * a)
    assert (_ := a / (-2)).is_identical(_ := a / neg_two)
    assert (_ := (-2) / a).is_identical(_ := neg_two / a)


def test_operation_with_floats():
    a = APyCFixedArray([5], 6, 2)
    one = APyFixedArray([4], 6, 2)
    zero = APyFixedArray([0], 6, 2)

    # Identities
    assert (_ := a + 0.0).is_identical(_ := a + zero)
    assert (_ := 0.0 + a).is_identical(_ := zero + a)
    assert (_ := a - 0.0).is_identical(_ := a - zero)
    assert (_ := 0.0 - a).is_identical(_ := zero - a)
    assert (_ := a * 1.0).is_identical(_ := a * one)
    assert (_ := 1.0 * a).is_identical(_ := one * a)
    assert (_ := a / 1.0).is_identical(_ := a / one)

    # Other operations. 2.125 should quantize to -2.25
    b = APyFixed(247, bits=8, int_bits=6)
    assert (_ := a + (-2.125)).is_identical(_ := a + b)
    assert (_ := (-2.125) + a).is_identical(_ := b + a)
    assert (_ := a - (-2.125)).is_identical(_ := a - b)
    assert (_ := (-2.125) - a).is_identical(_ := b - a)
    assert (_ := a * (-2.125)).is_identical(_ := a * b)
    assert (_ := (-2.125) * a).is_identical(_ := b * a)
    assert (_ := a / (-2.125)).is_identical(_ := a / b)
    assert (_ := (-2.125) / a).is_identical(_ := b / a)
