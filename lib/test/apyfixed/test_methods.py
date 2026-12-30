import fractions
import math

import pytest

from apytypes import APyCFixed, APyFixed, APyFixedArray, APyFloat


def test_to_bits():
    assert APyFixed(0, 1, 0).to_bits() == 0
    # Python short int
    assert APyFixed.from_float(1.00, int_bits=4, frac_bits=4).to_bits() == 2**4
    assert (
        APyFixed.from_float(-1.00, int_bits=4, frac_bits=4).to_bits()
        == 2**7 + 2**6 + 2**5 + 2**4
    )


def test_next_up_down():
    fx = APyFixed.from_float(1.0, int_bits=4, frac_bits=2)
    assert fx.next_up().is_identical(APyFixed.from_float(1.25, int_bits=4, frac_bits=2))
    assert fx.next_down().is_identical(
        APyFixed.from_float(0.75, int_bits=4, frac_bits=2)
    )


def test_next_up_down_saturates_at_bounds():
    # Maximum positive value (0111): next_up must not overflow to the minimum
    # negative value.
    max_val = APyFixed(0b0111, int_bits=4, frac_bits=0)
    assert max_val.next_up().is_identical(max_val)
    # One step below max should still increment normally.
    assert APyFixed(0b0110, int_bits=4, frac_bits=0).next_up().is_identical(max_val)

    # Minimum negative value (1000): next_down must not underflow to the maximum
    # positive value.
    min_val = APyFixed(0b1000, int_bits=4, frac_bits=0)
    assert min_val.next_down().is_identical(min_val)
    # One step above min should still decrement normally.
    assert APyFixed(0b1001, int_bits=4, frac_bits=0).next_down().is_identical(min_val)


def test_next_up_down_saturates_multi_limb():
    # Use a bit-width large enough to require multiple limbs on both 32- and
    # 64-bit builds.
    bits = 200
    max_val = APyFixed((1 << (bits - 1)) - 1, int_bits=bits, frac_bits=0)
    assert max_val.next_up().is_identical(max_val)

    min_val = APyFixed(-(1 << (bits - 1)), int_bits=bits, frac_bits=0)
    assert min_val.next_down().is_identical(min_val)


def test_getitem_bit_indexing():
    fx = APyFixed(0xA4, int_bits=4, frac_bits=4)

    # Integer bits (index 0 is the LSB integer bit)
    assert fx[0] == 0
    assert fx[1] == 1
    assert fx[2] == 0
    assert fx[3] == 1

    # Fractional bits (negative indices)
    assert fx[-1] == 0
    assert fx[-2] == 1
    assert fx[-3] == 0
    assert fx[-4] == 0


def test_getitem_bit_indexing_out_of_range():
    fx = APyFixed(0xA4, int_bits=4, frac_bits=4)

    with pytest.raises(IndexError):
        _ = fx[4]

    with pytest.raises(IndexError):
        _ = fx[-5]


def test_getitem_bit_range_hdl_style():
    fx = APyFixed(0xA4, int_bits=4, frac_bits=4)

    # Inclusive HDL-style bit slicing: msb:lsb
    assert fx[3:0] == 0b1010
    assert fx[3:-1] == 0b10100
    assert fx[0:-3] == 0b0010
    assert fx[3:-4] == 0b10100100

    # Open-ended ranges
    assert fx[2:] == 0b0100100
    assert fx[:3] == 0b1
    assert fx[:-1] == 0b10100


def test_getitem_bit_range_hdl_style_errors():
    fx = APyFixed(0xA4, int_bits=4, frac_bits=4)

    with pytest.raises(ValueError, match="invalid HDL-style"):
        _ = fx[0:3]

    with pytest.raises(IndexError):
        _ = fx[4:0]

    with pytest.raises(IndexError):
        _ = fx[3:-5]

    with pytest.raises(ValueError, match="HDL-style slices do"):
        _ = fx[3:0:1]

    with pytest.raises(TypeError):
        _ = fx[3.0]


def test_getitem_bit_range_hdl_style_multi_limb_input_output():
    # 140 total bits => multi-limb input for both 64-bit and 32-bit limb builds.
    int_bits = 70
    frac_bits = 70
    raw_bits = (
        (1 << 139)
        | (1 << 130)
        | (1 << 111)
        | (1 << 97)
        | (1 << 64)
        | (1 << 45)
        | (1 << 33)
        | (1 << 17)
        | (1 << 5)
        | 0b10101
    )
    fx = APyFixed(raw_bits, int_bits=int_bits, frac_bits=frac_bits)

    def expected_for_slice(msb: int, lsb: int) -> int:
        source_lsb_raw = lsb + frac_bits
        width = msb - lsb + 1
        return (raw_bits >> source_lsb_raw) & ((1 << width) - 1)

    # Full range roundtrip from a multi-limb input.
    assert fx[69:-70] == raw_bits

    # Width 30:
    assert fx[20:-9] == expected_for_slice(20, -9)

    # Width 33: single-limb on 64-bit builds, multi-limb on 32-bit builds.
    assert fx[-10:-42] == expected_for_slice(-10, -42)

    # Width 65: multi-limb output on both 64-bit and 32-bit builds.
    assert fx[20:-44] == expected_for_slice(20, -44)

    # Wider multi-limb output path.
    assert fx[35:-60] == expected_for_slice(35, -60)

    # Open-ended HDL ranges on multi-limb input.
    assert fx[40:] == expected_for_slice(40, -70)
    assert fx[:-5] == expected_for_slice(69, -5)


@pytest.mark.parametrize("APyFix", [APyFixed, APyCFixed])
def test_bit_specifier_getters(APyFix):
    """
    Bit specifier getter functions:
      * `bits()`
      * `int_bits()`
      * `frac_bits()`
    """
    assert APyFix(0, bits=12345, int_bits=12).bits == 12345
    assert APyFix(0, bits=12345, int_bits=12).int_bits == 12
    assert APyFix(0, bits=12345, int_bits=12).frac_bits == 12345 - 12


@pytest.mark.parametrize("conversion", [int, math.trunc])
@pytest.mark.parametrize(
    ("bit_pattern", "bits", "int_bits", "expected"),
    [
        (0, 8, 4, 0),
        (27, 8, 4, 1),
        (-27, 8, 4, -1),
        (-16, 8, 4, -1),
        (-1, 8, 4, 0),
        (-128, 8, 0, 0),
        (-128, 8, -20, 0),
        (27, 8, 12, 432),
        (-27, 8, 12, -432),
        ((1 << 180) + (5 << 40) + 7, 200, 160, (1 << 140) + 5),
        (-((1 << 180) + (5 << 40) + 7), 200, 160, -((1 << 140) + 5)),
    ],
)
def test_to_int(bit_pattern, bits, int_bits, expected, conversion):
    result = conversion(APyFixed(bit_pattern, bits=bits, int_bits=int_bits))
    assert type(result) is int
    assert result == expected


def test_to_bool():
    assert not APyFixed(0, int_bits=4, frac_bits=4)
    assert APyFixed(-1, int_bits=4, frac_bits=4)
    assert APyFixed(1, int_bits=1, frac_bits=1100)
    assert APyFixed(1 << 100, int_bits=128, frac_bits=0)


def test_to_float():
    assert float(APyFixed(0, bits=1, int_bits=0)) == 0.0
    assert float(APyFixed(0, bits=1234, int_bits=123)) == 0.0
    assert float(APyFixed(0, bits=1234, int_bits=-123)) == 0.0
    assert float(APyFixed(0, bits=1234, int_bits=12345)) == 0.0
    assert float(APyFixed(0b00100, int_bits=1, frac_bits=4)) == 0.25
    assert float(APyFixed(0b11100, int_bits=1, frac_bits=4)) == -0.25
    assert float(APyFixed(0x48, int_bits=4, frac_bits=4)) == 4.5
    assert float(APyFixed(0x558 << 128, bits=128 + 12, int_bits=8)) == 85.5

    ##
    # Positive subnormals
    #

    # Smallest positive normal number
    assert float(APyFixed(1, int_bits=0, frac_bits=1022)) == 2.2250738585072014e-308

    # Greatest positive subnormal number
    assert float(APyFixed(1, int_bits=0, frac_bits=1023)) == 1.1125369292536007e-308

    # Smallest positive subnormal number
    assert float(APyFixed(1, int_bits=0, frac_bits=1074)) == 5e-324

    # 1/2 of the smallest positive subnormal number (ties to the smallest positive
    # subnormal number)
    assert float(APyFixed(1, int_bits=0, frac_bits=1075)) == 5e-324

    # 1/4 of the smallest subnormal number, rounds towards zero
    assert float(APyFixed(1, int_bits=0, frac_bits=1076)) == 0.0

    ##
    # Negative subnormals
    #

    # Greatest negative normal number
    assert float(APyFixed(-1, int_bits=0, frac_bits=1022)) == -2.2250738585072014e-308

    # Smallest negative subnormal number
    assert float(APyFixed(-1, int_bits=0, frac_bits=1023)) == -1.1125369292536007e-308

    # Greatest negative subnormal number
    assert float(APyFixed(-1, int_bits=0, frac_bits=1074)) == -5e-324

    # 1/2 of the greatest negative subnormal number (ties to the greatest negative
    # subnormal number)
    assert float(APyFixed(-1, int_bits=0, frac_bits=1075)) == -5e-324

    # 1/4 of the greatest negative subnormal number, rounds towards zero
    assert float(APyFixed(-1, int_bits=0, frac_bits=1076)) == 0.0

    ##
    # Infinities
    #
    assert float(APyFixed(2**1030, int_bits=1100, frac_bits=5)) == float("inf")
    assert float(APyFixed(2**1035, int_bits=1031, frac_bits=5)) == float("-inf")
    assert float(APyFixed(1, int_bits=2000, frac_bits=-1998)) == float("inf")
    assert float(APyFixed(-1, int_bits=2000, frac_bits=-1998)) == float("-inf")

    from sys import float_info

    fxp_float_max = APyFixed.from_float(+float_info.max, int_bits=2000, frac_bits=0)
    fxp_float_min = APyFixed.from_float(-float_info.max, int_bits=2000, frac_bits=0)
    assert float(fxp_float_max) == +float_info.max
    assert float(fxp_float_min) == -float_info.max

    # Rounds away from zero
    assert float(fxp_float_max + 2 ** (1023 - 53) + 1) == float("inf")
    assert float(fxp_float_max + 2 ** (1023 - 53) + 0) == float("inf")
    assert float(fxp_float_max + 2 ** (1023 - 53) - 1) == float_info.max

    assert float(fxp_float_min - 2 ** (1023 - 53) + 1) == -float_info.max
    assert float(fxp_float_min - 2 ** (1023 - 53) + 0) == float("-inf")
    assert float(fxp_float_min - 2 ** (1023 - 53) - 1) == float("-inf")


def test_to_float_direct_edges():
    assert float(APyFixed(1, bits=64, int_bits=-959)) == 1.1125369292536007e-308
    assert float(APyFixed((1 << 54) - 1, bits=55, int_bits=55)) == float(1 << 54)


@pytest.mark.parametrize("bits", [32, 63, 64, 65])
@pytest.mark.parametrize("frac_bits", [0, 1, 63])
@pytest.mark.parametrize("array", [False, True])
def test_to_float_signed_minimum(bits, frac_bits, array):
    raw = 1 << (bits - 1)
    expected = -(2.0 ** (bits - 1 - frac_bits))
    if array:
        pytest.importorskip("numpy")
        value = APyFixedArray([raw], bits=bits, frac_bits=frac_bits).to_numpy()[0]
    else:
        value = float(APyFixed(raw, bits=bits, frac_bits=frac_bits))
    assert value == expected


def test_from_float():
    ##
    # Positive subnormals
    #

    # Smallest positive normal number
    assert APyFixed.from_float(2**-1022, int_bits=0, frac_bits=1024).is_identical(
        APyFixed(4, int_bits=0, frac_bits=1024)
    )

    # Greatest positive subnormal number
    assert APyFixed.from_float(2**-1023, int_bits=0, frac_bits=1024).is_identical(
        APyFixed(2, int_bits=0, frac_bits=1024)
    )

    # Smallest positive subnormal number
    assert APyFixed.from_float(2**-1074, int_bits=0, frac_bits=1074).is_identical(
        APyFixed(1, int_bits=0, frac_bits=1074)
    )

    ##
    # Negative subnormals
    #

    # Greatest negative normal number
    assert APyFixed.from_float(-(2**-1022), int_bits=0, frac_bits=1024).is_identical(
        APyFixed(-4, int_bits=0, frac_bits=1024)
    )

    # Smallest negative subnormal number
    assert APyFixed.from_float(-(2**-1023), int_bits=0, frac_bits=1024).is_identical(
        APyFixed(-2, int_bits=0, frac_bits=1024)
    )

    # Greatest negative subnormal number
    assert APyFixed.from_float(-(2**-1074), int_bits=0, frac_bits=1074).is_identical(
        APyFixed(-1, int_bits=0, frac_bits=1074)
    )

    ##
    # From APyFloat
    #

    assert APyFixed.from_float(
        APyFloat(0, 0, 0, 5, 7), bits=4, int_bits=3
    ).is_identical(APyFixed(0, bits=4, int_bits=3))  # 0

    assert APyFixed.from_float(
        APyFloat(1, 0, 0, 5, 7), bits=4, int_bits=3
    ).is_identical(APyFixed(0, bits=4, int_bits=3))  # 0

    assert APyFixed.from_float(
        APyFloat(0, 15, 2, 5, 2), bits=3, int_bits=2
    ).is_identical(APyFixed(3, bits=3, int_bits=2))  # 1.5

    assert APyFixed.from_float(
        APyFloat(1, 15, 2, 5, 2), bits=4, int_bits=3
    ).is_identical(APyFixed(13, bits=4, int_bits=3))  # -1.5

    assert APyFixed.from_float(
        APyFloat(0, 60, 4, 7, 3), bits=3, int_bits=-1
    ).is_identical(APyFixed(3, bits=3, int_bits=-1))  # 0.1875

    assert APyFixed.from_float(
        APyFloat(0, 1, 1, 8, 10), bits=12, int_bits=2
    ).is_identical(APyFixed(0, bits=12, int_bits=2))  # Quantize to zero

    assert APyFixed.from_float(
        APyFloat(0, 0, 1, 11, 54),
        int_bits=1,
        frac_bits=1076,  # Smallest subnormal
    ).is_identical(APyFixed(1, int_bits=1, frac_bits=1076))

    ##
    # From APyFixed. One should really use `cast` instead.
    #

    assert APyFixed.from_float(
        APyFixed(0, bits=10, int_bits=8), bits=4, int_bits=3
    ).is_identical(APyFixed(0, bits=4, int_bits=3))  # 0

    assert APyFixed.from_float(
        APyFixed(8, bits=4, int_bits=4), bits=2, int_bits=2
    ).is_identical(APyFixed(0, bits=2, int_bits=2))  # 0

    assert APyFixed.from_float(
        APyFixed(9, bits=4, int_bits=4), bits=2, int_bits=2
    ).is_identical(APyFixed(1, bits=2, int_bits=2))  # Too big, becomes 1

    assert APyFixed.from_float(
        APyFixed(13, int_bits=2, frac_bits=3), int_bits=2, frac_bits=2
    ).is_identical(APyFixed(7, int_bits=2, frac_bits=2))  # Rounds to 1.75


def test_is_zero():
    for bit_pattern in range(0, 1 << 4):
        fx = APyFixed(bit_pattern, 4, 2)
        if bit_pattern == 0:
            assert fx.is_zero
        else:
            assert not (fx.is_zero)


def test_to_string():
    """
    Test `__str__` and `to_string` methods
    """
    assert (
        str(APyFixed((1 << 512) + (1 << 123) + (1 << 64) + (1 << 63), 1000, 0))
        == "13407807929942597099574024998205846127479365820592393377723561443721764030073546976801874298166903427690031858186486061487577849091273580847006241813168128"
    )
    assert (
        str(APyFixed((1 << 512) + (1 << 123) + (1 << 64) + (1 << 63), 900, 100))
        == "10576895500643977583230644928524336637254474927428499508554380724390492659780981533203027367035444557561459392400373741256704.0000000000218278728425502777099609375"
    )
    assert (
        str(APyFixed((1 << 999) + (1 << 123) + (1 << 64) + (1 << 63), 1000, 0))
        == "-5357543035931336604742125245300009052807024058527668037218751941851755255624680612465991894078479290637973364587765734125935726428461570217992288787349287401967283887412115492710537302531185570938977091076523237491790970633699383779582771973038531457285598238843260450006248636499301292846010026950656"
    )
    assert (
        str(APyFixed((1 << 999) + (1 << 123) + (1 << 64) + (1 << 63), 900, 100))
        == "-4226356249085321970818718279332132852150778608288972177023685672213391220453798875795338047101257503157395159946057029431058780476021484298004311827703516615267093471992040673349852141411411528424193863265689507233184226342012493910707175190136291811916308647181895598079.9999999999781721271574497222900390625"
    )


def test_is_positive():
    a = APyFixed(4, int_bits=2, frac_bits=1)
    assert not a._is_positive
    a = APyFixed(3, int_bits=2, frac_bits=1)
    assert a._is_positive
    a = APyFixed(0, int_bits=2, frac_bits=1)
    assert not a._is_positive
    a = APyFixed(-3, int_bits=2, frac_bits=1)
    assert not a._is_positive


def test_is_negative():
    a = APyFixed(4, int_bits=2, frac_bits=1)
    assert a._is_negative
    a = APyFixed(3, int_bits=2, frac_bits=1)
    assert not a._is_negative
    a = APyFixed(0, int_bits=2, frac_bits=1)
    assert not a._is_negative
    a = APyFixed(-3, int_bits=2, frac_bits=1)
    assert a._is_negative


def test_round_trip_conversion():
    for bits in range(256):
        a = APyFixed(bits, bits=8, int_bits=4)
        assert (APyFixed.from_float(float(a), bits=8, int_bits=4)).is_identical(a)


def test_fixed_cast_throws():
    # Only specifying `bits` in a cast raises
    with pytest.raises(ValueError, match="Fixed-point casting bit specification needs"):
        APyFixed(0, int_bits=10, frac_bits=5).cast(bits=7)

    # Specifying `bits`, `int_bits` and `frac_bits` in a cast raises
    with pytest.raises(ValueError, match="Fixed-point casting bit specification needs"):
        APyFixed(0, int_bits=10, frac_bits=5).cast(bits=7, int_bits=2, frac_bits=5)

    # Casting `bits` to zero or less raises exception
    for i in range(-5, 0 + 1):
        with pytest.raises(ValueError, match="Fixed-point casting bit specification"):
            APyFixed(0, int_bits=10, frac_bits=5).cast(bits=0, int_bits=0)

    # Only specifying `int_bits` or `frac_bits` does *not* throw
    APyFixed(0, int_bits=10, frac_bits=5).cast(7)
    APyFixed(0, int_bits=10, frac_bits=5).cast(int_bits=7)
    APyFixed(0, int_bits=10, frac_bits=5).cast(frac_bits=7)

    # Any two-combination of bit-specifiers does not throw
    APyFixed(0, int_bits=10, frac_bits=5).cast(bits=5, int_bits=2)
    APyFixed(0, int_bits=10, frac_bits=5).cast(bits=5, frac_bits=2)
    APyFixed(0, int_bits=10, frac_bits=5).cast(int_bits=5, frac_bits=2)

    # Casting to a negative number of `bits` casts


def test_from_float_with_non_floats():
    assert APyFixed.from_float(3, 5, 0).is_identical(
        APyFixed(3, int_bits=5, frac_bits=0)
    )
    assert APyFixed.from_float(3, 5, 1).is_identical(
        APyFixed(6, int_bits=5, frac_bits=1)
    )
    assert APyFixed.from_float(-3, 5, 0).is_identical(APyFixed(29, bits=5, int_bits=5))

    # from_float currently wraps around
    assert APyFixed.from_float(17, 5, 0).is_identical(
        APyFixed(17, int_bits=5, frac_bits=0)
    )
    assert APyFixed.from_float(17, 4, 0).is_identical(
        APyFixed(1, int_bits=4, frac_bits=0)
    )

    # Test long integer (256 bits)
    int_val = 2**257 - 1
    assert APyFixed.from_float(int_val, 257, 0).is_identical(
        APyFixed(int_val, int_bits=257, frac_bits=0)
    )

    # Test negative number of fractional bits
    assert APyFixed.from_float(14, int_bits=6, frac_bits=-1).is_identical(
        APyFixed(7, bits=5, int_bits=6)
    )

    # Test from bool
    APyFixed.from_float(True, 5, 0).is_identical(APyFixed(1, int_bits=5, frac_bits=0))

    # Raise for string
    with pytest.raises(ValueError, match="Non supported type"):
        APyFixed.from_float("14", 5, 0)


def test_copy():
    a = APyFixed(3, 4, 5)
    b = a
    assert a.is_identical(b)
    c = a.copy()
    assert a.is_identical(c)
    a <<= 2
    assert a.is_identical(b)
    assert not a.is_identical(c)


def test_python_copy():
    import copy

    a = APyFixed(3, 4, 5)
    b = a
    assert a.is_identical(b)
    c = copy.copy(a)
    assert a.is_identical(c)
    a <<= 2
    assert a.is_identical(b)
    assert not a.is_identical(c)


def test_python_deepcopy():
    import copy

    a = APyFixed(3, 4, 5)
    b = a
    assert a.is_identical(b)
    c = copy.deepcopy(a)
    assert a.is_identical(c)
    a <<= 2
    assert a.is_identical(b)
    assert not a.is_identical(c)


def test_real_imag():
    a = APyFixed(3, 4, 5)
    assert a.real.is_identical(a)
    assert a.imag.is_identical(APyFixed(0, 4, 5))


def test_to_fraction():
    a = APyFixed(3, bits=8, int_bits=4)
    frac = a.to_fraction()
    assert frac.numerator == 3
    assert frac.denominator == 16

    a = APyFixed(0, bits=8, int_bits=4)
    frac = a.to_fraction()
    assert frac.numerator == 0
    assert frac.denominator == 1

    a = APyFixed(4096, bits=16, int_bits=10)
    frac = a.to_fraction()
    assert frac.numerator == 64
    assert frac.denominator == 1

    a = APyFixed.from_float(64, bits=16, int_bits=20)
    frac = a.to_fraction()
    assert frac.numerator == 64
    assert frac.denominator == 1

    a = APyFixed.from_float(-3, bits=8, int_bits=4)
    frac = a.to_fraction()
    assert frac.numerator == -3
    assert frac.denominator == 1

    a = APyFixed.from_float(-6, bits=8, int_bits=5)
    frac = a.to_fraction()
    assert frac.numerator == -6
    assert frac.denominator == 1

    a = APyFixed.from_float(-64, bits=16, int_bits=20)
    frac = a.to_fraction()
    assert frac.numerator == -64
    assert frac.denominator == 1

    a = APyFixed.from_float(-64, bits=16, int_bits=10)
    frac = a.to_fraction()
    assert frac.numerator == -64
    assert frac.denominator == 1


@pytest.mark.parametrize("frac_bits", [4, 10, 52, 100, 1023])
def test_to_fraction_with_various_frac_bits(frac_bits):
    a = APyFixed.from_float(0.25, int_bits=2, frac_bits=frac_bits)
    frac = a.to_fraction()
    assert frac == fractions.Fraction(1, 4)

    a = APyFixed.from_float(-3 / 8, int_bits=2, frac_bits=frac_bits)
    frac = a.to_fraction()
    assert frac == fractions.Fraction(-3, 8)


def test_as_integer_ratio():
    a = APyFixed(3, bits=8, int_bits=4)
    num, den = a.as_integer_ratio()
    assert num == 3
    assert den == 16

    a = APyFixed(0, bits=8, int_bits=4)
    num, den = a.as_integer_ratio()
    assert num == 0
    assert den == 1

    a = APyFixed(4096, bits=16, int_bits=10)
    num, den = a.as_integer_ratio()
    assert num == 64
    assert den == 1

    a = APyFixed.from_float(64, bits=16, int_bits=20)
    num, den = a.as_integer_ratio()
    assert num == 64
    assert den == 1

    a = APyFixed.from_float(-3, bits=8, int_bits=4)
    num, den = a.as_integer_ratio()
    assert num == -3
    assert den == 1

    a = APyFixed.from_float(-6, bits=8, int_bits=5)
    num, den = a.as_integer_ratio()
    assert num == -6
    assert den == 1

    a = APyFixed.from_float(-64, bits=16, int_bits=20)
    num, den = a.as_integer_ratio()
    assert num == -64
    assert den == 1

    a = APyFixed.from_float(-64, bits=16, int_bits=10)
    num, den = a.as_integer_ratio()
    assert num == -64
    assert den == 1


@pytest.mark.parametrize("frac_bits", [4, 10, 52, 100, 1023])
def test_as_integer_ratio_with_various_frac_bits(frac_bits):
    a = APyFixed.from_float(0.25, int_bits=2, frac_bits=frac_bits)
    num, den = a.as_integer_ratio()
    assert (num, den) == (1, 4)

    a = APyFixed.from_float(-3 / 8, int_bits=2, frac_bits=frac_bits)
    num, den = a.as_integer_ratio()
    assert (num, den) == (-3, 8)
