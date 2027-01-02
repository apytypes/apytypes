/*
 * Arithmetic and utility functions for APyTypes floating-point types
 */

#ifndef _APYFLOAT_UTIL_H
#define _APYFLOAT_UTIL_H

#include "apybuffer.h"
#include "apyfixed.h"
#include "apyfixed_util.h"
#include "apytypes_common.h"
#include "apytypes_fwd.h"
#include "apytypes_intrinsics.h"
#include "apytypes_mp.h"
#include "apytypes_scratch_vector.h"
#include "apytypes_simd.h"
#include "apytypes_util.h"
#include "broadcast.h"
#include "ieee754.h"
#include "python_util.h"

#if defined(_MSC_VER) && _MSC_VER >= 1920 && defined(_M_X64) && !defined(_M_ARM64EC)
#include <immintrin.h> // _udiv128
#define APYTYPES_HAS_MSVC_UDIV128
#endif

// Standard header includes
#include <algorithm>
#include <cassert>     // assert
#include <functional>  // std::invoke, std::cref, std::ref
#include <limits>      // std::numeric_limits
#include <optional>    // std::optional
#include <stdexcept>   // std::overflow_error
#include <string_view> // std::string_view
#include <type_traits> // std::integral_constant
#include <utility>     // std::pair
#include <vector>

/*!
 * Sizes of APyFloat datatypes
 */
static constexpr std::size_t _MAN_T_SIZE_BYTES = sizeof(man_t);
static constexpr std::size_t _MAN_T_SIZE_BITS = 8 * _MAN_T_SIZE_BYTES;
static constexpr std::size_t _EXP_T_SIZE_BYTES = sizeof(exp_t);
static constexpr std::size_t _EXP_T_SIZE_BITS = 8 * _EXP_T_SIZE_BYTES;

/*!
 * APyFloat word length limits.
 */
static constexpr std::size_t _MAN_LIMIT_BITS = _MAN_T_SIZE_BITS - 3;
static constexpr std::size_t _EXP_LIMIT_BITS = _EXP_T_SIZE_BITS - 2;

static const APyFixed FX_ONE = APyFixed(2, 2, { 1 });

/* ********************************************************************************** *
 * *                        Floating-point helper utilities                         * *
 * ********************************************************************************** */

[[maybe_unused]] static APY_INLINE bool is_zero(const APyFloatData& src)
{
    return src.exp == 0 && src.man == 0;
}

// Infinity has a zero mantissa. Preserve a NaN payload as an integer if it fits,
// otherwise use the default payload rather than risk truncating it to zero.
[[maybe_unused]] static APY_INLINE man_t
cast_special_mantissa(man_t man, man_t dst_leading_one)
{
    return man < dst_leading_one ? man : 1;
}

// Round the retained bits to nearest, ties to even. Add half an ulp minus
// one, plus one if the retained LSB (possibly the hidden bit) is odd.
[[maybe_unused]] static APY_INLINE man_t
round_double_mantissa(man_t man, int discard, bool hidden_lsb)
{
    const man_t below_half = (1ULL << (discard - 1)) - 1;
    const man_t odd = ((man >> discard) & 1) | hidden_lsb;
    return (man + below_half + odd) >> discard;
}

// Convert binary64 fields after the caller has checked the destination format
// and computed its all-ones exponent and mantissa shift (dst.man_bits - 52).
[[maybe_unused]] static APY_INLINE void checked_floating_point_from_fields(
    bool sign,
    exp_t src_exp,
    man_t src_man,
    const APyFloatSpec& dst,
    exp_t max_exp,
    int shift,
    APyFloatData& out
)
{
    if (src_exp == 2047) {
        out = { sign, max_exp, cast_special_mantissa(src_man, 1ULL << dst.man_bits) };
        return;
    }
    if (src_exp == 0 && src_man == 0) {
        out = { sign, src_exp, src_man };
        return;
    }

    std::int64_t exp;
    man_t man;
    if (src_exp == 0) {
        const exp_t adjustment = count_trailing_bits(src_man);
        exp = std::int64_t(dst.bias) - 1074 + adjustment;
        const man_t remainder = src_man % (1ULL << adjustment);
        man = remainder << (52 - adjustment);
    } else {
        exp = std::int64_t(src_exp) - 1023 + dst.bias;
        man = src_man;
    }

    if (exp <= 0) {
        if (!dst.subnormals || exp < -std::int64_t(dst.man_bits)) {
            out = { sign, 0, 0 };
            return;
        }
        man |= 1ULL << 52;
        shift += int(exp) - 1;
        exp = 0;
    }

    if (shift < 0) {
        const int discard = -shift;
        const bool hidden_lsb = dst.man_bits == 0 && exp != 0;
        man = round_double_mantissa(man, discard, hidden_lsb);
        if (man == (1ULL << dst.man_bits)) {
            ++exp;
            man = 0;
        }
    } else {
        man <<= shift;
    }

    if (exp >= max_exp) {
        out = { sign, max_exp, 0 };
        return;
    }
    out = { sign, exp_t(exp), man };
}

[[maybe_unused]] static APY_INLINE void checked_floating_point_from_double(
    double value, const APyFloatSpec& dst, exp_t max_exp, int shift, APyFloatData& out
)
{
    const auto [sign, exp, man] = fields_of_double(value);
    checked_floating_point_from_fields(sign, exp, man, dst, max_exp, shift, out);
}

[[maybe_unused]] static APY_INLINE void floating_point_from_double_fields(
    bool sign, exp_t src_exp, man_t src_man, const APyFloatSpec& dst, APyFloatData& out
)
{
    if (dst == APyFloatSpec { 11, 52, 1023 }) {
        out = { sign, src_exp, src_man };
        return;
    }
    const exp_t max_exp = (1u << dst.exp_bits) - 1;
    const int shift = dst.man_bits - 52;
    checked_floating_point_from_fields(
        sign, src_exp, src_man, dst, max_exp, shift, out
    );
}

[[maybe_unused]] static APY_INLINE void
floating_point_from_double(double value, const APyFloatSpec& dst, APyFloatData& out)
{
    const auto [sign, exp, man] = fields_of_double(value);
    floating_point_from_double_fields(sign, exp, man, dst, out);
}

[[maybe_unused]] static APY_INLINE bool
is_max_exponent(const APyFloatData& src, std::uint8_t exp_bits)
{
    return src.exp == ((1ULL << exp_bits) - 1);
}

[[maybe_unused]] static APY_INLINE bool
is_max_exponent(const APyFloatData& src, const APyFloatSpec& spec)
{
    return is_max_exponent(src, spec.exp_bits);
}

[[maybe_unused]] static APY_INLINE bool
is_normal(const APyFloatData& src, std::uint8_t exp_bits)
{
    return src.exp != 0 && !is_max_exponent(src, exp_bits);
}

[[maybe_unused]] static APY_INLINE bool
is_nan(const APyFloatData& src, std::uint8_t exp_bits)
{
    return is_max_exponent(src, exp_bits) && src.man != 0;
}

[[maybe_unused]] static APY_INLINE bool
is_nan(const APyFloatData& src, const APyFloatSpec& spec)
{
    return is_nan(src, spec.exp_bits);
}

[[maybe_unused]] static APY_INLINE bool
is_inf(const APyFloatData& src, std::uint8_t exp_bits)
{
    return is_max_exponent(src, exp_bits) && src.man == 0;
}

[[maybe_unused]] static APY_INLINE bool
is_inf(const APyFloatData& src, const APyFloatSpec& spec)
{
    return is_inf(src, spec.exp_bits);
}

[[maybe_unused]] static APY_INLINE bool
is_finite(const APyFloatData& src, const APyFloatSpec& spec)
{
    return !is_inf(src, spec) && !is_nan(src, spec);
}

[[maybe_unused]] static APY_INLINE std::int64_t
true_exp(const APyFloatData& src, exp_t bias)
{
    return std::int64_t(src.exp) - std::int64_t(bias) + (src.exp == 0);
}

[[maybe_unused]] static APY_INLINE std::int64_t
true_exp(const APyFloatData& src, const APyFloatSpec& spec)
{
    return true_exp(src, spec.bias);
}

[[maybe_unused]] static APY_INLINE man_t
true_man(const APyFloatData& src, std::uint8_t exp_bits, std::uint8_t man_bits)
{
    return ((static_cast<man_t>(is_normal(src, exp_bits)) << man_bits) | src.man);
}

[[maybe_unused]] static APY_INLINE man_t
true_man(const APyFloatData& src, const APyFloatSpec& spec)
{
    return true_man(src, spec.exp_bits, spec.man_bits);
}

//! The pure exponent (`pure_exp`) is the bit index of the first non-zero bit in a
//! floating-point number, if it exists. It can be thought of as the exponent, in base
//! 2, for the number written using scientific notation. The pure exponent is equal to
//! the true biased exponent for all normal numbers.
[[maybe_unused]] static APY_INLINE std::tuple<std::int64_t, std::size_t>
pure_exp(const APyFloatData& src, const APyFloatSpec& spec)
{
    if (src.exp == 0) {
        std::size_t bw = bit_width(src.man);
        return { std::int64_t(bw) - std::int64_t(spec.bias) - spec.man_bits, bw };
    } else {
        return { std::int64_t(src.exp) - std::int64_t(spec.bias), spec.man_bits + 1 };
    }
}

//! Return a normalized (non subnormal) floating-point copy of `src`. Returns a
//! three-tuple, [ `APyFloatData`, `exp_bits`, `bias` ]
[[maybe_unused]] static APY_INLINE std::tuple<APyFloatData, std::uint8_t, exp_t>
normalize(
    const APyFloatData& src, std::uint8_t exp_bits, std::uint8_t man_bits, exp_t bias
)
{
    if (!(src.exp == 0 && src.man != 0)) { // if not subnormal
        return { src, exp_bits, bias };
    }

    man_t new_man = src.man;
    std::int64_t tmp_exp = true_exp(src, bias);
    const std::size_t man_width = bit_width(new_man);
    std::size_t man_shift = 0;
    if (man_width <= man_bits) {
        man_shift = std::size_t(man_bits) + 1 - man_width;
        new_man <<= man_shift;
        tmp_exp -= std::int64_t(man_shift);
    }

    // Possibly use more exponent bits
    int new_exp_bits = exp_bits;
    exp_t extended_bias = bias;
    auto new_exp = tmp_exp + extended_bias;
    if (new_exp <= 0) {
        const std::uint64_t required_bias = std::uint64_t(bias) + man_shift;
        if (required_bias > std::numeric_limits<exp_t>::max()) {
            throw std::overflow_error("normalize(): exponent bias overflow");
        }
        new_exp_bits = std::max(int(exp_bits) + 1, int(bit_width(required_bias)) + 1);
        extended_bias = exp_t((1ULL << (new_exp_bits - 1)) - 1);
        new_exp = tmp_exp + extended_bias;
    }

    return { APyFloatData { src.sign, exp_t(new_exp), new_man },
             new_exp_bits,
             extended_bias };
}

[[maybe_unused]] static APY_INLINE std::tuple<APyFloatData, std::uint8_t, exp_t>
normalize(const APyFloatData& src, const APyFloatSpec& spec)
{
    return normalize(src, spec.exp_bits, spec.man_bits, spec.bias);
}

//! Return a generalized IEEE-754 bias for `exp_bits`
[[maybe_unused]] static APY_INLINE exp_t ieee_bias(std::uint8_t exp_bits)
{
    return (1ULL << (exp_bits - 1)) - 1;
}

//! Calculate new bias. Assumes new_exp_bits is larger than exp_bits1 and exp_bits2.
[[maybe_unused]] static APY_INLINE exp_t
calc_bias(int new_exp_bits, int exp_bits1, exp_t bias1, int exp_bits2, exp_t bias2)
{
    const auto s1 = (std::uint64_t(bias1) + 1) << (new_exp_bits - exp_bits1);
    const auto s2 = (std::uint64_t(bias2) + 1) << (new_exp_bits - exp_bits2);
    const auto bias = ((s1 + s2) >> 1) - 1;
    if (bias > std::numeric_limits<exp_t>::max()) {
        throw std::overflow_error("calc_bias(): exponent bias overflow");
    }
    return exp_t(bias);
}

//! Calculate new bias. Assumes new_exp_bits is larger than exp_bits1 and exp_bits2.
[[maybe_unused]] static APY_INLINE exp_t
calc_bias(int new_exp_bits, const APyFloatSpec& spec1, const APyFloatSpec& spec2)
{
    return calc_bias(
        new_exp_bits, spec1.exp_bits, spec1.bias, spec2.exp_bits, spec2.bias
    );
}

//! Combine independent format properties for ordinary binary operations.
static APY_INLINE APyFloatSpec
promoted_float_spec(const APyFloatSpec& a, const APyFloatSpec& b)
{
    const auto e = std::max(a.exp_bits, b.exp_bits);
    return { e,
             std::max(a.man_bits, b.man_bits),
             calc_bias(e, a, b),
             a.subnormals || b.subnormals };
}

static APY_INLINE APyFloatSpec accumulator_spec(
    const APyFloatSpec& a,
    const APyFloatSpec& b,
    const std::optional<APyFloatAccumulatorOption>& mode
)
{
    return mode
        ? mode->get_spec(ieee_bias(mode->exp_bits), a.subnormals || b.subnormals)
        : promoted_float_spec(a, b);
}

/* ********************************************************************************** *
 * *                        Floating-point logic operations                         * *
 * ********************************************************************************** */

//! Logical AND
static APY_INLINE APyFloatData
floating_point_logic_and(APyFloatData lhs, APyFloatData rhs)
{
    return { lhs.sign && rhs.sign, lhs.exp & rhs.exp, lhs.man & rhs.man };
}

//! Logical OR
static APY_INLINE APyFloatData
floating_point_logic_or(APyFloatData lhs, APyFloatData rhs)
{
    return { lhs.sign || rhs.sign, lhs.exp | rhs.exp, lhs.man | rhs.man };
}

//! Logical XOR
static APY_INLINE APyFloatData
floating_point_logic_xor(APyFloatData lhs, APyFloatData rhs)
{
    return { bool(lhs.sign ^ rhs.sign), lhs.exp ^ rhs.exp, lhs.man ^ rhs.man };
}

/* ********************************************************************************** *
 * *                     Floating-point quantization functions                      * *
 * ********************************************************************************** */

static APY_INLINE APyFloatData
float_overflow(bool sign, exp_t max_exp, man_t one, QuantizationMode mode)
{
    return do_infinity(mode, sign) ? APyFloatData { sign, max_exp, 0 }
                                   : APyFloatData { sign, max_exp - 1, one - 1 };
}

// Preserve a nonzero discarded tail even for shifts wider than the word.
static APY_INLINE man_t shift_right_sticky(man_t value, std::int64_t shift)
{
    if (shift >= std::int64_t(_MAN_T_SIZE_BITS)) {
        return value != 0;
    }
    return (value >> shift) | ((value & ((man_t(1) << shift) - 1)) != 0);
}

//! Specialized floating-point mantissa quantization functions.
template <QuantizationMode QNTZ, bool SUPPORT_NEGATIVE_BITS_TO_QUANTIZE = false>
[[maybe_unused]] static APY_INLINE auto _qntz_func(
    man_t& man,
    exp_t& exp,
    exp_t max_exp,
    int bits_to_quantize,
    bool sign,
    man_t man_msb_constant,
    man_t sticky_constant
)
{
    if constexpr (SUPPORT_NEGATIVE_BITS_TO_QUANTIZE) {
        if (bits_to_quantize <= 0) {
            man <<= -bits_to_quantize;
            return; // early exit
        }
    }

    // Calculate quantization bit
    man_t G, T, B;
    man_t res_man = man >> bits_to_quantize;
    G = (man >> (bits_to_quantize - 1)) & 1;
    T = (man & sticky_constant) != 0;

    // With no fraction bits the implicit one is the retained bit. At
    // the zero/minimum-normal boundary there is no implicit one yet.
    const bool hidden_lsb = man_msb_constant == 1 && exp != 0;
    if constexpr (QNTZ == QuantizationMode::RND_CONV) {
        B = G & (res_man | hidden_lsb | T);
    } else if constexpr (QNTZ == QuantizationMode::RND_CONV_ODD) {
        B = G & (((res_man | hidden_lsb) ^ 1) | T);
    } else if constexpr (QNTZ == QuantizationMode::TRN_INF) {
        B = sign ? 0 : (G | T);
    } else if constexpr (QNTZ == QuantizationMode::TRN) {
        B = sign ? (G | T) : 0;
    } else if constexpr (QNTZ == QuantizationMode::TRN_AWAY) {
        B = G | T;
    } else if constexpr (QNTZ == QuantizationMode::TRN_ZERO) {
        B = 0;
    } else if constexpr (QNTZ == QuantizationMode::TRN_MAG) {
        B = sign;
    } else if constexpr (QNTZ == QuantizationMode::RND_INF) {
        B = G;
    } else if constexpr (QNTZ == QuantizationMode::RND_ZERO) {
        B = G & T;
    } else if constexpr (QNTZ == QuantizationMode::RND) {
        B = G & (T | !sign);
    } else if constexpr (QNTZ == QuantizationMode::RND_MIN_INF) {
        B = G & (T | sign);
    } else if constexpr (
        QNTZ == QuantizationMode::JAM || QNTZ == QuantizationMode::JAM_UNBIASED
    ) {
        B = 0;
        // A hidden LSB is already odd. Setting the low bit of the empty
        // fraction instead would carry into the exponent.
        if (!hidden_lsb && (QNTZ == QuantizationMode::JAM || T || G)) {
            res_man |= 1;
        }
    } else if constexpr (QNTZ == QuantizationMode::STOCH_WEIGHTED) {
        const auto mask = ((1ULL << bits_to_quantize) - 1);
        const man_t trailing_bits = man & mask;
        const man_t weight = rnd64_fp() & mask;
        B = (trailing_bits + weight) >> bits_to_quantize;
    } else if constexpr (QNTZ == QuantizationMode::STOCH_EQUAL) {
        B = (G || T) ? rnd64_fp() & 1 : 0;
    } else {
        APYTYPES_UNREACHABLE();
    }

    man = res_man;
    man += B;
    if (man & man_msb_constant) {
        ++exp;
        man = 0;
    }

    // Check for overflow. This must always be checked since other methods depend on
    // it.
    if (exp >= max_exp) {
        if (do_infinity(QNTZ, sign)) {
            exp = max_exp;
            man = 0;
        } else {
            exp = max_exp - 1;
            man = man_msb_constant - 1;
        }
    }
}

//! Return a specialized quantization function
[[maybe_unused]] static APY_INLINE auto
get_qntz_func(QuantizationMode qntz, bool support_negative_bits_to_quantize = false)
{
    return dispatch_quantization_mode(qntz, [=](auto mode) {
        constexpr auto Q = decltype(mode)::value;
        return support_negative_bits_to_quantize ? _qntz_func<Q, true>
                                                 : _qntz_func<Q, false>;
    });
}

//! Round a nonzero magnitude below half an ULP. Weighted rounding needs the
//! actual discarded bits and must be handled separately.
[[maybe_unused]] static APY_INLINE man_t
quantize_close_to_zero(bool sign, QuantizationMode quantization)
{
    switch (quantization) {
    case QuantizationMode::TRN_AWAY:
    case QuantizationMode::JAM:
    case QuantizationMode::JAM_UNBIASED:
        return 1;
    case QuantizationMode::TRN:
    case QuantizationMode::TRN_MAG:
        return sign;
    case QuantizationMode::TRN_INF:
        return !sign;
    case QuantizationMode::STOCH_EQUAL:
        return rnd64_fp() & 1;
    default:
        return 0;
    }
}

/* ********************************************************************************** *
 * *                        Floating-point cast functions                           * *
 * ********************************************************************************** */

// Without fraction bits the smallest nonzero magnitude is the first normal.
static APY_INLINE APyFloatData float_zero_or_min(bool sign, int man_bits, bool up)
{
    return { sign, exp_t(!man_bits && up), man_t(man_bits && up) };
}

static APY_INLINE APyFloatData
float_zero_sum(bool sign, const APyFloatSpec& spec, QuantizationMode mode)
{
    return float_zero_or_min(
        sign, spec.man_bits, spec.subnormals && mode == QuantizationMode::JAM
    );
}

static APY_INLINE APyFloatData
float_underflow(bool sign, int man_bits, QuantizationMode mode)
{
    return float_zero_or_min(sign, man_bits, quantize_close_to_zero(sign, mode));
}

// A discarded fraction with n leading zeros can round up only if the
// corresponding n random bits are all ones. Stop at the first mismatch.
static APY_INLINE bool weighted_passes_zeros(std::int64_t n)
{
    while (n >= 64) {
        if (~rnd64_fp() != 0) {
            return false;
        }
        n -= 64;
    }
    return !n || (~rnd64_fp() >> (64 - n)) == 0;
}

// Round the full significand (including its implicit one) at subnormal spacing.
// In particular, do not collapse discarded bits to sticky before weighted rounding.
template <typename Round>
static APY_INLINE APyFloatData round_subnormal(
    bool sign,
    man_t man,
    std::int64_t discard,
    exp_t max_exp,
    int man_bits,
    QuantizationMode mode,
    Round round
)
{
    if (discard <= 0) {
        return { sign, 0, man << -discard };
    }
    if (discard >= 64) {
        if (mode == QuantizationMode::STOCH_WEIGHTED) {
            const bool up = weighted_passes_zeros(discard - 64) && man > ~rnd64_fp();
            return float_zero_or_min(sign, man_bits, up);
        }
        // Keep guard and sticky even when no bits are retained.
        man = shift_right_sticky(man, discard - 63);
        discard = 63;
    }
    exp_t exp = 0;
    const man_t sticky = (man_t(1) << (discard - 1)) - 1;
    round(man, exp, max_exp, int(discard), sign, man_t(1) << man_bits, sticky);
    return { sign, exp, man };
}

//! Cast a floating-point value from one format to another
template <typename QNTZ_FUNC_SIGNATURE>
[[maybe_unused]] static APY_INLINE APyFloatData floating_point_cast(
    const APyFloatData& src,
    const APyFloatSpec& src_spec,
    const APyFloatSpec& dst_spec,
    QuantizationMode qntz,
    QNTZ_FUNC_SIGNATURE qntz_func
)
{
    const exp_t MAX_EXP = (1ULL << dst_spec.exp_bits) - 1;
    // Handle special values first (zero handled later)
    if (is_max_exponent(src, src_spec)) {
        return { src.sign,
                 MAX_EXP,
                 cast_special_mantissa(src.man, 1ULL << dst_spec.man_bits) };
    }

    // Initial values for cast data
    man_t man = src.man;
    std::int64_t exp = std::int64_t(src.exp) - std::int64_t(src_spec.bias)
        + std::int64_t(dst_spec.bias);

    // Normalize the exponent and mantissa if converting from subnormal
    if (src.exp == 0) {
        if (src.man == 0) { // Zero
            return { src.sign, 0, 0 };
        }
        exp_t subn_adjustment = count_trailing_bits(src.man);
        man_t remainder = src.man % (1ULL << subn_adjustment);
        exp_t left_shift_amount = src_spec.man_bits - subn_adjustment;
        exp -= left_shift_amount - 1;
        man = remainder << left_shift_amount;
    }

    if (exp <= 0) {
        if (!dst_spec.subnormals)
            return { src.sign, 0, 0 };
        return round_subnormal(
            src.sign,
            man | (man_t(1) << src_spec.man_bits),
            1 - exp + src_spec.man_bits - dst_spec.man_bits,
            MAX_EXP,
            dst_spec.man_bits,
            qntz,
            qntz_func
        );
    }

    // Quantize the mantissa and return
    const int MAN_BITS_DELTA = src_spec.man_bits - dst_spec.man_bits;
    const man_t LEADING_ONE = (1ULL << dst_spec.man_bits);
    if (exp >= MAX_EXP) {
        return float_overflow(src.sign, MAX_EXP, LEADING_ONE, qntz);
    }
    if (MAN_BITS_DELTA <= 0) {
        return { src.sign, exp_t(exp), (man << -MAN_BITS_DELTA) };
    }

    APyFloatData res { src.sign, exp_t(exp), man };
    const man_t STICKY = (1ULL << (MAN_BITS_DELTA - 1)) - 1;
    qntz_func(res.man, res.exp, MAX_EXP, MAN_BITS_DELTA, res.sign, LEADING_ONE, STICKY);
    return res;
}

//! Cast a floating-point value from one format to another using many pre-computed
//! constants making it suitable for arrays. Specialized for the case where more
//! mantissa bits are used in the result.
template <typename QNTZ_FUNC_SIGNATURE>
[[maybe_unused]] static APY_INLINE APyFloatData array_floating_point_cast_pos_man_delta(
    const APyFloatData& src,
    const APyFloatSpec& src_spec,
    const APyFloatSpec& dst_spec,
    QuantizationMode qntz,
    QNTZ_FUNC_SIGNATURE qntz_func,
    const exp_t SRC_MAX_EXP,
    const exp_t DST_MAX_EXP,
    const man_t DST_LEADING_ONE,
    const int SPEC_MAN_BITS_DELTA,
    const man_t SRC_HIDDEN_ONE,
    const std::int64_t BIAS_DELTA
)
{
    // Handle special values first (zero handled later)
    if (src.exp == SRC_MAX_EXP) {
        return { src.sign, DST_MAX_EXP, src.man }; // Inf or NaN
    }

    // Initial values for cast data
    man_t man = src.man;
    std::int64_t exp;

    // Normalize the exponent and mantissa if converting from subnormal
    if (src.exp == 0) {
        if (src.man == 0) { // Zero
            return { src.sign, 0, 0 };
        }
        exp_t subn_adjustment = count_trailing_bits(src.man);
        man_t remainder = src.man % (1ULL << subn_adjustment);
        exp_t left_shift_amount = src_spec.man_bits - subn_adjustment;
        exp = 1 - BIAS_DELTA - left_shift_amount;
        man = remainder << left_shift_amount;
    } else {
        exp = std::int64_t(src.exp) - BIAS_DELTA;
    }

    if (exp <= 0) {
        if (!dst_spec.subnormals)
            return { src.sign, 0, 0 };
        return round_subnormal(
            src.sign,
            man | SRC_HIDDEN_ONE,
            1 - exp - SPEC_MAN_BITS_DELTA,
            DST_MAX_EXP,
            dst_spec.man_bits,
            qntz,
            qntz_func
        );
    }

    // Shift the mantissa and return
    if (exp >= DST_MAX_EXP) {
        if (do_infinity(qntz, src.sign)) {
            return { src.sign, DST_MAX_EXP, 0 }; // inf
        } else {
            return { src.sign, DST_MAX_EXP - 1, DST_LEADING_ONE - 1 }; // largest normal
        }
    } else { /* exp < DST_MAX_EXP */
        return { src.sign, exp_t(exp), (man << SPEC_MAN_BITS_DELTA) };
    }
}

//! Cast a floating-point value from one format to another using many pre-computed
//! constants making it suitable for arrays. Specialized for the case where fewer
//! mantissa bits are used in the result.
template <typename QNTZ_FUNC_SIGNATURE>
[[maybe_unused]] static APY_INLINE APyFloatData array_floating_point_cast_neg_man_delta(
    const APyFloatData& src,
    const APyFloatSpec& src_spec,
    const APyFloatSpec& dst_spec,
    QuantizationMode qntz,
    QNTZ_FUNC_SIGNATURE qntz_func,
    const exp_t SRC_MAX_EXP,
    const exp_t DST_MAX_EXP,
    const man_t DST_LEADING_ONE,
    const int SPEC_MAN_BITS_DELTA_REV,
    const man_t SRC_HIDDEN_ONE,
    const man_t FINAL_STICKY,
    const std::int64_t BIAS_DELTA
)
{
    // Handle special values first (zero handled later)
    if (src.exp == SRC_MAX_EXP) {
        return { src.sign,
                 DST_MAX_EXP,
                 cast_special_mantissa(src.man, DST_LEADING_ONE) };
    }

    // Initial values for cast data
    man_t man = src.man;
    std::int64_t exp;

    // Normalize the exponent and mantissa if converting from subnormal
    if (src.exp == 0) {
        if (src.man == 0) { // Zero
            return { src.sign, 0, 0 };
        }
        exp_t subn_adjustment = count_trailing_bits(src.man);
        man_t remainder = src.man % (1ULL << subn_adjustment);
        std::int64_t left_shift_amount = src_spec.man_bits - subn_adjustment;
        exp = 1 - BIAS_DELTA - left_shift_amount;
        man = remainder << left_shift_amount;
    } else {
        exp = std::int64_t(src.exp) - BIAS_DELTA;
    }

    if (exp <= 0) {
        if (!dst_spec.subnormals)
            return { src.sign, 0, 0 };
        return round_subnormal(
            src.sign,
            man | SRC_HIDDEN_ONE,
            1 - exp + SPEC_MAN_BITS_DELTA_REV,
            DST_MAX_EXP,
            dst_spec.man_bits,
            qntz,
            qntz_func
        );
    }

    // Check before narrowing: the rebased exponent may not fit in exp_t.
    if (exp >= DST_MAX_EXP) {
        return float_overflow(src.sign, DST_MAX_EXP, DST_LEADING_ONE, qntz);
    }
    APyFloatData res { src.sign, exp_t(exp), man };
    qntz_func(
        res.man,
        res.exp,
        DST_MAX_EXP,
        SPEC_MAN_BITS_DELTA_REV,
        res.sign,
        DST_LEADING_ONE,
        FINAL_STICKY
    );
    return res;
}

//! Combine raw fields after converting both operands to a common format.
//! A change of bias can move a value into or out of the subnormal range.
template <auto Op> struct FloatingPointLogic {
    APyFloatSpec lhs, rhs, result;
    bool cast_lhs = false, cast_rhs = false;
    QuantizationMode mode = QuantizationMode::RND_CONV;
    decltype(get_qntz_func(mode)) round = nullptr;

    FloatingPointLogic(APyFloatSpec a, APyFloatSpec b)
        : lhs(a)
        , rhs(b)
        , result(a)
    {
        if (a != b) {
            result = promoted_float_spec(a, b);
            cast_lhs = lhs != result;
            cast_rhs = rhs != result;
            mode = get_float_quantization_mode();
            round = get_qntz_func(mode);
        }
    }

    APyFloatData operator()(APyFloatData x, APyFloatData y) const
    {
        return result.canonical(
            Op(cast_lhs ? floating_point_cast(x, lhs, result, mode, round) : x,
               cast_rhs ? floating_point_cast(y, rhs, result, mode, round) : y)
        );
    }
};

//! Apply the scalar operation to every component, including both parts of complex
//! values.
template <auto Op, class Array>
static Array
floating_point_array_logic(const Array& lhs, const Array& rhs, std::string_view name)
{
    const FloatingPointLogic<Op> op(lhs.spec(), rhs.spec());
    Array result(
        APyBufferForOverwrite {}, lhs.binary_broadcast_shape(rhs, name), op.result
    );
    const auto components = result._itemsize;
    lhs.broadcast_rows(
        rhs,
        result,
        [&](auto left, auto right, auto dst, auto n, auto lhs_inc, auto rhs_inc) {
            // A rounded cast can consume RNG state on every use. Only cache
            // deterministic conversions of an operand repeated across the row.
            auto row_op = op;
            APyFloatData x[2], y[2];
            if (n > 1 && op.mode != QuantizationMode::STOCH_EQUAL
                && op.mode != QuantizationMode::STOCH_WEIGHTED) {
                if (!lhs_inc && op.cast_lhs) {
                    for (std::size_t c = 0; c < components; ++c) {
                        x[c] = floating_point_cast(
                            left[c], op.lhs, op.result, op.mode, op.round
                        );
                    }
                    left = x;
                    row_op.cast_lhs = false;
                }
                if (!rhs_inc && op.cast_rhs) {
                    for (std::size_t c = 0; c < components; ++c) {
                        y[c] = floating_point_cast(
                            right[c], op.rhs, op.result, op.mode, op.round
                        );
                    }
                    right = y;
                    row_op.cast_rhs = false;
                }
            }
            for (std::size_t i = 0; i < n; ++i) {
                for (std::size_t c = 0; c < components; ++c) {
                    dst[i * components + c] = row_op(
                        left[i * lhs_inc * components + c],
                        right[i * rhs_inc * components + c]
                    );
                }
            }
        }
    );
    return result;
}

template <class Array> static Array floating_point_array_not(const Array& src)
{
    auto result = src.create_array_for_overwrite(src._shape);
    const auto exp_mask = (1ULL << src.spec().exp_bits) - 1;
    const auto man_mask = (1ULL << src.spec().man_bits) - 1;
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < result._data.size(); ++i) {
        const auto& value = src._data[i];
        result._data[i] = src.spec().canonical(
            { !value.sign, exp_t(~value.exp & exp_mask), ~value.man & man_mask }
        );
    }
    return result;
}

//! Widen a floating-point mantissa without changing the sign or exponent.
//! Assumes equal biases, a non-max exponent, and dst_man_bits >= src_man_bits.
[[maybe_unused]] static APY_INLINE APyFloatData widening_man(
    const APyFloatData& src,
    const std::uint8_t src_man_bits,
    const std::uint8_t dst_man_bits
)
{
    return { src.sign, src.exp, src.man << (dst_man_bits - src_man_bits) };
}

//! Cast a floating-point number when it is known that no quantization happens
//! using pre-computed values suitable for arrays
[[maybe_unused]] static APY_INLINE APyFloatData array_floating_point_cast_no_quant(
    const APyFloatData& src,
    const APyFloatSpec& src_spec,
    const exp_t SRC_MAX_EXP,
    const exp_t DST_MAX_EXP,
    const int SPEC_MAN_BITS_DELTA,
    const std::int64_t BIAS_DELTA
)
{
    // Handle special values first
    if (src.exp == SRC_MAX_EXP) {
        return { src.sign, DST_MAX_EXP, src.man }; // Inf or NaN
    }

    // Initial value for exponent
    std::int64_t new_exp;

    // Adjust the exponent and mantissa if converting from a subnormal
    man_t new_man;
    if (src.exp == 0) {
        if (src.man == 0) {
            return { src.sign, 0, 0 };
        }
        const std::int64_t tmp_exp = 1 - BIAS_DELTA;
        const exp_t subn_adjustment = count_trailing_bits(src.man);
        const std::int64_t left_shift_amount = src_spec.man_bits - subn_adjustment;
        if (tmp_exp <= left_shift_amount) {
            // The result remains subnormal
            new_man = src.man << (tmp_exp - 1);
            new_exp = 0;
        } else {
            // The result becomes normal
            new_man = src.man << left_shift_amount;
            new_man &= (1ULL << src_spec.man_bits) - 1;
            new_exp = tmp_exp - left_shift_amount;
        }
    } else {
        new_man = src.man;
        new_exp = std::int64_t(src.exp) - BIAS_DELTA;
    }

    new_man <<= SPEC_MAN_BITS_DELTA;
    return { src.sign, exp_t(new_exp), new_man };
}

//! Return the bit pattern of a floating-point data field. No checks on bit width is
//! done.
[[maybe_unused]] static APY_INLINE std::uint64_t
to_bits_uint64(const APyFloatData& d, std::uint8_t exp_bits, std::uint8_t man_bits)
{
    return (std::uint64_t(d.sign) << (exp_bits + man_bits))
        | (std::uint64_t(d.exp) << man_bits) | std::uint64_t(d.man);
}

[[maybe_unused]] static APY_INLINE nb::int_
apyfloat_to_bits(const APyFloatData& d, std::uint8_t exp_bits, std::uint8_t man_bits)
{
    std::uint64_t higher = 0;
    std::uint64_t lower = d.man;
    const int exp_man_bits = exp_bits + man_bits;

    lower |= (std::uint64_t)d.exp << man_bits;

    if (exp_man_bits < 64) {
        lower |= (std::uint64_t)d.sign << exp_man_bits;
    } else {
        higher |= d.exp >> (64 - man_bits);
        higher |= (std::uint64_t)d.sign << (exp_man_bits - 64);
    }

    auto limb_list = { UINT64_TO_LIMB(lower), UINT64_TO_LIMB(higher) };
    return python_limb_vec_to_long(limb_list.begin(), limb_list.end(), false);
}

//! Fast integer power by squaring.
[[maybe_unused]] static APY_INLINE man_t ipow(man_t base, unsigned int n)
{
    man_t result = 1;
    for (;;) {
        if (n & 1) {
            result *= base;
        }
        n >>= 1;
        if (!n) {
            break;
        }
        base *= base;
    }
    return result;
}

//! Get the number of left shifts needed to make fx>=1.0
[[maybe_unused]] static APY_INLINE unsigned int
leading_zeros_apyfixed(const APyFixed& fx)
{
    const int zeros = fx.leading_zeros() - fx.int_bits();
    return std::max(0, zeros + 1);
}

// Real and interleaved complex arrays use the same component order. Keep
// stochastic casts in that order, including draws for underflow and ties.
static inline void cast_float_components(
    const APyFloatData* src,
    APyFloatData* dst,
    std::size_t count,
    APyFloatSpec input,
    APyFloatSpec output,
    QuantizationMode quantization
)
{
    const auto [exp_bits, man_bits, bias, subnormals] = input;
    const auto [new_exp_bits, new_man_bits, new_bias, new_subnormals] = output;
    const exp_t SRC_MAX_EXP = (1ULL << exp_bits) - 1;
    const exp_t DST_MAX_EXP = (1ULL << new_exp_bits) - 1;
    const int SPEC_MAN_BITS_DELTA = new_man_bits - man_bits;
    const std::int64_t BIAS_DELTA = std::int64_t(bias) - std::int64_t(new_bias);

    // When the entire source range fits, even a subnormal that needs
    // realignment is exact. Do not apply JAM or TRN_MAG to its zero tail.
    const bool exact = (new_subnormals || !subnormals) && new_exp_bits >= exp_bits
        && new_man_bits >= man_bits && new_bias >= bias
        && new_bias - bias <= DST_MAX_EXP - SRC_MAX_EXP;
    std::size_t start = 0;
    if (exact
        || (quantization != QuantizationMode::STOCH_EQUAL
            && quantization != QuantizationMode::STOCH_WEIGHTED)) {
        start = simd::vector_float_convert(
            src,
            dst,
            count,
            { simd::FloatInput::FIELDS, input, sizeof(APyFloatData) },
            output,
            1,
            exact ? QuantizationMode::RND_CONV : quantization
        );
    }
    if (start == count) {
        return;
    }
    if (exact) {
        for (std::size_t i = start; i < count; i++) {
            dst[i] = array_floating_point_cast_no_quant(
                src[i], input, SRC_MAX_EXP, DST_MAX_EXP, SPEC_MAN_BITS_DELTA, BIAS_DELTA
            );
        }
        return;
    }

    const auto quantization_func = get_qntz_func(quantization);
    const man_t DST_LEADING_ONE = (1ULL << new_man_bits);
    const man_t SRC_HIDDEN_ONE = (1ULL << man_bits);

    if (SPEC_MAN_BITS_DELTA >= 0) {
        for (std::size_t i = start; i < count; i++) {
            dst[i] = array_floating_point_cast_pos_man_delta(
                src[i],
                input,
                output,
                quantization,
                quantization_func,
                SRC_MAX_EXP,
                DST_MAX_EXP,
                DST_LEADING_ONE,
                SPEC_MAN_BITS_DELTA,
                SRC_HIDDEN_ONE,
                BIAS_DELTA
            );
        }
    } else {
        const int SPEC_MAN_BITS_DELTA_REV = -SPEC_MAN_BITS_DELTA;
        const man_t FINAL_STICKY = (1ULL << (SPEC_MAN_BITS_DELTA_REV - 1)) - 1;
        for (std::size_t i = start; i < count; i++) {
            dst[i] = array_floating_point_cast_neg_man_delta(
                src[i],
                input,
                output,
                quantization,
                quantization_func,
                SRC_MAX_EXP,
                DST_MAX_EXP,
                DST_LEADING_ONE,
                SPEC_MAN_BITS_DELTA_REV,
                SRC_HIDDEN_ONE,
                FINAL_STICKY,
                BIAS_DELTA
            );
        }
    }
}

//! Translate the quantization mode for floating-point to the fixed-point equivalent.
//! This is used for the mantissa so the sign must be taken into account.
[[maybe_unused]] static APY_INLINE QuantizationMode
translate_quantization_mode(QuantizationMode quantization, bool sign)
{
    switch (quantization) {
    case QuantizationMode::TRN_INF: // TO_POSITIVE
        return sign ? QuantizationMode::TRN : QuantizationMode::TRN_INF;
    case QuantizationMode::TRN: // TO_NEGATIVE
        return sign ? QuantizationMode::TRN_INF : QuantizationMode::TRN;
    case QuantizationMode::RND: // TIES_POS
        return sign ? QuantizationMode::RND_ZERO : QuantizationMode::RND;
    case QuantizationMode::RND_MIN_INF: // TIES_NEG
        return sign ? QuantizationMode::RND : QuantizationMode::RND_ZERO;
    default:
        return quantization;
    }
}

//! Quantize mantissa stored as an `APyFixed`
[[maybe_unused]] static APY_INLINE void quantize_apymantissa(
    APyFixed& apyman, bool sign, int bits, QuantizationMode quantization
)
{
    if (quantization == QuantizationMode::STOCH_WEIGHTED) {
        auto rnd_data = { UINT64_TO_LIMB(rnd64_fp()),
                          UINT64_TO_LIMB(rnd64_fp()),
                          UINT64_TO_LIMB(0) };
        APyFixed rnd_num(64 * 3, 64 - bits, rnd_data);
        apyman = apyman + rnd_num;
        apyman = apyman.cast_no_overflow(2 + bits, 2, QuantizationMode::TRN);
    } else if (quantization == QuantizationMode::STOCH_EQUAL) {
        const int discard = apyman.frac_bits() - bits;
        const bool inexact = discard > 0 && apyman.trailing_zeros() < unsigned(discard);
        apyman = apyman.cast_no_overflow(3 + bits, 3, QuantizationMode::TRN);
        if (inexact && (rnd64_fp() & 1)) {
            apyman.increment_lsb();
        }
    } else {
        quantization = translate_quantization_mode(quantization, sign);
        apyman = apyman.cast_no_overflow(3 + bits, 3, quantization);
    }
}

//! Check that the number of exponent bits is allowed, throw otherwise
[[maybe_unused]] static APY_INLINE std::uint8_t
check_exponent_format(int exp_bits, std::string_view exception_msg_prefix = "apytypes")
{
    if (exp_bits < 1 || unsigned(exp_bits) > _EXP_LIMIT_BITS) {
        std::string msg = fmt::format(
            "{}: exponent bits must be between 1 and {} but {} was given",
            exception_msg_prefix,
            _EXP_LIMIT_BITS,
            exp_bits
        );
        throw nb::value_error(msg.c_str());
    }

    return std::uint8_t(exp_bits);
}

//! Check that the number of mantissa bits is allowed, throw otherwise
[[maybe_unused]] static APY_INLINE std::uint8_t
check_mantissa_format(int man_bits, std::string_view exception_msg_prefix = "apytypes")
{
    if ((unsigned(man_bits) > _MAN_LIMIT_BITS) || (man_bits < 0)) {
        std::string msg = fmt::format(
            "{}: "
            "mantissa bits must be a non-negative integer less or equal to {} but {} "
            "was given",
            exception_msg_prefix,
            _MAN_LIMIT_BITS,
            man_bits

        );
        throw nb::value_error(msg.c_str());
    }

    return std::uint8_t(man_bits);
}

/* ********************************************************************************** *
 * *                           Floating-point conversion                            * *
 * ********************************************************************************** */

// NumPy integer scalars implement __index__ but are not Python int instances.
// Arrays can implement __index__ too; leave them to sequence traversal.
inline std::optional<nb::int_> integer_scalar(nb::handle value)
{
    if (!PyIndex_Check(value.ptr()) || PySequence_Check(value.ptr())) {
        return std::nullopt;
    }
    auto* integer = PyNumber_Index(value.ptr());
    if (!integer) {
        throw nb::python_error();
    }
    return nb::steal<nb::int_>(integer);
}

template <typename RANDOM_ACCESS_ITERATOR_IN>
APyFloatData floating_point_from_fixed_point(
    RANDOM_ACCESS_ITERATOR_IN cbegin_it,
    RANDOM_ACCESS_ITERATOR_IN cend_it,
    int bits,
    int int_bits,
    int exp_bits,
    int man_bits,
    exp_t bias,
    QuantizationMode q_mode = QuantizationMode::RND_CONV,
    bool subnormals = true
)
{
    APY_ASSERT(std::distance(cbegin_it, cend_it) == ptrdiff_t(bits_to_limbs(bits)));

    if (limb_vector_is_zero(cbegin_it, cend_it)) {
        return { 0, 0, 0 };
    }

    // The absolute value of the signed minimum needs one more sign bit.
    // Leave room for the implicit one and a rounding carry in the same buffer.
    const int magnitude_bits = bits + 1;
    ScratchVector<apy_limb_t, 8> magnitude(
        bits_to_limbs(std::max(magnitude_bits, man_bits + 3))
    );
    const bool sign = limb_vector_abs(cbegin_it, cend_it, magnitude.begin());
    const auto zeros = limb_vector_leading_zeros(magnitude.begin(), magnitude.end());
    const int top = int(magnitude.size() * APY_LIMB_SIZE_BITS - zeros - 1);
    std::int64_t exp = std::int64_t(int_bits) - bits + top + bias;

    // At subnormal spacing there is no implicit one. In particular, with no
    // fraction bits the tie between zero and the first normal rounds to zero.
    int shift = man_bits - top;
    if (exp <= 0) {
        if (!subnormals)
            return { sign, 0, 0 };
        if (exp < -std::int64_t(man_bits)) {
            return float_underflow(sign, man_bits, q_mode);
        }
        shift -= 1 - int(exp);
        exp = 0;
    }
    with_limb_width(magnitude.size(), [&](auto width) {
        quantize<decltype(width)::value>(
            magnitude.begin(), magnitude.end(), magnitude_bits, shift, q_mode, rnd64_fx
        );
    });

    // A subnormal carries into the first normal at 1.0, a normal at 2.0.
    const man_t man = limb_vector_to_uint64(magnitude, 0);
    const man_t one = man_t(1) << man_bits;
    exp += man >= (one << (exp != 0));
    const exp_t max_exp = (1ULL << exp_bits) - 1;
    if (exp >= max_exp) {
        return { sign, max_exp, 0 };
    }
    return { sign, exp_t(exp), man & (one - 1) };
}

[[maybe_unused]] static APY_INLINE double
floating_point_to_double(const APyFloatData& data_in, const APyFloatSpec& spec)
{
    constexpr APyFloatSpec double_spec = { 11, 52, 1023 };
    constexpr QuantizationMode qntz = QuantizationMode::RND_CONV;
    const APyFloatData data_double
        = floating_point_cast(data_in, spec, double_spec, qntz, get_qntz_func(qntz));

    double res {};
    set_sign_of_double(res, data_double.sign);
    set_exp_of_double(res, data_double.exp);
    set_man_of_double(res, data_double.man);
    return res;
}

/* ********************************************************************************** *
 * *              Floating-point iterator-based arithmetic functions                * *
 * ********************************************************************************** */

//! Multiply a floating-point value (`data` of `spec`) with 2^(`exp`) efficiently.
//! Correct rounding, as specified by `qntz` and `qntz_func` are guaranteed on
//! floating-point underflow. See cppreference for `scalbn`:
//! https://en.cppreference.com/w/c/numeric/math/scalbn
template <typename QNTZ_FUNC_SIGNATURE>
[[maybe_unused]] static APY_INLINE APyFloatData floating_point_scalbn(
    const APyFloatData& src,
    const APyFloatSpec& src_spec,
    int exp,
    QuantizationMode qntz,
    QNTZ_FUNC_SIGNATURE qntz_func

)
{
    if (is_zero(src) || is_max_exponent(src, src_spec)) {
        // If `src` is +-0, `src` is returned unmodified.
        // If `src` is +-inf, `src` is returned unmodified.
        // If `src` is NaN, NaN is returned.
        return src; // early exit
    }

    APyFloatData res;
    if (exp < 0) {
        /*
         * `exp` < 0:
         *   1) The mantissa may be right shifted if product is subnormal ==>
         *      quantization may happen.
         *   2) Product becomes smaller the floating-point source ==> product can never
         *      overflow to infinity.
         */
        int new_exp = int(src.exp) + exp;
        if (new_exp <= 0 /* result is subnormal */) {
            if (!src_spec.subnormals)
                return { src.sign, 0, 0 };
            res = { src.sign, /* exp = */ 0, src.man };
            int shift = std::min(-new_exp + (src.exp > 0), int(_MAN_LIMIT_BITS));

            // Quantize the result
            if (shift > 0) {
                const exp_t MAX_EXP = (1ULL << src_spec.exp_bits) - 1;
                const man_t STICKY = (1ULL << (shift - 1)) - 1;
                const man_t MSB_CNST = (1ULL << (src_spec.man_bits));
                if (src.exp > 0) {
                    res.man |= MSB_CNST;
                }
                qntz_func(res.man, res.exp, MAX_EXP, shift, res.sign, MSB_CNST, STICKY);
            }
        } else {
            // No quantization, floating-point source is normal and so is the product.
            res = { src.sign, src.exp + exp, src.man };
        }
    } else { /* exp >= 0 */
        /*
         * `exp` >= 0:
         *   1) The mantissa may be left shifted if the source is subnormal ==>
         *      quantization will *never* happen.
         *   2) Product becomes larger than floating-point source ==> floating-point
         *      product may overflow to infinity.
         */
        if (src.exp == 0) {
            int bw = bit_width(src.man);
            int man_shift = std::min(exp, src_spec.man_bits + 1 - bw);
            bool res_is_normal = bw + exp > src_spec.man_bits;
            man_t res_man = (src.man << man_shift) & ((1ULL << src_spec.man_bits) - 1);
            exp_t res_exp = exp - int(man_shift) + res_is_normal;
            res = { src.sign, res_exp, res_man };
        } else { /* src.exp > 0 */
            // Floating-point source is normal, and so is the product.
            res = { src.sign, src.exp + exp, src.man };
        }

        // Handle potential overflowing
        const exp_t MAX_EXP = (1ULL << src_spec.exp_bits) - 1;
        if (res.exp >= MAX_EXP) {
            if (do_infinity(qntz, src.sign)) {
                res = { src.sign, MAX_EXP, 0 }; // inf
            } else {
                res = { src.sign, MAX_EXP - 1, (1ULL << src_spec.man_bits) - 1 };
            }
        }
    }

    return res;
}

//! Iterator-based less-than function, comparing `src1 < src2`
[[maybe_unused]] static APY_INLINE bool floating_point_less_than(
    const APyFloatData& src1,
    const APyFloatSpec& src1_spec,
    const APyFloatData& src2,
    const APyFloatSpec& src2_spec
)
{
    if (is_max_exponent(src1, src1_spec) || is_max_exponent(src2, src2_spec)) {
        if (is_nan(src1, src1_spec.exp_bits) || is_nan(src2, src2_spec.exp_bits)) {
            return false;
        } else {
            const bool src1_is_inf = is_inf(src1, src1_spec);
            const bool src2_is_inf = is_inf(src2, src2_spec);
            if (src1_is_inf && src2_is_inf) {
                return src1.sign && !src2.sign;
            } else {
                return src1_is_inf ? src1.sign : !src2.sign;
            }
        }
    } else if (is_zero(src1)) {
        return is_zero(src2) ? false : !src2.sign;
    } else if (is_zero(src2)) {
        return src1.sign;
    } else if (src1.sign != src2.sign) {
        return src1.sign;
    }

    auto [src1_pure_exp, src1_bw] = pure_exp(src1, src1_spec);
    auto [src2_pure_exp, src2_bw] = pure_exp(src2, src2_spec);
    if (src1_pure_exp == src2_pure_exp) {
        man_t src1_man = true_man(src1, src1_spec) << (_MAN_T_SIZE_BITS - src1_bw);
        man_t src2_man = true_man(src2, src2_spec) << (_MAN_T_SIZE_BITS - src2_bw);
        return src1.sign ? (src1_man > src2_man) : (src1_man < src2_man);
    } else {
        return src1_pure_exp < src2_pure_exp ? !src1.sign : src1.sign;
    }
}

// Rebiasing to any common storage format can lose subnormals or overflow.
// Instead compare the leading bit positions and left-aligned significands.
static APY_INLINE bool floating_point_equal(
    const APyFloatData& x,
    const APyFloatSpec& a,
    const APyFloatData& y,
    const APyFloatSpec& b
)
{
    if (is_zero(x) || is_zero(y)) {
        return is_zero(x) && is_zero(y);
    }
    if (x.sign != y.sign || is_nan(x, a) || is_nan(y, b)) {
        return false;
    }
    if (a == b) {
        return x.exp == y.exp && x.man == y.man;
    }
    if (is_inf(x, a) || is_inf(y, b)) {
        return is_inf(x, a) && is_inf(y, b);
    }
    const auto [ex, bx] = pure_exp(x, a);
    const auto [ey, by] = pure_exp(y, b);
    return ex == ey
        && (true_man(x, a) << (_MAN_T_SIZE_BITS - bx))
        == (true_man(y, b) << (_MAN_T_SIZE_BITS - by));
}

enum class FloatComparison { EQ, NE, LT, LE, GT, GE };

struct FloatComparisonKey {
    std::int64_t exp;
    man_t man;
    bool sign;
    bool nan;

    bool operator==(const FloatComparisonKey& y) const
    {
        return !nan && !y.nan && sign == y.sign && exp == y.exp && man == y.man;
    }

    bool less_than(const FloatComparisonKey& y, bool or_equal) const
    {
        if (nan || y.nan) {
            return false;
        }
        if (sign != y.sign) {
            return sign;
        }
        if (exp != y.exp) {
            return sign ? exp > y.exp : exp < y.exp;
        }
        if (man != y.man) {
            return sign ? man > y.man : man < y.man;
        }
        return or_equal;
    }
};

template <bool SameFormat> struct FloatComparisonFormat {
    APyFloatSpec spec;
    exp_t max_exp = exp_t((1ULL << spec.exp_bits) - 1);
    man_t hidden_one = man_t(1) << spec.man_bits;

    // Scalars and zero-stride rows already have comparison keys.
    const FloatComparisonKey& key(const FloatComparisonKey& x) const { return x; }

    FloatComparisonKey key(const APyFloatData& x) const
    {
        if constexpr (SameFormat) {
            // Raw magnitudes are already ordered. Give both zeros the same sign.
            return {
                x.exp, x.man, x.sign && !is_zero(x), x.exp == max_exp && x.man != 0
            };
        } else {
            // Reserve exponents outside the finite range for zero and infinity.
            if (x.exp == max_exp) {
                return {
                    std::numeric_limits<std::int64_t>::max(), 0, x.sign, x.man != 0
                };
            }
            if (is_zero(x)) {
                return { std::numeric_limits<std::int64_t>::min(), 0, false, false };
            }
            const auto [exp, width] = pure_exp(x, spec);
            const man_t man = x.man | (x.exp ? hidden_one : 0);
            return { exp, man << (_MAN_T_SIZE_BITS - width), x.sign, false };
        }
    }
};

template <
    FloatComparison Op,
    std::size_t Components,
    class Array,
    class RHS,
    bool SameFormat>
static ThirdPartyArray<bool> floating_point_array_compare_impl(
    const Array& lhs,
    const RHS& rhs,
    std::string_view name,
    const FloatComparisonFormat<SameFormat>& a,
    const FloatComparisonFormat<SameFormat>& b
)
{
    namespace nb = nanobind;
    constexpr bool scalar_rhs = !std::is_same_v<Array, RHS>;
    auto compare = [&](const auto* x, const auto* y) {
        if constexpr (Op == FloatComparison::EQ || Op == FloatComparison::NE) {
            for (std::size_t c = 0; c < Components; ++c) {
                if (!(a.key(x[c]) == b.key(y[c]))) {
                    return Op == FloatComparison::NE;
                }
            }
            return Op == FloatComparison::EQ;
        } else {
            static_assert(Components == 1);
            constexpr bool or_equal
                = Op == FloatComparison::LE || Op == FloatComparison::GE;
            if constexpr (Op == FloatComparison::LT || Op == FloatComparison::LE) {
                return a.key(*x).less_than(b.key(*y), or_equal);
            } else {
                return b.key(*y).less_than(a.key(*x), or_equal);
            }
        }
    };

    if constexpr (scalar_rhs) {
        FloatComparisonKey scalar[Components];
        if constexpr (Components == 1) {
            scalar[0] = b.key(rhs.get_data());
        } else {
            scalar[0] = b.key(rhs.real());
            scalar[1] = b.key(rhs.imag());
        }
        auto convert = [&](auto it, auto) { return compare(&*it, scalar); };
        return make_third_party_ndarray(
            lhs.template to_ndarray<bool>(convert, name), get_array_library()
        );
    } else {
        if (lhs._shape == rhs._shape) {
            // No broadcast strides needed, including for empty arrays.
            auto convert = [&](auto it, auto) {
                return compare(&*it, rhs.data() + (it - lhs._data.cbegin()));
            };
            return make_third_party_ndarray(
                lhs.template to_ndarray<bool>(convert, name), get_array_library()
            );
        }
        const auto shape = lhs.binary_broadcast_shape(rhs, name);
        const auto size = fold_shape(shape);
        auto* data = new bool[size];
        nb::capsule owner(data, [](void* p) noexcept {
            delete[] static_cast<bool*>(p);
        });
        BroadcastStrides xs(lhs._shape, shape);
        BroadcastStrides ys(rhs._shape, shape);
        const auto cols = shape.back();
        for (std::size_t row = 0; row < size / cols; ++row) {
            const auto* x = lhs.data() + xs.next_row() * Components;
            const auto* y = rhs.data() + ys.next_row() * Components;
            auto* out = data + row * cols;
            FloatComparisonKey repeated[Components];
            if (!xs.inner() && cols > 1) {
                for (std::size_t c = 0; c < Components; ++c) {
                    repeated[c] = a.key(x[c]);
                }
                for (std::size_t i = 0; i < cols; ++i) {
                    out[i] = compare(repeated, y + i * Components);
                }
            } else if (!ys.inner() && cols > 1) {
                for (std::size_t c = 0; c < Components; ++c) {
                    repeated[c] = b.key(y[c]);
                }
                for (std::size_t i = 0; i < cols; ++i) {
                    out[i] = compare(x + i * Components, repeated);
                }
            } else {
                for (std::size_t i = 0; i < cols; ++i) {
                    out[i] = compare(x + i * Components, y + i * Components);
                }
            }
        }
        nb::ndarray<bool> result(data, shape.size(), shape.data(), owner);
        return make_third_party_ndarray(result, get_array_library());
    }
}

// Compare directly into the boolean output. Subtracting first could round a
// nonzero difference to zero and makes comparisons depend on the rounding mode.
template <FloatComparison Op, std::size_t Components, class Array, class RHS>
static ThirdPartyArray<bool>
floating_point_array_compare(const Array& lhs, const RHS& rhs, std::string_view name)
{
    const auto a = lhs.spec();
    const auto b = rhs.spec();
    if (a == b) {
        const FloatComparisonFormat<true> format { a };
        return floating_point_array_compare_impl<Op, Components>(
            lhs, rhs, name, format, format
        );
    }
    return floating_point_array_compare_impl<Op, Components>(
        lhs,
        rhs,
        name,
        FloatComparisonFormat<false> { a },
        FloatComparisonFormat<false> { b }
    );
}

//! Iterator-based less-than function, comparing `abs(src1) < abs(src2)`
[[maybe_unused]] static APY_INLINE bool floating_point_less_than_abs(
    const APyFloatData& src1,
    const APyFloatSpec& src1_spec,
    const APyFloatData& src2,
    const APyFloatSpec& src2_spec
)
{
    if (is_nan(src1, src1_spec.exp_bits) || is_nan(src2, src2_spec.exp_bits)) {
        return false;
    } else if (is_zero(src2)) {
        return false;
    } else if (is_zero(src1)) {
        return true;
    }

    auto [src1_pure_exp, src1_bw] = pure_exp(src1, src1_spec);
    auto [src2_pure_exp, src2_bw] = pure_exp(src2, src2_spec);
    if (src1_pure_exp == src2_pure_exp) {
        man_t src1_man = true_man(src1, src1_spec) << (_MAN_T_SIZE_BITS - src1_bw);
        man_t src2_man = true_man(src2, src2_spec) << (_MAN_T_SIZE_BITS - src2_bw);
        return src1_man < src2_man;
    } else {
        return src1_pure_exp < src2_pure_exp;
    }
}

//! Memory-based absolute value less-than function, comparing `abs(src1) < abs(src2)`
//! when `src1` and `src2` have the same bit specifiers. This method assumes that
//! neither `src1` nor `src2` are NaN or inf.
[[maybe_unused]] static APY_INLINE bool
floating_point_less_than_abs_same_wl(const APyFloatData& src1, const APyFloatData& src2)
{
    return ((src1.exp == src2.exp) && (src1.man < src2.man)) || (src1.exp < src2.exp);
}

//! Floating-point addition of `src1` and `src2` when they share the exact word length
//! (`exp_bits`, `man_bits`, and `bias`). To use this function, all of the following
//! must be satisfied:
//! * `spec.man_bits + 5 <= _MAN_T_SIZE_BITS`
//! * `qntz != QuantizationMode::STOCH_WEIGHTED`
template <
    const bool SUB = false,
    typename RANDOM_ACCESS_ITERATOR_IN1,
    typename RANDOM_ACCESS_ITERATOR_IN2,
    typename RANDOM_ACCESS_ITERATOR_INOUT,
    typename QNTZ_FUNC_SIGNATURE>
[[maybe_unused]] static APY_INLINE void _floating_point_add_same_wl(
    RANDOM_ACCESS_ITERATOR_IN1 src1,
    RANDOM_ACCESS_ITERATOR_IN2 src2,
    RANDOM_ACCESS_ITERATOR_INOUT dst,
    const APyFloatSpec& spec,
    const QuantizationMode& qntz,
    QNTZ_FUNC_SIGNATURE qntz_func,
    const exp_t MAX_EXP,
    const man_t FINAL_RES_LO,
    const man_t RES_LO,
    const man_t CARRY_RES_LO,
    const man_t MAN_MASK,
    const unsigned NORMALIZATION_CONST
)
{
    // Constexpr sign-flipping logic for conditionally performing subtraction
    constexpr auto GET_SIGN = [](bool sign, bool swap) { return sign ^ (SUB && swap); };

    // Handle the NaN and inf cases
    APyFloatData& z = *dst;
    if (src1->exp == MAX_EXP || src2->exp == MAX_EXP) {
        const bool swap = floating_point_less_than_abs(*src1, spec, *src2, spec);
        const APyFloatData& x = swap ? *src2 : *src1;
        const APyFloatData& y = swap ? *src1 : *src2;
        const bool x_sign = GET_SIGN(x.sign, swap);
        const bool y_sign = GET_SIGN(y.sign, !swap);
        bool x_is_nan = x.exp == MAX_EXP && x.man != 0;
        bool y_is_nan = y.exp == MAX_EXP && y.man != 0;
        bool both_inf = x.exp == MAX_EXP && y.exp == MAX_EXP;
        if (x_is_nan || y_is_nan || (both_inf && x_sign != y_sign)) {
            z = { x_sign, exp_t(MAX_EXP), man_t(1) }; // Set to NaN
        } else {
            bool sign = x.man == 0 ? x_sign : y_sign;
            z = { sign, exp_t(MAX_EXP), man_t(0) }; // Set to inf
        }
        return;
    }

    // Make sure `x` has a bigger absolute value than `y`
    const bool swap = floating_point_less_than_abs_same_wl(*src1, *src2);
    const APyFloatData& x = swap ? *src2 : *src1;
    const APyFloatData& y = swap ? *src1 : *src2;
    const bool x_sign = GET_SIGN(x.sign, swap);
    const bool y_sign = GET_SIGN(y.sign, !swap);
    const bool same_sign = x_sign == y_sign;

    // Tentative exponent
    exp_t new_exp = x.exp + (x.exp == 0);

    // Conditionally add leading one. Also make room for guard bits. Note that
    // `exp` can never be `res_max_exponent` here.
    const man_t mx = (x.exp == 0 ? 0 : RES_LO) | x.man << 3;
    const man_t my = (y.exp == 0 ? 0 : RES_LO) | y.man << 3;

    // Align mantissa based on difference in exponent
    man_t my_aligned;
    const unsigned exp_delta = new_exp - y.exp - (y.exp == 0);
    if (exp_delta <= 3) {
        my_aligned = my >> exp_delta;
    } else if (exp_delta >= _MAN_T_SIZE_BITS) {
        my_aligned = (my != 0);
    } else {
        bool round_bit = ((my << (_MAN_T_SIZE_BITS - exp_delta)) != 0);
        my_aligned = (my >> exp_delta) | round_bit;
    }

    // Perform addition / subtraction
    man_t new_man = same_sign ? mx + my_aligned : mx - my_aligned;

    // Check for carry and cancellation
    if (new_man & CARRY_RES_LO) {
        // Carry
        new_exp++;
    } else if (new_man & RES_LO) {
        // Align mantissa to carry case
        new_man <<= 1;
    } else {
        if (new_man == 0 && !same_sign && x.exp == y.exp) {
            z = float_zero_sum(qntz == QuantizationMode::TRN, spec, qntz);
            return;
        }

        // Cancellation or addition with subnormals
        // Mantissa should be shifted until 1.xx is obtained or new_exp equals 0
        const unsigned man_leading_zeros = leading_zeros(new_man);
        const unsigned shift = man_leading_zeros - NORMALIZATION_CONST;
        if (new_exp > shift) {
            new_man <<= shift + 1;
            new_exp -= shift;
        } else {
            if (!spec.subnormals) {
                z = { x_sign, 0, 0 };
                return;
            }
            new_man <<= new_exp;
            new_exp = 0;
        }
    }
    new_man &= MAN_MASK;

    qntz_func(new_man, new_exp, MAX_EXP, 4, x_sign, FINAL_RES_LO, 7);
    z = { x_sign, new_exp, new_man };
    return;
}

// A source subnormal may be normal at the result bias. Normalize the larger
// operand before alignment so the smaller one's low bits aren't lost to sticky.
static APY_INLINE void
normalize_addend(man_t& mx, std::int64_t& exp, std::int64_t& delta, unsigned bits)
{
    if (mx < (man_t(1) << bits) && exp > 1) {
        const auto shift = std::min<std::int64_t>(bits + 1 - bit_width(mx), exp - 1);
        mx <<= shift;
        delta -= shift;
        exp -= shift;
    }
}

//! Floating-point addition of `src1` and `src2` when they don't share word lengths
//! (any of: `exp_bits`, `man_bits`, and `bias`). To use this function, all of the
//! following must be satisfied:
//! * `dst_spec.man_bits + 5 <= _MAN_T_SIZE_BITS`
//! * `qntz != QuantizationMode::STOCH_WEIGHTED`
template <
    const bool SUB = false,
    typename RANDOM_ACCESS_ITERATOR_IN1,
    typename RANDOM_ACCESS_ITERATOR_IN2,
    typename RANDOM_ACCESS_ITERATOR_INOUT,
    typename QNTZ_FUNC_SIGNATURE>
[[maybe_unused]] static APY_INLINE void _floating_point_add_diff_wl(
    RANDOM_ACCESS_ITERATOR_IN1 src1,
    RANDOM_ACCESS_ITERATOR_IN2 src2,
    RANDOM_ACCESS_ITERATOR_INOUT dst,
    const APyFloatSpec& src1_spec,
    const APyFloatSpec& src2_spec,
    const APyFloatSpec& dst_spec,
    const QuantizationMode& qntz,
    QNTZ_FUNC_SIGNATURE qntz_func,
    const exp_t RES_MAX_EXP,
    const man_t FINAL_RES_LO,
    const man_t RES_LO,
    const man_t CARRY_RES_LO,
    const man_t MAN_MASK,
    const unsigned NORMALIZATION_CONST
)
{
    // Constexpr sign-flipping logic for conditionally performing subtraction
    constexpr auto GET_SIGN = [](bool sign, bool swap) { return sign ^ (SUB && swap); };

    // Make sure `x` has a bigger absolute value than `y`
    const bool swap = floating_point_less_than_abs(*src1, src1_spec, *src2, src2_spec);
    const APyFloatSpec& x_spec = swap ? src2_spec : src1_spec;
    const APyFloatSpec& y_spec = swap ? src1_spec : src2_spec;
    const APyFloatData& x = swap ? *src2 : *src1;
    const APyFloatData& y = swap ? *src1 : *src2;
    const bool x_sign = GET_SIGN(x.sign, swap);
    const bool y_sign = GET_SIGN(y.sign, !swap);
    const bool same_sign = x_sign == y_sign;
    APyFloatData& z = *dst;

    // Handle the NaN and inf cases
    bool x_is_max_exp = is_max_exponent(x, x_spec);
    bool y_is_max_exp = is_max_exponent(y, y_spec);

    if (x_is_max_exp || y_is_max_exp) {
        bool x_man_is_zero = x.man == 0;
        bool y_man_is_zero = y.man == 0;
        bool x_is_nan = x_is_max_exp && !x_man_is_zero;
        bool y_is_nan = y_is_max_exp && !y_man_is_zero;
        // Simplified based on Boolean logic rules
        if (x_is_nan || y_is_nan || (!same_sign && x_is_max_exp && y_is_max_exp)) {
            z = { x_sign, RES_MAX_EXP, 1 }; // NaN
            return;
        } else {
            bool sign = x_is_max_exp ? x_sign : y_sign;
            z = { sign, RES_MAX_EXP, 0 }; // Inf
            return;
        }
    } else if (is_zero(x)) {
        // If `x` is zero, then so is `y`
        const bool res_sign = same_sign ? x_sign : qntz == QuantizationMode::TRN;
        z = float_zero_sum(res_sign, dst_spec, qntz);
        return;
    }

    // Check cancellation. Since we know |x|>= |y|, entering here means same magnitude
    if (!same_sign && !floating_point_less_than_abs(y, y_spec, x, x_spec)) {
        z = float_zero_sum(qntz == QuantizationMode::TRN, dst_spec, qntz);
        return;
    }

    APyFloatData x_wide
        = x_spec == dst_spec ? x : widening_man(x, x_spec.man_bits, dst_spec.man_bits);
    APyFloatData y_wide
        = y_spec == dst_spec ? y : widening_man(y, y_spec.man_bits, dst_spec.man_bits);

    // Tentative exponent
    const std::int64_t x_true_exp = true_exp(x_wide, x_spec.bias);
    std::int64_t new_exp = x_true_exp + dst_spec.bias;
    std::int64_t exp_delta = x_true_exp - true_exp(y_wide, y_spec);
    man_t mx = (x_wide.exp == 0 ? 0 : FINAL_RES_LO) | x_wide.man;
    normalize_addend(mx, new_exp, exp_delta, dst_spec.man_bits);
    if (new_exp > RES_MAX_EXP) {
        z = float_overflow(x_sign, RES_MAX_EXP, FINAL_RES_LO, qntz);
        return;
    }

    // Make room for guard bits.
    mx <<= 3;
    const man_t my = (y_wide.exp == 0 ? 0 : RES_LO) | y_wide.man << 3;

    // Align mantissa based on difference in exponent
    man_t my_aligned;
    if (exp_delta < 0) {
        // A subnormal y can have a higher exponent despite |y| <= |x|.
        // Alignment gives my_aligned <= mx < CARRY_RES_LO.
        my_aligned = my == 0 ? 0 : my << -exp_delta;
    } else if (exp_delta <= 3) {
        my_aligned = my >> exp_delta;
    } else if (exp_delta >= std::int64_t(_MAN_T_SIZE_BITS)) {
        my_aligned = (my != 0);
    } else {
        bool round_bit = ((my << (_MAN_T_SIZE_BITS - exp_delta)) != 0);
        my_aligned = (my >> exp_delta) | (unsigned int)round_bit;
    }

    // Perform addition / subtraction
    man_t new_man = same_sign ? mx + my_aligned : mx - my_aligned;

    // Round at the destination subnormal scale only after summing the operands.
    if (new_exp < 0) {
        new_man = shift_right_sticky(new_man, -new_exp);
        new_exp = 0;
    }

    // Check for carry and cancellation
    if (new_man & CARRY_RES_LO) {
        new_exp++;
    } else if (new_exp != 0 && (new_man & RES_LO)) {
        new_man <<= 1;
    } else {
        // Mantissa should be shifted
        // until 1.xx is obtained or new_exp equals 0.
        const unsigned man_leading_zeros = leading_zeros(new_man);
        const unsigned shift = man_leading_zeros - NORMALIZATION_CONST;
        if (new_exp > shift) {
            new_man <<= shift + 1;
            new_exp -= shift;
        } else {
            if (!dst_spec.subnormals) {
                z = { x_sign, 0, 0 };
                return;
            }
            new_man <<= new_exp;
            new_exp = 0;
        }
    }
    new_man &= MAN_MASK;

    exp_t res_exp = exp_t(new_exp);
    qntz_func(new_man, res_exp, RES_MAX_EXP, 4, x_sign, FINAL_RES_LO, 7);
    z = { x_sign, res_exp, new_man };
    return;
}

// Finite operands, ordered by magnitude, with their significands at the result
// precision. Two low bits fit even at 61 mantissa bits; keep the alignment
// remainder separately so a subtraction can normalize left without losing a tie.
static APY_FORCE_INLINE APyFloatData add_wide_significands(
    man_t mx,
    man_t my,
    std::int64_t delta,
    std::int64_t exp,
    unsigned bits,
    exp_t max_exp,
    bool sign,
    bool same_sign,
    QuantizationMode qntz,
    decltype(get_qntz_func(qntz)) round,
    bool subnormals = true
)
{
    const man_t one = man_t(1) << bits;
    mx <<= 2;
    my <<= 2;
    bool sticky = false;
    if (delta <= 0) {
        // |y| <= |x|, so the aligned significand still fits.
        my <<= -delta;
    } else if (delta < std::int64_t(_MAN_T_SIZE_BITS)) {
        sticky = (my & ((man_t(1) << delta) - 1)) != 0;
        my >>= delta;
    } else {
        sticky = my != 0;
        my = 0;
    }

    // For subtraction, borrow one unit if any fraction was discarded: the
    // remaining positive tail is then represented by the same sticky flag.
    man_t sum = same_sign ? mx + my : mx - my - sticky;
    const bool carry = (same_sign && sum < mx) || ((sum >> 2) >= 2 * one);
    if (carry) {
        sticky |= (sum & 1) != 0;
        sum = (sum >> 1) | (one << 2);
        ++exp;
    }
    if (exp <= 0) {
        sum = shift_right_sticky(sum, 1 - exp);
        exp = 0;
    } else if (sum < (one << 2)) {
        const unsigned shift = bits + 3 - bit_width(sum);
        sum <<= std::min<std::int64_t>(shift, exp - 1);
        exp = exp > shift ? exp - shift : 0;
    }
    if (!subnormals && !exp)
        return { sign, 0, 0 };
    if (exp >= max_exp) {
        return do_infinity(qntz, sign) ? APyFloatData { sign, max_exp, 0 }
                                       : APyFloatData { sign, max_exp - 1, one - 1 };
    }
    man_t man = (sum & ((one << 2) - 1)) | man_t(sticky);
    exp_t result_exp = exp_t(exp);
    round(man, result_exp, max_exp, 2, sign, one, 1);
    return { sign, result_exp, man };
}

// Ordered significands with three alignment bits and room for a carry.
// The packed loop always has at least one explicit fraction bit.
template <bool PACKED, typename Word>
static APY_FORCE_INLINE APyFloatData add_short_significands_rne(
    Word mx,
    Word my,
    unsigned delta,
    exp_t exp,
    unsigned m,
    exp_t max_exp,
    bool sign,
    bool same_sign
)
{
    constexpr unsigned width = std::numeric_limits<Word>::digits;
    const auto one = Word(1) << m;
    const auto sticky = (my & ((Word(1) << delta) - 1)) != 0;
    const auto aligned = (my >> delta) | Word(sticky);
    const auto sum = same_sign ? mx + aligned : mx - aligned;
    if (!sum) {
        return { false, 0, 0 }; // Exact cancellation under ties-to-even.
    }

    // Normalize to the carry position, stopping at the subnormal boundary.
    const unsigned shift = unsigned(leading_zeros(sum)) - (width - (m + 5));
    auto result_exp = exp >= shift ? exp + 1 - shift : 0;
    const auto normalized = sum << std::min(shift, exp);
    const auto fraction = normalized & ((one << 4) - 1);
    // For m == 0 the retained bit is the implicit one, masked out of fraction.
    const auto retained = PACKED ? fraction : normalized;
    const auto rounded = (fraction + 7 + ((retained >> 4) & 1)) >> 4;
    result_exp += rounded == one;
    return { sign, result_exp, result_exp >= max_exp ? 0 : rounded & (one - 1) };
}

// Finite operands in the same format need neither rebiasing nor widening.
template <bool SUB, bool WIDE>
static APY_FORCE_INLINE APyFloatData add_same_spec_rne(
    const APyFloatData& a, const APyFloatData& b, unsigned bits, exp_t max_exp
)
{
    const bool swap = floating_point_less_than_abs_same_wl(a, b);
    const auto& x = swap ? b : a;
    const auto& y = swap ? a : b;
    const bool sign = x.sign != (SUB && swap);
    const bool same_sign = a.sign == (b.sign != SUB);
    if (is_zero(y)) {
        return { sign && (same_sign || !is_zero(x)), x.exp, x.man };
    }
    // The smallest normal and all subnormals have the same scale.
    const auto ex = x.exp + (x.exp == 0);
    const auto ey = y.exp + (y.exp == 0);
    const auto one = man_t(1) << bits;
    const auto mx = x.man | (x.exp ? one : 0);
    const auto my = y.man | (y.exp ? one : 0);
    if constexpr (WIDE) {
        if (!same_sign && x.exp == y.exp && x.man == y.man) {
            return { false, 0, 0 };
        }
        return add_wide_significands(
            mx,
            my,
            ex - ey,
            ex,
            bits,
            max_exp,
            sign,
            same_sign,
            QuantizationMode::RND_CONV,
            _qntz_func<QuantizationMode::RND_CONV>
        );
    } else {
        // The shifted significand uses at most 63 bits. Larger shifts leave
        // only sticky, so clamp to the largest valid shift.
        const auto delta = std::min(ex - ey, unsigned(_MAN_T_SIZE_BITS - 1));
        return add_short_significands_rne<false>(
            mx << 3, my << 3, delta, ex, bits, max_exp, sign, same_sign
        );
    }
}

// Select the finite fast path once per row. Only varying operands need field
// checks in the loop. Special or out-of-format fields use the original adder.
template <
    bool SUB,
    bool WIDE,
    std::size_t X_INC,
    std::size_t Y_INC,
    std::size_t Z_INC,
    class F>
static APY_INLINE void add_unpacked_loop(
    const APyFloatData* x,
    const APyFloatData* y,
    APyFloatData* z,
    std::size_t n,
    bool same_spec_rne,
    unsigned bits,
    exp_t max_exp,
    F fallback
)
{
    if (!n) {
        return;
    }
    const auto one = man_t(1) << bits;
    auto finite = [=](const APyFloatData& v) { return v.exp < max_exp && v.man < one; };
    if (!same_spec_rne || (!X_INC && !finite(*x)) || (!Y_INC && !finite(*y))) {
        for (std::size_t i = 0; i < n; ++i) {
            fallback(x + i * X_INC, y + i * Y_INC, z + i * Z_INC);
        }
        return;
    }
    for (std::size_t i = 0; i < n; ++i) {
        const auto& a = x[i * X_INC];
        const auto& b = y[i * Y_INC];
        if ((!X_INC || finite(a)) && (!Y_INC || finite(b))) {
            z[i * Z_INC] = add_same_spec_rne<SUB, WIDE>(a, b, bits, max_exp);
        } else {
            fallback(&a, &b, z + i * Z_INC);
        }
    }
}

//! Addition/subtraction for wide significands or stochastic rounding modes
//! not handled by the short adders.
template <
    const bool SUB = false,
    typename RANDOM_ACCESS_ITERATOR_IN1,
    typename RANDOM_ACCESS_ITERATOR_IN2,
    typename RANDOM_ACCESS_ITERATOR_INOUT>
[[maybe_unused]] static APY_INLINE void _floating_point_add_general(
    RANDOM_ACCESS_ITERATOR_IN1 src1,
    RANDOM_ACCESS_ITERATOR_IN2 src2,
    RANDOM_ACCESS_ITERATOR_INOUT dst,
    const APyFloatSpec& src1_spec,
    const APyFloatSpec& src2_spec,
    const APyFloatSpec& dst_spec,
    const QuantizationMode& qntz,
    const exp_t RES_MAX_EXP,
    decltype(get_qntz_func(qntz)) round
)
{

    // Constexpr sign-flipping logic for conditionally performing subtraction
    constexpr auto GET_SIGN = [](bool sign, bool swap) { return sign ^ (SUB && swap); };

    // Make sure `x` has a bigger absolute value than `y`
    const bool swap = floating_point_less_than_abs(*src1, src1_spec, *src2, src2_spec);
    const APyFloatSpec& x_spec = swap ? src2_spec : src1_spec;
    const APyFloatSpec& y_spec = swap ? src1_spec : src2_spec;
    const APyFloatData& x = swap ? *src2 : *src1;
    const APyFloatData& y = swap ? *src1 : *src2;
    const bool x_sign = GET_SIGN(x.sign, swap);
    const bool y_sign = GET_SIGN(y.sign, !swap);
    APyFloatData& z = *dst;
    const bool same_sign = x_sign == y_sign;

    // Handle the NaN and inf cases
    const bool x_is_max_exp = is_max_exponent(x, x_spec);
    const bool y_is_max_exp = is_max_exponent(y, y_spec);

    if (x_is_max_exp || y_is_max_exp) {
        const bool x_man_is_zero = x.man == 0;
        const bool y_man_is_zero = y.man == 0;
        const bool x_is_nan = x_is_max_exp && !x_man_is_zero;
        const bool y_is_nan = y_is_max_exp && !y_man_is_zero;
        // Simplified based on Boolean logic rules
        if (x_is_nan || y_is_nan || (!same_sign && x_is_max_exp && y_is_max_exp)) {
            z = { x_sign, RES_MAX_EXP, 1 }; // NaN
            return;
        } else {
            const bool sign = x_is_max_exp ? x_sign : y_sign;
            z = { sign, RES_MAX_EXP, 0 }; // Inf
            return;
        }
    } else if (is_zero(x)) {
        // If `x` is zero, then so is `y`
        const bool res_sign = same_sign ? x_sign : qntz == QuantizationMode::TRN;
        z = float_zero_sum(res_sign, dst_spec, qntz);
        return;
    }

    if (!same_sign && !floating_point_less_than_abs(y, y_spec, x, x_spec)) {
        z = float_zero_sum(qntz == QuantizationMode::TRN, dst_spec, qntz);
        return;
    }

    APyFloatData x_wide
        = x_spec == dst_spec ? x : widening_man(x, x_spec.man_bits, dst_spec.man_bits);
    APyFloatData y_wide
        = y_spec == dst_spec ? y : widening_man(y, y_spec.man_bits, dst_spec.man_bits);

    const std::int64_t x_true_exp = true_exp(x_wide, x_spec.bias);
    const std::int64_t y_true_exp = true_exp(y_wide, y_spec.bias);
    std::int64_t exp_delta = is_zero(y) ? 0 : x_true_exp - y_true_exp;

    std::int64_t new_exp = x_true_exp + dst_spec.bias;
    man_t mx = true_man(x_wide, dst_spec);
    man_t my = true_man(y_wide, dst_spec);
    // A subnormal's unnormalized exponent can exceed the destination maximum
    // even when its leading bit is well within range.
    normalize_addend(mx, new_exp, exp_delta, dst_spec.man_bits);
    if (new_exp > RES_MAX_EXP) {
        z = float_overflow(x_sign, RES_MAX_EXP, man_t(1) << dst_spec.man_bits, qntz);
        return;
    }

    if (round) {
        z = add_wide_significands(
            mx,
            my,
            exp_delta,
            new_exp,
            dst_spec.man_bits,
            RES_MAX_EXP,
            x_sign,
            same_sign,
            qntz,
            round,
            dst_spec.subnormals
        );
        return;
    }

    const APyFixed apy_mx(2 + dst_spec.man_bits, 2, { UINT64_TO_LIMB(mx) });
    const APyFixed apy_my(2 + dst_spec.man_bits, 2 - exp_delta, { UINT64_TO_LIMB(my) });

    // Perform addition/subtraction
    auto apy_res = same_sign ? apy_mx + apy_my : apy_mx - apy_my;

    if (new_exp <= 0) {
        apy_res >>= unsigned(1 - new_exp);
        new_exp = 0;
    } else if (apy_res.positive_greater_than_equal_pow2(1)) {
        new_exp++;
        apy_res >>= 1;
    } else {
        // Check for cancellation by counting the number of left shifts needed
        // to make fx>=1.0
        const unsigned leading_zeros = leading_zeros_apyfixed(apy_res);
        if (leading_zeros) {
            if (new_exp > leading_zeros) {
                new_exp -= leading_zeros;
                apy_res <<= leading_zeros;
            } else {
                // The result will be a subnormal
                // -1 is for compensating that 1.xx is not desired here
                apy_res <<= int(new_exp - 1);
                new_exp = 0;
            }
        }
    }

    if (!dst_spec.subnormals && !new_exp
        && !apy_res.positive_greater_than_equal_pow2(0)) {
        z = { x_sign, 0, 0 };
        return;
    }
    // Quantize mantissa
    quantize_apymantissa(apy_res, x_sign, dst_spec.man_bits, qntz);

    // Carry from quantization. In practice, the exponent will never be
    // incremented twice
    if (apy_res.positive_greater_than_equal_pow2(1)) {
        new_exp++;
        apy_res >>= 1;
    }

    // Check for overflow
    if (new_exp >= RES_MAX_EXP) {
        if (do_infinity(qntz, x_sign)) {
            z = { x_sign, RES_MAX_EXP, 0 };
            return;
        } else {
            z = { x_sign, RES_MAX_EXP - 1, (1ULL << dst_spec.man_bits) - 1 };
            return;
        }
    }

    // Remove leading one
    if (apy_res.positive_greater_than_equal_pow2(0)) {
        // Check if subnormal is promoted to normal
        if (new_exp == 0) {
            new_exp = 1;
            // apy_res is not shifted since the exponent have the same scale:
            // normal: 1-b, subnormal: 1-b.
        }
        apy_res = apy_res - FX_ONE;
    }

    z = { x_sign, exp_t(new_exp), apy_res.get_lsbs() };
    return;
}

//! Floating-point multiplication of `src1` and `src2` for when the mantissa product fit
//! a single limb , i.e., `src1_spec.man_bits + src2_spec.man_bits <= _MAN_LIMIT_BITS`.
template <
    typename RANDOM_ACCESS_ITERATOR_IN1,
    typename RANDOM_ACCESS_ITERATOR_IN2,
    typename RANDOM_ACCESS_ITERATOR_INOUT,
    typename QNTZ_FUNC_SIGNATURE>
[[maybe_unused]] static APY_INLINE void _floating_point_mul_short(
    RANDOM_ACCESS_ITERATOR_IN1 src1,
    RANDOM_ACCESS_ITERATOR_IN2 src2,
    RANDOM_ACCESS_ITERATOR_INOUT dst,
    const APyFloatSpec& src1_spec,
    const APyFloatSpec& src2_spec,
    const APyFloatSpec& dst_spec,
    const QuantizationMode& qntz,
    QNTZ_FUNC_SIGNATURE qntz_func,
    const unsigned SUM_MAN_BITS,
    const exp_t SRC1_MAX_EXP,
    const exp_t SRC2_MAX_EXP,
    const exp_t RES_MAX_EXP,
    const man_t TWO,
    const man_t TWO_BEFORE,
    const man_t ONE_BEFORE,
    const man_t TWO_RES,
    const int MAN_DELTA,
    const man_t STICKY,
    const int64_t BIAS_TERM
)
{
    const APyFloatData& x = *src1;
    const APyFloatData& y = *src2;
    APyFloatData& z = *dst;

    // Compute result sign
    bool res_sign = x.sign ^ y.sign;
    const bool x_is_subnormal = (x.exp == 0);
    const bool x_is_max_exp = (x.exp == SRC1_MAX_EXP);
    const bool y_is_subnormal = (y.exp == 0);
    const bool y_is_max_exp = (y.exp == SRC2_MAX_EXP);
    if (x_is_max_exp || y_is_max_exp || x_is_subnormal || y_is_subnormal) {
        const bool x_man_is_zero = x.man == 0;
        const bool y_man_is_zero = y.man == 0;
        const bool x_is_nan = x_is_max_exp && !x_man_is_zero;
        const bool y_is_nan = y_is_max_exp && !y_man_is_zero;
        const bool x_is_zero = x_is_subnormal && x_man_is_zero;
        const bool y_is_zero = y_is_subnormal && y_man_is_zero;
        // Simplified based on Boolean logic rules
        if (x_is_nan || y_is_nan || (x_is_max_exp && y_is_zero)
            || (y_is_max_exp && x_is_zero)) {
            // Set to NaN
            z = { res_sign, RES_MAX_EXP, 1 };
            return; // early exit
        } else if (x_is_max_exp || y_is_max_exp) {
            // Set to inf
            z = { res_sign, RES_MAX_EXP, 0 };
            return; // early exit
        } else if (x_is_zero || y_is_zero) {
            // Set to zero
            z = { res_sign, 0, 0 };
            return; // early exit
        }
    }

    // Tentative mantissa and exponent
    man_t mx = (man_t(!x_is_subnormal) << src1_spec.man_bits) | x.man;
    man_t my = (man_t(!y_is_subnormal) << src2_spec.man_bits) | y.man;
    man_t new_man = mx * my;
    std::int64_t tmp_exp = std::int64_t(x.exp) + std::int64_t(y.exp) + x_is_subnormal
        + y_is_subnormal + BIAS_TERM;

    // Check result from multiplication larger than/equal two
    if (new_man & TWO_BEFORE) {
        tmp_exp++;
        new_man <<= 1;
    } else if (new_man & ONE_BEFORE) {
        // Align with longer result
        new_man <<= 2;
    } else {
        // One or two of the operands were subnormal. If the exponent is
        // positive, the result is normalized by left-shifting until the
        // exponent is zero or the mantissa is 1.xx
        std::int64_t leading_zeros = 1 + SUM_MAN_BITS - bit_width(new_man);
        int shift = std::max(std::min(tmp_exp, leading_zeros), std::int64_t(0));
        tmp_exp -= shift;
        new_man <<= shift + 2; // + 2 to align with longer result
    }

    if (tmp_exp <= 0) {
        if (!dst_spec.subnormals) {
            z = { res_sign, 0, 0 };
            return;
        }
        if (tmp_exp < -std::int64_t(dst_spec.man_bits)
            && qntz != QuantizationMode::STOCH_WEIGHTED) {
            z = float_underflow(res_sign, dst_spec.man_bits, qntz);
            return;
        }
        z = round_subnormal(
            res_sign,
            new_man,
            MAN_DELTA + 1 - tmp_exp,
            RES_MAX_EXP,
            dst_spec.man_bits,
            qntz,
            qntz_func
        );
        return;
    } else if (tmp_exp >= RES_MAX_EXP) {
        z = float_overflow(res_sign, RES_MAX_EXP, TWO_RES, qntz);
        return;
    }

    exp_t res_exp = exp_t(tmp_exp);
    new_man &= TWO - 1;

    qntz_func(new_man, res_exp, RES_MAX_EXP, MAN_DELTA, res_sign, TWO_RES, STICKY);
    z = { res_sign, res_exp, new_man };
    return;
}

// Exact 64 x 64 product as (high, low), independent of the configured limb size.
static APY_INLINE std::pair<man_t, man_t> wide_mantissa_product(man_t x, man_t y)
{
#if COMPILER_LIMB_SIZE == 64
    const auto [hi, lo] = long_unsigned_mult(x, y);
    return { hi, lo };
#elif defined(__SIZEOF_INT128__)
    const auto product = static_cast<unsigned __int128>(x) * y;
    return { man_t(product >> 64), man_t(product) };
#elif defined(_MSC_VER) && defined(_M_X64)
    man_t hi;
    const auto lo = _umul128(x, y, &hi);
    return { hi, lo };
#else
    const apy_limb_t a[] = { UINT64_TO_LIMB(x) };
    const apy_limb_t b[] = { UINT64_TO_LIMB(y) };
    std::array<apy_limb_t, 4> product {};
    unsigned_product<true>(product.data(), a, 2, b, 2);
    return { limb_vector_to_uint64(product, 2), limb_vector_to_uint64(product, 0) };
#endif
}

//! Floating-point multiplication of `src1` and `src2`. This is the most general
//! low-level multiplication function to use only when others won't work.
template <
    typename RANDOM_ACCESS_ITERATOR_IN1,
    typename RANDOM_ACCESS_ITERATOR_IN2,
    typename RANDOM_ACCESS_ITERATOR_INOUT>
[[maybe_unused]] static APY_INLINE void _floating_point_mul_general(
    RANDOM_ACCESS_ITERATOR_IN1 src1,
    RANDOM_ACCESS_ITERATOR_IN2 src2,
    RANDOM_ACCESS_ITERATOR_INOUT dst,
    const APyFloatSpec& src1_spec,
    const APyFloatSpec& src2_spec,
    const APyFloatSpec& dst_spec,
    const QuantizationMode& qntz,
    const exp_t SRC1_MAX_EXP,
    const exp_t SRC2_MAX_EXP,
    const exp_t RES_MAX_EXP
)
{
    const APyFloatData& x = *src1;
    const APyFloatData& y = *src2;
    APyFloatData& z = *dst;

    // Compute result sign
    bool res_sign = x.sign ^ y.sign;

    const bool x_is_subnormal = (x.exp == 0);
    const bool x_is_max_exp = (x.exp == SRC1_MAX_EXP);
    const bool y_is_subnormal = (y.exp == 0);
    const bool y_is_max_exp = (y.exp == SRC2_MAX_EXP);
    if (x_is_max_exp || y_is_max_exp || x_is_subnormal || y_is_subnormal) {
        const bool x_has_zero_man = x.man == 0;
        const bool y_has_zero_man = y.man == 0;
        const bool x_is_nan = x_is_max_exp && !x_has_zero_man;
        const bool y_is_nan = y_is_max_exp && !y_has_zero_man;
        const bool x_is_zero = x_is_subnormal && x_has_zero_man;
        const bool y_is_zero = y_is_subnormal && y_has_zero_man;
        // Simplified based on Boolean logic rules
        if (x_is_nan || y_is_nan || (x_is_max_exp && y_is_zero)
            || (y_is_max_exp && x_is_zero)) {
            // Set to NaN
            z = { res_sign, RES_MAX_EXP, 1 };
            return; // early exit
        } else if (x_is_max_exp || y_is_max_exp) {
            // Set to inf
            z = { res_sign, RES_MAX_EXP, 0 };
            return; // early exit
        } else if (x_is_zero || y_is_zero) {
            // Set to zero
            z = { res_sign, 0, 0 };
            return; // early exit
        }
    }

    // Normalize both inputs
    auto [norm_x, norm_x_exp_bits, norm_x_bias] = normalize(x, src1_spec);
    auto [norm_y, norm_y_exp_bits, norm_y_bias] = normalize(y, src2_spec);

    // Tentative exponent
    std::int64_t new_exp = ((std::int64_t)norm_x.exp - (std::int64_t)norm_x_bias)
        + ((std::int64_t)norm_y.exp - (std::int64_t)norm_y_bias) + dst_spec.bias;

    const man_t mx = true_man(norm_x, norm_x_exp_bits, src1_spec.man_bits);
    const man_t my = true_man(norm_y, norm_y_exp_bits, src2_spec.man_bits);

    constexpr auto MAN_LIMBS = 2 * POSIX_CHAR_BITS * sizeof(man_t) / COMPILER_LIMB_SIZE;
    APyFixedSpec man_spec = { 4 + src1_spec.man_bits + src2_spec.man_bits, 4 };
    const auto [hi, lo] = wide_mantissa_product(mx, my);
    std::array<apy_limb_t, MAN_LIMBS> man { UINT64_TO_LIMB(lo), UINT64_TO_LIMB(hi) };

    constexpr unsigned LIMB_SIZE = COMPILER_LIMB_SIZE;

    // Check result from multiplication larger than/equal two
    unsigned pow2 = man_spec.bits - man_spec.int_bits + 1;
    if (man[pow2 / LIMB_SIZE] >= (apy_limb_t(1) << (pow2 % LIMB_SIZE))) {
        man_spec.int_bits -= 1;
        new_exp++;
    }

    // Bound the subnormal shift before narrowing it to the fixed-point format.
    if (new_exp <= 0) {
        if (!dst_spec.subnormals) {
            z = { res_sign, 0, 0 };
            return;
        }
        const auto half_min_exp = -std::int64_t(dst_spec.man_bits);
        if (new_exp < half_min_exp) {
            if (qntz != QuantizationMode::STOCH_WEIGHTED) {
                z = float_underflow(res_sign, dst_spec.man_bits, qntz);
                return;
            }
            if (!weighted_passes_zeros(half_min_exp - new_exp)) {
                z = { res_sign, 0, 0 };
                return;
            }
            new_exp = half_min_exp;
        }
        man_spec.int_bits -= int(1 - new_exp);
        new_exp = 0;
    }

    // Quantize the mantissa
    auto qntz_fl = translate_quantization_mode(qntz, res_sign);
    auto res_bits = 3 + dst_spec.man_bits;
    constexpr auto width
        = MAN_LIMBS == 2 ? LimbWidth::DOUBLE_LIMB : LimbWidth::MULTI_LIMB;
    const int left_shift = dst_spec.man_bits - (man_spec.bits - man_spec.int_bits);
    // The fixed-point equal-probability quantizer flips a coin on every
    // right shift. Floating-point rounding must leave exact products alone.
    if (qntz == QuantizationMode::STOCH_EQUAL && left_shift < 0
        && !limb_vector_or_reduce<width>(man.begin(), man.end(), -left_shift)) {
        qntz_fl = QuantizationMode::TRN;
    }
    quantize<width>(
        std::begin(man), std::end(man), man_spec.bits, left_shift, qntz_fl, rnd64_fp
    );
    // Fixed-point quantization sees a positive magnitude, not the result sign.
    if (qntz == QuantizationMode::TRN_MAG && res_sign) {
        limb_vector_increment<width>(man.begin(), man.end());
    }
    man_spec.bits = res_bits;
    man_spec.int_bits = 3;

    // Carry from quantization
    pow2 = dst_spec.man_bits + 1;
    if (man[pow2 / LIMB_SIZE] >= (apy_limb_t(1) << (pow2 % LIMB_SIZE))) {
        new_exp++;
        man_spec.int_bits -= 1;
    }

    // Handle overflow to infinity/float max
    if (new_exp >= RES_MAX_EXP) {
        if (do_infinity(qntz, res_sign)) {
            z = { res_sign, RES_MAX_EXP, 0 };
        } else {
            z = { res_sign, RES_MAX_EXP - 1, (1ULL << dst_spec.man_bits) - 1 };
        }
        return;
    }

    // Remove leading one
    pow2 = man_spec.bits - man_spec.int_bits;
    if (man[pow2 / LIMB_SIZE] >= (apy_limb_t(1) << (pow2 % LIMB_SIZE))) {
        man[pow2 / LIMB_SIZE] -= (apy_limb_t(1) << (pow2 % LIMB_SIZE));
        if (new_exp == 0) {
            new_exp = 1;
        }
    }

    z = { res_sign, exp_t(new_exp), man_t(limb_vector_to_uint64(man, 0)) };
    return;
}

struct FixedMantissaDivision {
    using Mantissa = APyFixed;

    // Both fixed operands have two integer bits, so their quotient has as many
    // fractional bits as the numerator has total bits.
    static constexpr int width(int man_bits) { return 2 + 64 + man_bits; }

    static APyFixed mantissa(man_t m, int bits)
    {
        return APyFixed(width(bits), 2, { UINT64_TO_LIMB(m) });
    }

    void operator()(
        APyFloatData& z,
        const APyFixed& apy_mx,
        const APyFixed& apy_my,
        std::int64_t& new_exp,
        const exp_t& RES_MAX_EXP,
        const bool& sign,
        const APyFloatSpec& z_spec,
        const QuantizationMode& qntz
    ) const
    {
        APyFixed apy_man_res = apy_mx / apy_my;

        // The result from the division will be in (1/2, 2) so normalization may be
        // required.
        if (!apy_man_res.positive_greater_than_equal_pow2(0)) {
            apy_man_res <<= 1;
            new_exp--;
        }

        // Only weighted stochastic rounding uses fixed-point division.
        if (new_exp >= RES_MAX_EXP) {
            z = { sign, RES_MAX_EXP, 0 }; // Inf
            return;
        }

        // Handle subnormal case
        if (new_exp <= 0) {
            if (!z_spec.subnormals) {
                z = { sign, 0, 0 };
                return;
            }
            apy_man_res >>= unsigned(1 - new_exp);
            new_exp = 0;
        }

        // Quantize mantissa. This will never create carry.
        quantize_apymantissa(apy_man_res, sign, z_spec.man_bits, qntz);

        // Remove leading one
        if (apy_man_res.positive_greater_than_equal_pow2(0)) {
            apy_man_res = apy_man_res - FX_ONE;

            // If a leading one is present while the exponent is zero,
            // then it 'acts like a carry' and creates a normal number
            if (new_exp == 0) {
                new_exp = 1;
            }
        }

        z = { sign, exp_t(new_exp), limb_vector_to_uint64(apy_man_res.read_data(), 0) };
        return;
    }
};

// Guard and sticky also suffice for STOCH_EQUAL: only inexactness matters.
// Weighted rounding needs more of the fractional quotient.
template <bool Wide, bool SameFormatTiesEven = false> struct WordMantissaDivision {
    using Mantissa = man_t;

    int numerator_shift;
    decltype(get_qntz_func(QuantizationMode::RND_CONV)) round;

    static man_t mantissa(man_t m, int) { return m; }

    static std::pair<man_t, man_t> divmod(man_t mx, man_t my, int shift)
    {
        if constexpr (!Wide) {
            const man_t numerator = mx << shift;
            return { numerator / my, numerator % my };
        } else {
#if defined(__SIZEOF_INT128__)
            const auto numerator = static_cast<unsigned __int128>(mx) << shift;
            return { man_t(numerator / my), man_t(numerator % my) };
#elif defined(APYTYPES_HAS_MSVC_UDIV128)
            // A wide numerator needs a positive shift. Split at 64 so neither
            // half is shifted by the word width. The quotient fits in man_t.
            const man_t hi = shift < 64 ? mx >> (64 - shift) : mx << (shift - 64);
            const man_t lo = shift < 64 ? mx << shift : 0;
            man_t remainder;
            const man_t quotient = _udiv128(hi, lo, my, &remainder);
            return { quotient, remainder };
#else
            // Portable wide division. The normalized divisor has at most 62
            // bits, so a doubled remainder always fits in one word.
            man_t quotient = mx / my;
            man_t remainder = mx % my;
            for (int i = 0; i < shift; ++i) {
                remainder <<= 1;
                quotient = (quotient << 1) | (remainder >= my);
                if (remainder >= my) {
                    remainder -= my;
                }
            }
            return { quotient, remainder };
#endif
        }
    }

    // Same format, ties to even, normalized significands. Leave subnormal
    // results (where ties are possible) and overflow to the general divider.
    static bool try_divide_normal(
        APyFloatData& z,
        man_t mx,
        man_t my,
        std::int64_t exp,
        exp_t max_exp,
        bool sign,
        const APyFloatSpec& spec
    )
    {
        const man_t one = man_t(1) << spec.man_bits;
        const bool normalize = mx < my;
        exp -= normalize;
        if (exp <= 0 || exp >= max_exp) {
            return false;
        }

        // Normalize before division. The numerator needs at most 2*m + 2 bits.
        const auto [q, r] = divmod(mx, my, spec.man_bits + normalize);
        // A tie would require 2*numerator = (2*q + 1)*my. The left side is
        // divisible by 2^(m+1), but the (m+1)-bit divisor is not.
        z = { sign, exp_t(exp), q - one + (2 * r > my) };
        return true;
    }

    void operator()(
        APyFloatData& z,
        man_t mx,
        man_t my,
        std::int64_t exp,
        exp_t max_exp,
        bool sign,
        const APyFloatSpec& spec,
        QuantizationMode qntz
    ) const
    {
        const man_t one = man_t(1) << spec.man_bits;
        if constexpr (SameFormatTiesEven) {
            if (mx >= one && my >= one && (mx | my) < 2 * one
                && try_divide_normal(z, mx, my, exp, max_exp, sign, spec)) {
                return;
            }
        }

        auto [quotient, remainder] = divmod(mx, my, numerator_shift);

        // Normalize a quotient in [0.5, 1) without doubling the scaled numerator:
        // it may already occupy the entire word.
        const bool normalize = quotient < one;
        if (normalize) {
            --exp;
            remainder <<= 1;
            quotient = (quotient << 1) | (remainder >= my);
            if (remainder >= my) {
                remainder -= my;
            }
        }
        if (exp >= max_exp) {
            z = do_infinity(qntz, sign) ? APyFloatData { sign, max_exp, 0 }
                                        : APyFloatData { sign, max_exp - 1, one - 1 };
            return;
        }

        const man_t twice_remainder = remainder << 1;
        const bool guard = twice_remainder >= my;
        // Use the exact remainder, even when the numerator is much shorter
        // than the divisor. Truncating the tail can manufacture a tie.
        const bool sticky = remainder != 0 && twice_remainder != my;
        man_t man = (quotient << 2) | (man_t(guard) << 1) | sticky;
        if (exp <= 0) {
            if (!spec.subnormals) {
                z = { sign, 0, 0 };
                return;
            }
            const auto shift = std::min<std::int64_t>(1 - exp, _MAN_T_SIZE_BITS - 1);
            man = (man >> shift) | ((man & ((man_t(1) << shift) - 1)) != 0);
            exp = 0;
        }

        exp_t rounded_exp = exp_t(exp);
        round(man, rounded_exp, max_exp, 2, sign, exp == 0 ? one : one << 1, 1);
        z = { sign, rounded_exp, man & (one - 1) };
    }
};

template <typename Divide>
static APY_INLINE void _floating_point_quotient_inner(
    const APyFloatData& x,
    const APyFloatData& y,
    APyFloatData& z,
    const exp_t& X_MAX_EXP,
    const exp_t& Y_MAX_EXP,
    const exp_t& RES_MAX_EXP,
    const APyFloatSpec& x_spec,
    const APyFloatSpec& y_spec,
    const APyFloatSpec& z_spec,
    const QuantizationMode& qntz,
    const Divide& divide
)
{
    const bool sign = x.sign ^ y.sign;
    // Handle special operands
    const bool x_is_max_exp = x.exp == X_MAX_EXP;
    const bool y_is_max_exp = y.exp == Y_MAX_EXP;
    const bool x_is_subnormal = x.exp == 0;
    const bool y_is_subnormal = y.exp == 0;
    if (x_is_max_exp || y_is_max_exp || x_is_subnormal || y_is_subnormal) {
        const bool x_has_zero_man = x.man == 0;
        const bool y_has_zero_man = y.man == 0;
        const bool x_is_nan = x_is_max_exp && !x_has_zero_man;
        const bool y_is_nan = y_is_max_exp && !y_has_zero_man;
        const bool x_is_zero = x_is_subnormal && x_has_zero_man;
        const bool y_is_zero = y_is_subnormal && y_has_zero_man;
        // Simplified based on Boolean logic rules
        if (x_is_nan || y_is_nan || (x_is_zero && y_is_zero)
            || (x_is_max_exp && y_is_max_exp)) {
            z = { sign, RES_MAX_EXP, 1 }; // NaN
            return;
        }
        const bool y_is_inf = y_is_max_exp && y_has_zero_man;
        if (x_is_zero || y_is_inf) {
            z = { sign, 0, 0 };
            return;
        }
        const bool x_is_inf = x_is_max_exp && x_has_zero_man;
        if (x_is_inf || y_is_zero) {
            z = { sign, RES_MAX_EXP, 0 }; // inf
            return;
        }
    }

    const auto [nx_data, nx_exp_bits, nx_bias] = normalize(x, x_spec);
    const auto [ny_data, ny_exp_bits, ny_bias] = normalize(y, y_spec);

    std::int64_t new_exp = std::int64_t(nx_data.exp) - std::int64_t(nx_bias)
        - std::int64_t(ny_data.exp) + ny_bias + z_spec.bias;

    const man_t mx = true_man(nx_data, { nx_exp_bits, x_spec.man_bits, nx_bias });
    const man_t my = true_man(ny_data, { ny_exp_bits, y_spec.man_bits, ny_bias });
    const auto apy_mx = Divide::mantissa(mx, x_spec.man_bits);
    const auto apy_my = Divide::mantissa(my, y_spec.man_bits);
    divide(z, apy_mx, apy_my, new_exp, RES_MAX_EXP, sign, z_spec, qntz);
}

//! Perform division between a scalar numerator and array denominator.
//!
//! For the numerator, many things are pre-computed and the value is not zero, inf, or
//! nan.
template <typename Divide>
static APY_INLINE void _floating_point_quotient_inner_scalar_array(
    const APyFloatData& x,
    const APyFloatData& y,
    APyFloatData& z,
    const exp_t& RES_MAX_EXP,
    const exp_t& Y_MAX_EXP,
    const APyFloatSpec& y_spec,
    const APyFloatSpec& z_spec,
    const QuantizationMode& qntz,
    const std::int64_t& new_exp_const,
    const typename Divide::Mantissa& apy_mx,
    const Divide& divide
)
{
    const bool sign = x.sign ^ y.sign;
    const bool y_is_max_exp = y.exp == Y_MAX_EXP;
    const bool y_is_subnormal = y.exp == 0;
    if (y_is_max_exp || y_is_subnormal) {
        const bool y_has_zero_man = y.man == 0;
        const bool y_is_nan = y_is_max_exp && !y_has_zero_man;
        // Simplified based on Boolean logic rules
        if (y_is_nan) {
            z = { sign, RES_MAX_EXP, 1 }; // NaN
            return;
        }
        if (y_is_max_exp) { // Known to be Inf as NaN is checked above
            z = { sign, 0, 0 };
            return;
        }
        if (y_has_zero_man) {             // Known to be subnormal here
            z = { sign, RES_MAX_EXP, 0 }; // inf
            return;
        }
    }

    const auto [ny_data, ny_exp_bits, ny_bias] = normalize(y, y_spec);

    std::int64_t new_exp = new_exp_const - std::int64_t(ny_data.exp) + ny_bias;

    const man_t my = true_man(ny_data, { ny_exp_bits, y_spec.man_bits, ny_bias });
    const auto apy_my = Divide::mantissa(my, y_spec.man_bits);

    divide(z, apy_mx, apy_my, new_exp, RES_MAX_EXP, sign, z_spec, qntz);
}

//! Perform division between an array numerator and a scalar denominator.
//!
//! For the denominator, many things are pre-computed and the value is not zero, inf, or
//! nan.
template <typename Divide>
static APY_INLINE void _floating_point_quotient_inner_array_scalar(
    const APyFloatData& x,
    const APyFloatData& y,
    APyFloatData& z,
    const exp_t& RES_MAX_EXP,
    const exp_t& X_MAX_EXP,
    const APyFloatSpec& x_spec,
    const APyFloatSpec& z_spec,
    const QuantizationMode& qntz,
    const std::int64_t& new_exp_const,
    const typename Divide::Mantissa& apy_my,
    const Divide& divide
)
{
    const bool sign = x.sign ^ y.sign;
    const bool x_is_max_exp = x.exp == X_MAX_EXP;
    const bool x_is_subnormal = x.exp == 0;
    if (x_is_max_exp || x_is_subnormal) {
        const bool x_has_zero_man = x.man == 0;
        const bool x_is_nan = x_is_max_exp && !x_has_zero_man;
        // Simplified based on Boolean logic rules
        if (x_is_nan) {
            z = { sign, RES_MAX_EXP, 1 }; // NaN
            return;
        }
        if (x_is_max_exp) {               // Known to be Inf as NaN is checked above
            z = { sign, RES_MAX_EXP, 0 }; // Inf
            return;
        }
        if (x_has_zero_man) {   // Known to be subnormal here
            z = { sign, 0, 0 }; // Zero
            return;
        }
    }

    const auto [nx_data, nx_exp_bits, nx_bias] = normalize(x, x_spec);

    std::int64_t new_exp = new_exp_const + std::int64_t(nx_data.exp) - nx_bias;

    const man_t mx = true_man(nx_data, { nx_exp_bits, x_spec.man_bits, nx_bias });
    const auto apy_mx = Divide::mantissa(mx, x_spec.man_bits);

    divide(z, apy_mx, apy_my, new_exp, RES_MAX_EXP, sign, z_spec, qntz);
}

// For a normalized significand in [1, 2), biased exponent -m puts 1.0 at
// half the smallest subnormal. Leave that boundary to exact ties-to-even
// rounding: any larger significand there rounds to the smallest subnormal.
static APY_FORCE_INLINE bool
try_extreme_rne(std::int64_t exp, bool sign, int m, exp_t max_exp, APyFloatData& z)
{
    if (exp >= max_exp) {
        z = { sign, max_exp, 0 };
        return true;
    }
    if (exp < -m) {
        z = { sign, 0, 0 };
        return true;
    }
    return false;
}

// Multiplication or division by a signed power of two needs no rounding
// while the input and result are normal and the fraction only widens.
template <
    std::size_t SRC_INC,
    std::size_t DST_INC,
    typename Src,
    typename Dst,
    typename Fallback>
static APY_INLINE void scale_by_power_of_two(
    Src src,
    Dst dst,
    std::size_t nitems,
    const APyFloatSpec& src_spec,
    const APyFloatSpec& dst_spec,
    std::int64_t exp_offset,
    bool negate,
    Fallback fallback
)
{
    const auto src_max = exp_t((1ULL << src_spec.exp_bits) - 1);
    const auto dst_max = exp_t((1ULL << dst_spec.exp_bits) - 1);
    const auto one = man_t(1) << src_spec.man_bits;
    const unsigned shift = dst_spec.man_bits - src_spec.man_bits;
    for (std::size_t i = 0; i < nitems; ++i) {
        const auto& x = src[SRC_INC * i];
        auto& z = dst[DST_INC * i];
        const auto exp = x.exp + exp_offset;
        if (x.exp && x.exp < src_max && x.man < one) {
            const bool sign = x.sign != negate;
            if (exp > 0 && exp < dst_max) {
                z = { sign, exp_t(exp), x.man << shift };
                continue;
            }
            if (try_extreme_rne(exp, sign, dst_spec.man_bits, dst_max, z)) {
                continue;
            }
        }
        fallback(x, z);
    }
}

//! Iterator-based floating-point quotients
template <
    const std::size_t SRC1_INC = 1,
    const std::size_t SRC2_INC = 1,
    const std::size_t DST_INC = 1,
    typename RANDOM_ACCESS_ITERATOR_IN1,
    typename RANDOM_ACCESS_ITERATOR_IN2,
    typename RANDOM_ACCESS_ITERATOR_INOUT,
    typename Divide>
[[maybe_unused]]
static APY_INLINE void floating_point_quotients(
    RANDOM_ACCESS_ITERATOR_IN1 src1,
    RANDOM_ACCESS_ITERATOR_IN2 src2,
    RANDOM_ACCESS_ITERATOR_INOUT dst,
    const APyFloatSpec& src1_spec,
    const APyFloatSpec& src2_spec,
    const APyFloatSpec& dst_spec,
    const std::size_t n_elements,
    const QuantizationMode& qntz,
    const exp_t RES_MAX_EXP,
    const Divide& divide
)
{
    const APyFloatSpec& x_spec = src1_spec;
    const APyFloatSpec& y_spec = src2_spec;
    const APyFloatSpec& z_spec = dst_spec;
    const exp_t X_MAX_EXP = exp_t((1ULL << x_spec.exp_bits) - 1);
    const exp_t Y_MAX_EXP = exp_t((1ULL << y_spec.exp_bits) - 1);
    if (!n_elements) {
        return;
    }
    if constexpr (SRC1_INC == 0) {
        // Scalar divided by array
        const APyFloatData& x = src1[0];
        // Handle special values for numerator(x)
        const bool x_is_max_exp = x.exp == X_MAX_EXP;
        const bool x_is_subnormal = x.exp == 0;
        if (x_is_max_exp || x_is_subnormal) {
            const bool x_has_zero_man = x.man == 0;
            const bool x_is_nan = x_is_max_exp && !x_has_zero_man;
            if (x_is_nan) {
                for (std::size_t i = 0; i < n_elements; i++) {
                    const APyFloatData& y = src2[SRC2_INC * i];
                    APyFloatData& z = dst[DST_INC * i];
                    const bool sign = x.sign ^ y.sign;
                    z = { sign, RES_MAX_EXP, 1 }; // NaN
                }
                return;
            }
            if (x_is_max_exp) { // Must be Inf as NaN is checked above
                for (std::size_t i = 0; i < n_elements; i++) {
                    const APyFloatData& y = src2[SRC2_INC * i];
                    APyFloatData& z = dst[DST_INC * i];
                    const bool y_is_max_exp = y.exp == Y_MAX_EXP;
                    const bool sign = x.sign ^ y.sign;
                    z = { sign, RES_MAX_EXP, man_t(y_is_max_exp) }; // Inf/NaN
                }
                return;
            }
            if (x_has_zero_man) { // Known to be subnormal
                for (std::size_t i = 0; i < n_elements; i++) {
                    const APyFloatData& y = src2[SRC2_INC * i];
                    APyFloatData& z = dst[DST_INC * i];
                    const bool y_is_max_exp = y.exp == Y_MAX_EXP;
                    const bool y_is_subnormal = y.exp == 0;
                    const bool y_has_zero_man = y.man == 0;
                    const bool y_is_nan = y_is_max_exp && !y_has_zero_man;
                    const bool y_is_zero = y_is_subnormal && y_has_zero_man;
                    const bool sign = x.sign ^ y.sign;
                    if (y_is_zero || y_is_nan) {
                        z = { sign, RES_MAX_EXP, 1 }; // NaN
                    } else {
                        z = { sign, 0, 0 }; // Zero
                    }
                }
                return;
            }
        }

        const auto [nx_data, nx_exp_bits, nx_bias] = normalize(x, x_spec);
        const std::int64_t new_exp_const
            = std::int64_t(nx_data.exp) - std::int64_t(nx_bias) + z_spec.bias;
        const man_t mx = true_man(nx_data, { nx_exp_bits, x_spec.man_bits, nx_bias });
        const auto apy_mx = Divide::mantissa(mx, x_spec.man_bits);

        for (std::size_t i = 0; i < n_elements; i++) {
            const APyFloatData& y = src2[SRC2_INC * i];
            APyFloatData& z = dst[DST_INC * i];

            _floating_point_quotient_inner_scalar_array(
                x,
                y,
                z,
                RES_MAX_EXP,
                Y_MAX_EXP,
                y_spec,
                z_spec,
                qntz,
                new_exp_const,
                apy_mx,
                divide
            );
        }
    } else if constexpr (SRC2_INC == 0) {
        // Array divided by scalar
        const APyFloatData& y = src2[0];
        // Handle special values for denominator(y)
        const bool y_is_max_exp = y.exp == Y_MAX_EXP;
        const bool y_is_subnormal = y.exp == 0;
        if (y_is_max_exp || y_is_subnormal) {
            const bool y_has_zero_man = y.man == 0;
            const bool y_is_nan = y_is_max_exp && !y_has_zero_man;
            if (y_is_nan) {
                for (std::size_t i = 0; i < n_elements; i++) {
                    const APyFloatData& x = src1[SRC1_INC * i];
                    APyFloatData& z = dst[DST_INC * i];
                    const bool sign = x.sign ^ y.sign;
                    z = { sign, RES_MAX_EXP, 1 }; // NaN
                }
                return;
            }
            if (y_is_max_exp) { // Must be Inf as NaN checked above
                for (std::size_t i = 0; i < n_elements; i++) {
                    const APyFloatData& x = src1[SRC1_INC * i];
                    APyFloatData& z = dst[DST_INC * i];
                    const bool sign = x.sign ^ y.sign;
                    const bool x_is_max_exp = x.exp == X_MAX_EXP;

                    if (x_is_max_exp) {
                        z = { sign, RES_MAX_EXP, 1 }; // NaN

                    } else {
                        z = { sign, 0, 0 }; // Zero
                    }
                }
                return;
            }
            if (y_has_zero_man) { // We know that it is subnormal
                for (std::size_t i = 0; i < n_elements; i++) {
                    const APyFloatData& x = src1[SRC1_INC * i];
                    APyFloatData& z = dst[DST_INC * i];
                    const bool sign = x.sign ^ y.sign;
                    const bool x_is_max_exp = x.exp == X_MAX_EXP;
                    const bool x_is_subnormal = x.exp == 0;
                    const bool x_has_zero_man = x.man == 0;
                    const bool x_is_nan = x_is_max_exp && !x_has_zero_man;
                    const bool x_is_zero = x_is_subnormal && x_has_zero_man;
                    if (x_is_nan || x_is_zero) {
                        z = { sign, RES_MAX_EXP, 1 }; // NaN
                    } else {
                        z = { sign, RES_MAX_EXP, 0 }; // Inf
                    }
                }
                return;
            }
        }

        const auto [ny_data, ny_exp_bits, ny_bias] = normalize(y, y_spec);
        const std::int64_t new_exp_const
            = std::int64_t(ny_bias) - std::int64_t(ny_data.exp) + z_spec.bias;
        const man_t my = true_man(ny_data, { ny_exp_bits, y_spec.man_bits, ny_bias });
        const auto apy_my = Divide::mantissa(my, y_spec.man_bits);

        auto divide_element = [&](const APyFloatData& x, APyFloatData& z) {
            _floating_point_quotient_inner_array_scalar(
                x,
                y,
                z,
                RES_MAX_EXP,
                X_MAX_EXP,
                x_spec,
                z_spec,
                qntz,
                new_exp_const,
                apy_my,
                divide
            );
        };
        if (qntz == QuantizationMode::RND_CONV && x_spec.man_bits <= z_spec.man_bits
            && my == (man_t(1) << y_spec.man_bits)) {
            scale_by_power_of_two<SRC1_INC, DST_INC>(
                src1,
                dst,
                n_elements,
                x_spec,
                z_spec,
                new_exp_const - x_spec.bias,
                y.sign,
                divide_element
            );
            return;
        }
        for (std::size_t i = 0; i < n_elements; ++i) {
            divide_element(src1[SRC1_INC * i], dst[DST_INC * i]);
        }
    } else {
        // Array divided by array
        for (std::size_t i = 0; i < n_elements; i++) {
            const APyFloatData& x = src1[SRC1_INC * i];
            const APyFloatData& y = src2[SRC2_INC * i];
            APyFloatData& z = dst[DST_INC * i];

            _floating_point_quotient_inner(
                x,
                y,
                z,
                X_MAX_EXP,
                Y_MAX_EXP,
                RES_MAX_EXP,
                x_spec,
                y_spec,
                z_spec,
                qntz,
                divide
            );
        }
    }
}

/* **********************************************************************************
 * *
 * *              Floating-point iterator-based arithmetic functors * *
 * **********************************************************************************
 */

// Round a normal product once. Even for a two-word product all discarded
// bits are in lo: the shift is at most 61 fraction bits plus one carry bit.
template <bool Wide = false, typename Word>
static APY_FORCE_INLINE bool try_round_product(
    [[maybe_unused]] Word hi,
    Word lo,
    unsigned shift,
    std::int64_t exp,
    bool sign,
    Word one,
    int man_bits,
    exp_t max_exp,
    APyFloatData& z
)
{
    if (exp <= 0 || exp >= max_exp) {
        return try_extreme_rne(exp, sign, man_bits, max_exp, z);
    }
    const Word half = Word(1) << (shift - 1);
    Word rounded;
    if constexpr (Wide) {
        const Word retained = (hi << (64 - shift)) | (lo >> shift);
        const Word remainder = lo & (2 * half - 1);
        // At exactly half an ulp, increment only an odd retained significand.
        rounded = retained + (remainder > half - (retained & 1));
    } else {
        // For p- and q-bit significands the largest product leaves
        // 2^p + 2^q - 1 units of headroom, enough for half an ulp.
        rounded = (lo + (half - 1) + ((lo >> shift) & 1)) >> shift;
    }
    // Rounding up to 2.0 clears the fraction, including overflow to infinity.
    z = { sign, exp_t(exp + (rounded == 2 * one)), rounded & (one - 1) };
    return true;
}

// Prepare the format-dependent constants once per array or broadcast row.
// Multiplying the original significands avoids a potentially inexact rebias
// or cast of either operand to the result format.
template <typename Word, bool Wide = false> class NormalProduct {
public:
    NormalProduct(const APyFloatSpec& a, const APyFloatSpec& b, const APyFloatSpec& dst)
        : a_max(exp_t((1ULL << a.exp_bits) - 1))
        , b_max(exp_t((1ULL << b.exp_bits) - 1))
        , dst_max(exp_t((1ULL << dst.exp_bits) - 1))
        , a_one(Word(1) << a.man_bits)
        , b_one(Word(1) << b.man_bits)
        , dst_one(Word(1) << dst.man_bits)
        , dst_bits(dst.man_bits)
        , bias_term(std::int64_t(dst.bias) - a.bias - b.bias)
    {
        const unsigned sum = a.man_bits + b.man_bits;
        APY_ASSERT(dst.man_bits == std::max(a.man_bits, b.man_bits));
        APY_ASSERT(Wide ? sum >= 63 : sum + 2 <= std::numeric_limits<Word>::digits);
        carry_bit = Word(1) << (sum + 1 - (Wide ? 64 : 0));
        discard = sum - dst.man_bits;
    }

    APY_FORCE_INLINE bool
    operator()(const APyFloatData& x, const APyFloatData& y, APyFloatData& z) const
    {
        const bool sign = x.sign != y.sign;
        // Unsigned subtraction also rejects exponent zero.
        if (x.exp - 1 >= a_max - 1 || y.exp - 1 >= b_max - 1 || x.man >= a_one
            || y.man >= b_one) {
            if (x.exp < a_max && y.exp < b_max && (is_zero(x) || is_zero(y))) {
                z = { sign, 0, 0 };
                return true;
            }
            return false;
        }

        const auto exp = std::int64_t(x.exp) + y.exp + bias_term;
        if constexpr (!Wide) {
            if (!discard) {
                // At least one factor is a power of two. The other fraction is exact.
                if (exp <= 0 || exp >= dst_max) {
                    return try_extreme_rne(exp, sign, dst_bits, dst_max, z);
                }
                z = { sign, exp_t(exp), x.man | y.man };
                return true;
            }
        }
        const Word mx = a_one | Word(x.man);
        const Word my = b_one | Word(y.man);
        Word hi = 0, lo;
        bool carry;
        if constexpr (Wide) {
            std::tie(hi, lo) = wide_mantissa_product(mx, my);
            carry = hi >= carry_bit;
        } else {
            lo = mx * my;
            carry = lo >= carry_bit;
        }
        return try_round_product<Wide>(
            hi, lo, discard + carry, exp + carry, sign, dst_one, dst_bits, dst_max, z
        );
    }

private:
    exp_t a_max, b_max, dst_max;
    Word a_one, b_one, dst_one, carry_bit;
    int dst_bits;
    std::int64_t bias_term;
    unsigned discard;
};

//! Short floating-point multiplication functor. Available when:
//! `src1_spec.man_bits + src2_spec.man_bits <=_MAN_LIMIT_BITS`
class _FloatingPointMultiplierShort {
public:
    // Construct an uninitialized functor. Calling `this->operator()` on an
    // uninitialized functor is always undefined behaviour. To initialize the
    // functor, assign a new initialized functor in its place.
    explicit _FloatingPointMultiplierShort() { };

    // Initializing constructor. After calling this constructor, the functor is
    // fully initialized and ready to be used.
    explicit _FloatingPointMultiplierShort(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz
    )
        : src1_spec { src1_spec }
        , src2_spec { src2_spec }
        , dst_spec { dst_spec }
        , qntz { qntz }
    {
        SUM_MAN_BITS = unsigned(src1_spec.man_bits + src2_spec.man_bits);
        SRC1_MAX_EXP = exp_t((1ULL << src1_spec.exp_bits) - 1);
        SRC2_MAX_EXP = exp_t((1ULL << src2_spec.exp_bits) - 1);
        RES_MAX_EXP = exp_t((1ULL << dst_spec.exp_bits) - 1);
        unsigned NEW_MAN_BITS = SUM_MAN_BITS + 2;
        MAN_DELTA = int(NEW_MAN_BITS) - int(dst_spec.man_bits);
        TWO = 1ULL << NEW_MAN_BITS;
        TWO_BEFORE = 1ULL << (NEW_MAN_BITS - 1);
        ONE_BEFORE = 1ULL << (NEW_MAN_BITS - 2);
        TWO_RES = 1ULL << dst_spec.man_bits;
        STICKY = MAN_DELTA > 0 ? (1ULL << (MAN_DELTA - 1)) - 1 : 0;
        qntz_func = get_qntz_func(qntz, needs_widening_support());
        BIAS_TERM = dst_spec.bias - std::int64_t(src1_spec.bias)
            - std::int64_t(src2_spec.bias);
    }

    void operator()(
        const APyFloatData* src1, const APyFloatData* src2, APyFloatData* dst
    ) const
    {
        multiply(src1, src2, dst, qntz, qntz_func);
    }

    // The widening path also handles an exact fit: there is no rounding bit.
    bool needs_widening_support() const { return MAN_DELTA <= 0; }

    // Elementwise products discard bits. An inner product may instead need to
    // extend the significand to the precision of a custom accumulator.
    template <QuantizationMode Q, bool ALLOW_WIDENING = false>
    APY_INLINE void multiply_rounded(
        const APyFloatData* src1, const APyFloatData* src2, APyFloatData* dst
    ) const
    {
        constexpr auto round
            = [](auto&&... args) { _qntz_func<Q, ALLOW_WIDENING>(args...); };
        multiply(src1, src2, dst, Q, round);
    }

    auto product_specs() const { return std::tie(src1_spec, src2_spec, dst_spec); }

    // Same-format short products in reductions and dot products.
    APY_FORCE_INLINE void multiply_short_rne(
        const APyFloatData& x, const APyFloatData& y, APyFloatData& z
    ) const
    {
        const NormalProduct<std::uint32_t> product(src1_spec, src2_spec, dst_spec);
        if (!product(x, y, z)) {
            multiply_rounded<QuantizationMode::RND_CONV>(&x, &y, &z);
        }
    }

    template <bool LEFT, std::size_t SRC_INC, std::size_t DST_INC>
    void multiply_scalar(
        const APyFloatData& scalar,
        const APyFloatData* src,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        const auto& s = LEFT ? src1_spec : src2_spec;
        const auto& v = LEFT ? src2_spec : src1_spec;
        const auto scalar_max = LEFT ? SRC1_MAX_EXP : SRC2_MAX_EXP;
        const auto src_max = LEFT ? SRC2_MAX_EXP : SRC1_MAX_EXP;
        const auto scalar_one = std::uint32_t(1) << s.man_bits;
        const auto one = std::uint32_t(1) << v.man_bits;
        auto fallback = [&](const APyFloatData& x, APyFloatData& z) {
            multiply_rounded<QuantizationMode::RND_CONV>(
                LEFT ? &scalar : &x, LEFT ? &x : &scalar, &z
            );
        };
        if (is_zero(scalar)) {
            for (std::size_t i = 0; i < nitems; ++i) {
                const auto& x = src[SRC_INC * i];
                // 0 * infinity and 0 * NaN both yield NaN.
                dst[DST_INC * i] = { x.sign != scalar.sign,
                                     x.exp == src_max ? RES_MAX_EXP : 0,
                                     man_t(x.exp == src_max) };
            }
            return;
        }
        if (!scalar.exp || scalar.exp >= scalar_max || scalar.man >= scalar_one) {
            for (std::size_t i = 0; i < nitems; ++i) {
                fallback(src[SRC_INC * i], dst[DST_INC * i]);
            }
            return;
        }

        const auto offset = scalar.exp + BIAS_TERM;
        const bool negate = scalar.sign;
        if (!scalar.man) {
            scale_by_power_of_two<SRC_INC, DST_INC>(
                src, dst, nitems, v, dst_spec, offset, negate, fallback
            );
            return;
        }

        const auto factor = scalar_one | std::uint32_t(scalar.man);
        const auto carry_bit = std::uint32_t(TWO_BEFORE);
        const auto dst_one = std::uint32_t(TWO_RES);
        const auto dst_bits = dst_spec.man_bits;
        const auto dst_max = RES_MAX_EXP;
        // The product has the sum of the two fraction widths. The result
        // retains the larger width, so at least one rounding bit remains.
        const unsigned discard = SUM_MAN_BITS - dst_bits;
        for (std::size_t i = 0; i < nitems; ++i) {
            const auto& x = src[SRC_INC * i];
            auto& z = dst[DST_INC * i];
            if (x.exp && x.exp < src_max && x.man < one) {
                const auto product = (one | std::uint32_t(x.man)) * factor;
                const bool carry = product >= carry_bit;
                if (try_round_product(
                        std::uint32_t(0),
                        product,
                        discard + carry,
                        x.exp + offset + carry,
                        x.sign != negate,
                        dst_one,
                        dst_bits,
                        dst_max,
                        z
                    )) {
                    continue;
                }
            } else if (is_zero(x)) {
                z = { x.sign != negate, 0, 0 };
                continue;
            }
            fallback(x, z);
        }
    }

private:
    template <typename Round>
    APY_INLINE void multiply(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        QuantizationMode mode,
        Round round
    ) const
    {
        _floating_point_mul_short(
            src1,
            src2,
            dst,
            src1_spec,
            src2_spec,
            dst_spec,
            mode,
            round,
            SUM_MAN_BITS,
            SRC1_MAX_EXP,
            SRC2_MAX_EXP,
            RES_MAX_EXP,
            TWO,
            TWO_BEFORE,
            ONE_BEFORE,
            TWO_RES,
            MAN_DELTA,
            STICKY,
            BIAS_TERM
        );
    }

    // Set first during functor initialization
    APyFloatSpec src1_spec, src2_spec, dst_spec;
    QuantizationMode qntz;

    // The used quantization function
    decltype(get_qntz_func(qntz)) qntz_func;

    // Reusable constants used in the multiplication
    unsigned SUM_MAN_BITS;
    int MAN_DELTA;
    exp_t SRC1_MAX_EXP;
    exp_t SRC2_MAX_EXP;
    exp_t RES_MAX_EXP;
    man_t TWO;
    man_t TWO_BEFORE;
    man_t ONE_BEFORE;
    man_t TWO_RES;
    man_t STICKY;
    std::int64_t BIAS_TERM;
};

//! General floating-point multiplication, always available but slower compared to
//! `_FloatingPointMultiplierShort`.
class _FloatingPointMultiplierGeneral {
public:
    // Construct an uninitialized functor. Calling `this->operator()` on an
    // uninitialized functor is always undefined behaviour. To initialize the
    // functor, assign a new initialized functor in its place.
    explicit _FloatingPointMultiplierGeneral() { };

    // Initializing constructor. After calling this constructor, the functor is
    // fully initialized and ready to be used.
    explicit _FloatingPointMultiplierGeneral(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz
    )
        : src1_spec { src1_spec }
        , src2_spec { src2_spec }
        , dst_spec { dst_spec }
        , qntz { qntz }
    {
        SRC1_MAX_EXP = exp_t((1ULL << src1_spec.exp_bits) - 1);
        SRC2_MAX_EXP = exp_t((1ULL << src2_spec.exp_bits) - 1);
        RES_MAX_EXP = exp_t((1ULL << dst_spec.exp_bits) - 1);
        qntz_func = get_qntz_func(qntz, false);
    }

    void operator()(
        const APyFloatData* src1, const APyFloatData* src2, APyFloatData* dst
    ) const
    {
        _floating_point_mul_general(
            src1,
            src2,
            dst,
            src1_spec,
            src2_spec,
            dst_spec,
            qntz,
            SRC1_MAX_EXP,
            SRC2_MAX_EXP,
            RES_MAX_EXP
        );
    }

    auto product_specs() const { return std::tie(src1_spec, src2_spec, dst_spec); }

private:
    // Set first during functor initialization
    APyFloatSpec src1_spec, src2_spec, dst_spec;
    QuantizationMode qntz;

    // The used quantization function
    decltype(get_qntz_func(qntz)) qntz_func;

    // Reusable constants used in the multiplication
    exp_t SRC1_MAX_EXP;
    exp_t SRC2_MAX_EXP;
    exp_t RES_MAX_EXP;
};

template <typename Word = std::uint32_t>
static APY_INLINE bool
supports_packed_add(const APyFloatSpec& spec, QuantizationMode qntz)
{
    constexpr int width = std::numeric_limits<Word>::digits;
    return spec.subnormals && qntz == QuantizationMode::RND_CONV && spec.man_bits > 0
        && spec.man_bits + 5 <= width && spec.exp_bits + spec.man_bits <= width;
}

// x and y are the unsigned packed magnitudes in the result format.
template <bool IS_SUBTRACT, typename Word>
static APY_FORCE_INLINE APyFloatData add_packed_normals(
    const APyFloatData& a,
    const APyFloatData& b,
    Word x,
    Word y,
    unsigned m,
    exp_t max_exp
)
{
    constexpr unsigned width = std::numeric_limits<Word>::digits;
    const auto one = Word(1) << m;
    const auto hi = std::max(x, y);
    const auto lo = std::min(x, y);
    const bool b_sign = b.sign != IS_SUBTRACT;
    const bool sign = x < y ? b_sign : a.sign;
    const auto exp = std::max(a.exp, b.exp);
    const auto delta = std::min(exp - std::min(a.exp, b.exp), width - 1);
    const auto mx = ((hi & (one - 1)) | one) << 3;
    const auto my = ((lo & (one - 1)) | one) << 3;
    return add_short_significands_rne<true>(
        mx, my, delta, exp, m, max_exp, sign, a.sign == b_sign
    );
}

// Packed ties-to-even loop. Prepare each normal operand exactly in the result
// format, once per row for a broadcast scalar. Keep originals for the fallback.
template <
    typename Word,
    bool IS_SUBTRACT,
    std::size_t SRC1_INC,
    std::size_t SRC2_INC,
    std::size_t DST_INC,
    typename Prepare,
    typename Adder>
static APY_INLINE void add_packed_loop(
    const APyFloatData* src1,
    const APyFloatData* src2,
    APyFloatData* dst,
    std::size_t nitems,
    unsigned m,
    exp_t max_exp,
    Prepare prepare,
    const Adder& adder
)
{
    if (!nitems) {
        return;
    }
    auto magnitude
        = [m](const APyFloatData& v) { return (Word(v.exp) << m) | Word(v.man); };
    constexpr bool left = SRC1_INC == 0;
    constexpr bool right = !left && SRC2_INC == 0;
    APyFloatData scalar {};
    if constexpr (left || right) {
        scalar = left ? *src1 : *src2;
        if (!prepare(scalar, right)) {
            adder.template add_rounded<
                QuantizationMode::RND_CONV,
                SRC1_INC,
                SRC2_INC,
                DST_INC>(src1, src2, dst, nitems);
            return;
        }
    }
    const auto scalar_mag = magnitude(scalar);
    for (std::size_t i = 0; i < nitems; ++i) {
        const auto& lhs = src1[SRC1_INC * i];
        const auto& rhs = src2[SRC2_INC * i];
        auto& z = dst[DST_INC * i];
        auto a = left ? scalar : lhs;
        auto b = right ? scalar : rhs;
        if ((!left && !prepare(a, false)) || (!right && !prepare(b, true))) {
            adder.template add_rounded<QuantizationMode::RND_CONV>(&lhs, &rhs, &z);
            continue;
        }

        const auto x = left ? scalar_mag : magnitude(a);
        const auto y = right ? scalar_mag : magnitude(b);
        z = add_packed_normals<IS_SUBTRACT>(a, b, x, y, m, max_exp);
    }
}

//! Floating-point adder/subtractor that works when:
//! (1) `qntz != QuantizationMode::STOCK_WEIGHTED`,
//! (2) `dst_spec.man_bits + 5 <= _MAN_T_SIZE_BITS`,
//! (3) `src1_spec == src2_spec == dst_spec`.
template <bool IS_SUBTRACT> class _FloatingPointAddSubSameWl {
public:
    // Construct an uninitialized functor. Calling `this->operator()` on an
    // uninitialized functor is always undefined behaviour. To initialize the
    // functor, assign a new initialized functor in its place.
    explicit _FloatingPointAddSubSameWl() { };

    // Initializing constructor. After calling this constructor, the functor is
    // fully initialized and ready to be used.
    explicit _FloatingPointAddSubSameWl(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz
    )
        : dst_spec { dst_spec }
        , qntz { qntz }
    {
        APY_ASSERT(src1_spec == dst_spec && src2_spec == dst_spec);

        RES_MAX_EXP = exp_t((1ULL << dst_spec.exp_bits) - 1);
        FINAL_RES_LO = 1ULL << dst_spec.man_bits;
        RES_LO = FINAL_RES_LO << 3;
        CARRY_RES_LO = RES_LO << 1;
        MAN_MASK = CARRY_RES_LO - 1;
        NORM_CONST = unsigned(_MAN_T_SIZE_BITS - dst_spec.man_bits - 4);
        qntz_func = get_qntz_func(qntz);
    }

    void operator()(
        const APyFloatData* src1, const APyFloatData* src2, APyFloatData* dst
    ) const
    {
        if (qntz == QuantizationMode::RND_CONV) {
            add_rounded<QuantizationMode::RND_CONV>(src1, src2, dst);
        } else {
            add(src1, src2, dst, qntz, qntz_func);
        }
    }

    template <
        QuantizationMode Q,
        std::size_t X_INC = 1,
        std::size_t Y_INC = 1,
        std::size_t Z_INC = 1>
    APY_INLINE void add_rounded(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t n = 1
    ) const
    {
        auto fallback = [this](const auto* x, const auto* y, auto* z) {
            constexpr auto round = [](auto&&... args) { _qntz_func<Q>(args...); };
            add(x, y, z, Q, round);
        };
        add_unpacked_loop<IS_SUBTRACT, false, X_INC, Y_INC, Z_INC>(
            src1,
            src2,
            dst,
            n,
            dst_spec.subnormals && Q == QuantizationMode::RND_CONV,
            dst_spec.man_bits,
            RES_MAX_EXP,
            fallback
        );
    }

    // Keep a dependent sum in a local variable, without invoking the batch
    // dispatcher for every term. The caller has checked supports_packed_add.
    APY_FORCE_INLINE void
    accumulate_packed(APyFloatData& sum, const APyFloatData& term) const
    {
        if (!sum.exp || !term.exp || sum.exp >= RES_MAX_EXP || term.exp >= RES_MAX_EXP
            || (sum.man | term.man) >= FINAL_RES_LO) {
            add_rounded<QuantizationMode::RND_CONV>(&sum, &term, &sum);
            return;
        }
        const unsigned m = dst_spec.man_bits;
        const auto x = (sum.exp << m) | std::uint32_t(sum.man);
        const auto y = (term.exp << m) | std::uint32_t(term.man);
        sum = add_packed_normals<IS_SUBTRACT>(sum, term, x, y, m, RES_MAX_EXP);
    }

    template <
        typename Word,
        std::size_t SRC1_INC,
        std::size_t SRC2_INC,
        std::size_t DST_INC>
    void add_packed(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        auto normal = [&](const APyFloatData& v, bool) {
            return v.exp && v.exp < RES_MAX_EXP && v.man < FINAL_RES_LO;
        };
        add_packed_loop<Word, IS_SUBTRACT, SRC1_INC, SRC2_INC, DST_INC>(
            src1, src2, dst, nitems, dst_spec.man_bits, RES_MAX_EXP, normal, *this
        );
    }

private:
    template <typename Round>
    APY_INLINE void
    add(const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        QuantizationMode mode,
        Round round) const
    {
        _floating_point_add_same_wl<IS_SUBTRACT>(
            src1,
            src2,
            dst,
            dst_spec,
            mode,
            round,
            RES_MAX_EXP,
            FINAL_RES_LO,
            RES_LO,
            CARRY_RES_LO,
            MAN_MASK,
            NORM_CONST
        );
    }

    // Set during functor initialization
    APyFloatSpec dst_spec;
    QuantizationMode qntz;

    // Quantization function in use
    decltype(get_qntz_func(qntz)) qntz_func;

    // Reusable constants used in the addition
    exp_t RES_MAX_EXP;
    man_t FINAL_RES_LO;
    man_t RES_LO;
    man_t CARRY_RES_LO;
    man_t MAN_MASK;
    unsigned NORM_CONST;
};

//! Floating-point adder/subtractor that works when:
//! (1) `qntz != QuantizationMode::STOCK_WEIGHTED`,
//! (2) `dst_spec.man_bits + 5 <= _MAN_T_SIZE_BITS`.
template <bool IS_SUBTRACT> class _FloatingPointAddSubDiffWl {
    // Rebias and widen exactly. A custom bias can put a source normal outside
    // the destination's normal range; do not round it before the addition.
    struct PackedInput {
        std::int64_t bias_delta;
        unsigned shift;
        exp_t max_exp;
        man_t one;

        PackedInput(const APyFloatSpec& src, const APyFloatSpec& dst)
            : bias_delta(std::int64_t(dst.bias) - src.bias)
            , shift(dst.man_bits - src.man_bits)
            , max_exp((exp_t(1) << src.exp_bits) - 1)
            , one(man_t(1) << src.man_bits)
        {
        }

        APY_INLINE bool widen(APyFloatData& value, exp_t dst_max_exp) const
        {
            const auto exp = value.exp + bias_delta;
            if (!value.exp || value.exp >= max_exp || value.man >= one || exp <= 0
                || exp >= dst_max_exp) {
                return false;
            }
            value.exp = exp_t(exp);
            value.man <<= shift;
            return true;
        }
    };

public:
    // Construct an uninitialized functor. Calling `this->operator()` on an
    // uninitialized functor is always undefined behaviour. To initialize the
    // functor, assign a new initialized functor in its place.
    explicit _FloatingPointAddSubDiffWl() { };

    // Initializing constructor. After calling this constructor, the functor is
    // fully initialized and ready to be used.
    explicit _FloatingPointAddSubDiffWl(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz
    )
        : src1_spec { src1_spec }
        , src2_spec { src2_spec }
        , dst_spec { dst_spec }
        , qntz { qntz }
    {
        RES_MAX_EXP = exp_t((1ULL << dst_spec.exp_bits) - 1);
        FINAL_RES_LO = 1ULL << dst_spec.man_bits;
        RES_LO = FINAL_RES_LO << 3;
        CARRY_RES_LO = RES_LO << 1;
        MAN_MASK = CARRY_RES_LO - 1;
        NORM_CONST = unsigned(_MAN_T_SIZE_BITS - dst_spec.man_bits - 4);
        qntz_func = get_qntz_func(qntz);
    }

    void operator()(
        const APyFloatData* src1, const APyFloatData* src2, APyFloatData* dst
    ) const
    {
        add(src1, src2, dst, qntz, qntz_func);
    }

    template <
        QuantizationMode Q,
        std::size_t X_INC = 1,
        std::size_t Y_INC = 1,
        std::size_t Z_INC = 1>
    APY_INLINE void add_rounded(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t n = 1
    ) const
    {
        constexpr auto round = [](auto&&... args) { _qntz_func<Q>(args...); };
        for (std::size_t i = 0; i < n; ++i) {
            add(src1 + i * X_INC, src2 + i * Y_INC, dst + i * Z_INC, Q, round);
        }
    }

    template <
        typename Word,
        std::size_t SRC1_INC,
        std::size_t SRC2_INC,
        std::size_t DST_INC>
    void add_packed(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        const PackedInput lhs(src1_spec, dst_spec);
        const PackedInput rhs(src2_spec, dst_spec);
        auto widen = [&](APyFloatData& v, bool right) {
            return (right ? rhs : lhs).widen(v, RES_MAX_EXP);
        };
        add_packed_loop<Word, IS_SUBTRACT, SRC1_INC, SRC2_INC, DST_INC>(
            src1, src2, dst, nitems, dst_spec.man_bits, RES_MAX_EXP, widen, *this
        );
    }

private:
    template <typename Round>
    APY_INLINE void
    add(const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        QuantizationMode mode,
        Round round) const
    {
        _floating_point_add_diff_wl<IS_SUBTRACT>(
            src1,
            src2,
            dst,
            src1_spec,
            src2_spec,
            dst_spec,
            mode,
            round,
            RES_MAX_EXP,
            FINAL_RES_LO,
            RES_LO,
            CARRY_RES_LO,
            MAN_MASK,
            NORM_CONST
        );
    }

    // Set during functor initialization
    APyFloatSpec src1_spec, src2_spec, dst_spec;
    QuantizationMode qntz;

    // Quantization function in use
    decltype(get_qntz_func(qntz)) qntz_func;

    // Reusable constants used in the addition
    exp_t RES_MAX_EXP;
    man_t FINAL_RES_LO;
    man_t RES_LO;
    man_t CARRY_RES_LO;
    man_t MAN_MASK;
    unsigned NORM_CONST;
};

//! Floating-point adder/subtractor that always works. It is slower compared to
//! `_FloatingPointAddSubSameWl` and `_FloatingPointAddSubDiffWl`.
template <bool IS_SUBTRACT> class _FloatingPointAddSubGeneral {
public:
    // Construct an uninitialized functor. Calling `this->operator()` on an
    // uninitialized functor is always undefined behaviour. To initialize the
    // functor, assign a new initialized functor in its place.
    explicit _FloatingPointAddSubGeneral() { };

    // Initializing constructor. After calling this constructor, the functor is
    // fully initialized and ready to be used.
    explicit _FloatingPointAddSubGeneral(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz
    )
        : src1_spec { src1_spec }
        , src2_spec { src2_spec }
        , dst_spec { dst_spec }
        , qntz { qntz }
    {
        RES_MAX_EXP = exp_t((1ULL << dst_spec.exp_bits) - 1);
        // Preserve the extended random fraction and RNG sequence for stochastic modes.
        if (qntz != QuantizationMode::STOCH_EQUAL
            && qntz != QuantizationMode::STOCH_WEIGHTED) {
            round = get_qntz_func(qntz);
        }
        same_spec_rne = dst_spec.subnormals && qntz == QuantizationMode::RND_CONV
            && src1_spec == dst_spec && src2_spec == dst_spec;
    }

    void operator()(
        const APyFloatData* src1, const APyFloatData* src2, APyFloatData* dst
    ) const
    {
        add_n<1, 1, 1>(src1, src2, dst, 1);
    }

    template <std::size_t X_INC, std::size_t Y_INC, std::size_t Z_INC>
    APY_INLINE void add_n(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t n
    ) const
    {
        auto fallback = [this](const auto* x, const auto* y, auto* z) {
            _floating_point_add_general<IS_SUBTRACT>(
                x, y, z, src1_spec, src2_spec, dst_spec, qntz, RES_MAX_EXP, round
            );
        };
        add_unpacked_loop<IS_SUBTRACT, true, X_INC, Y_INC, Z_INC>(
            src1, src2, dst, n, same_spec_rne, dst_spec.man_bits, RES_MAX_EXP, fallback
        );
    }

private:
    // Set during functor initialization
    APyFloatSpec src1_spec, src2_spec, dst_spec;
    QuantizationMode qntz;

    // Reusable constants used in the addition
    exp_t RES_MAX_EXP;
    decltype(get_qntz_func(qntz)) round = nullptr;
    bool same_spec_rne;
};

template <
    bool IS_SUBTRACT,
    std::size_t SRC1_INC,
    std::size_t SRC2_INC,
    std::size_t DST_INC>
class _FloatingPointAddSub {

public:
    explicit _FloatingPointAddSub(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz
    )
    {
        using F = _FloatingPointAddSub<IS_SUBTRACT, SRC1_INC, SRC2_INC, DST_INC>;
        if constexpr (DST_INC == 1 && SRC1_INC <= 1 && SRC2_INC <= 1) {
            // Weighted rounding needs the full alignment remainder. The wide
            // stochastic path also has its own random draw sequence.
            if (src1_spec == dst_spec && src2_spec == dst_spec
                && qntz != QuantizationMode::STOCH_WEIGHTED
                && !(qntz == QuantizationMode::STOCH_EQUAL && dst_spec.man_bits > 59)) {
                vector_spec = dst_spec;
                vector_mode = qntz;
            }
        }
        if (qntz == QuantizationMode::STOCH_WEIGHTED) {
            _add_general = _FloatingPointAddSubGeneral<IS_SUBTRACT>(
                src1_spec, src2_spec, dst_spec, qntz
            );
            f = &F::add_general;
        } else { /* qntz != QuantizationMode::STOCK_WEIGHTED */
            const unsigned MAX_MAN_BITS = dst_spec.man_bits + 5;
            if (MAX_MAN_BITS <= _MAN_T_SIZE_BITS) {
                // Select the rounded loop once, even when broadcasting many rows.
                const bool packed = supports_packed_add<man_t>(dst_spec, qntz);
                if (src1_spec == src2_spec) {
                    _add_same_wl = _FloatingPointAddSubSameWl<IS_SUBTRACT>(
                        src1_spec, src2_spec, dst_spec, qntz
                    );
                    if (packed) {
                        f = supports_packed_add(dst_spec, qntz)
                            ? &F::add_packed<&F::_add_same_wl, std::uint32_t>
                            : &F::add_packed<&F::_add_same_wl, man_t>;
                    } else {
                        dispatch_quantization_mode(qntz, [&](auto mode) {
                            f = &F::add_rounded<
                                &F::_add_same_wl,
                                decltype(mode)::value>;
                        });
                    }
                } else {
                    _add_diff_wl = _FloatingPointAddSubDiffWl<IS_SUBTRACT>(
                        src1_spec, src2_spec, dst_spec, qntz
                    );
                    if (packed && src1_spec.man_bits <= dst_spec.man_bits
                        && src2_spec.man_bits <= dst_spec.man_bits) {
                        f = supports_packed_add(dst_spec, qntz)
                            ? &F::add_packed<&F::_add_diff_wl, std::uint32_t>
                            : &F::add_packed<&F::_add_diff_wl, man_t>;
                    } else {
                        dispatch_quantization_mode(qntz, [&](auto mode) {
                            f = &F::add_rounded<
                                &F::_add_diff_wl,
                                decltype(mode)::value>;
                        });
                    }
                }
            } else {
                _add_general = _FloatingPointAddSubGeneral<IS_SUBTRACT>(
                    src1_spec, src2_spec, dst_spec, qntz
                );
                f = &F::add_general;
            }
        }
    }

    // Perform a single floating-point addition/subtractions
    void operator()(
        const APyFloatData& src1, const APyFloatData& src2, APyFloatData& dst
    ) const
    {
        std::invoke(f, this, &src1, &src2, &dst, 1);
    }

    // Perform `nitems` floating-point additions/subtractions
    void operator()(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems = 1
    ) const
    {
        if (nitems >= 8 && vector_spec.exp_bits) {
            const auto scalar = [](const void* ctx,
                                   const APyFloatData* a,
                                   const APyFloatData* b,
                                   APyFloatData* z,
                                   std::size_t n) {
                const auto* self = static_cast<const _FloatingPointAddSub*>(ctx);
                std::invoke(self->f, self, a, b, z, n);
            };
            simd::vector_float_add_sub(
                { vector_spec,
                  vector_mode,
                  IS_SUBTRACT,
                  false,
                  SRC1_INC,
                  SRC2_INC,
                  this,
                  scalar },
                src1,
                src2,
                dst,
                nitems
            );
        } else {
            std::invoke(f, this, src1, src2, dst, nitems);
        }
    }

private:
    // Set during functor initialization
    _FloatingPointAddSubSameWl<IS_SUBTRACT> _add_same_wl;
    _FloatingPointAddSubDiffWl<IS_SUBTRACT> _add_diff_wl;
    _FloatingPointAddSubGeneral<IS_SUBTRACT> _add_general;
    APyFloatSpec vector_spec {};
    QuantizationMode vector_mode {};

    // Pointer to the correct adder function based on the floating-point specs
    void (_FloatingPointAddSub::*f)(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const;

    void add_general(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        _add_general.template add_n<SRC1_INC, SRC2_INC, DST_INC>(
            src1, src2, dst, nitems
        );
    }

    template <auto Adder, typename Word>
    void add_packed(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        (this->*Adder)
            .template add_packed<Word, SRC1_INC, SRC2_INC, DST_INC>(
                src1, src2, dst, nitems
            );
    }

    template <auto Adder, QuantizationMode Q>
    void add_rounded(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        (this->*Adder)
            .template add_rounded<Q, SRC1_INC, SRC2_INC, DST_INC>(
                src1, src2, dst, nitems
            );
    }
};

template <std::size_t SRC1_INC = 1, std::size_t SRC2_INC = 1, std::size_t DST_INC = 1>
class FloatingPointMultiplier {
public:
    explicit FloatingPointMultiplier(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz
    )
    {
        using F = FloatingPointMultiplier<SRC1_INC, SRC2_INC, DST_INC>;
        if constexpr (DST_INC == 1 && SRC1_INC <= 1 && SRC2_INC <= 1) {
            if (src1_spec == dst_spec && src2_spec == dst_spec
                && qntz != QuantizationMode::STOCH_WEIGHTED
                && qntz != QuantizationMode::STOCH_EQUAL) {
                vector_spec = dst_spec;
                vector_mode = qntz;
            }
        }
        unsigned SUM_MAN_BITS = unsigned(src1_spec.man_bits + src2_spec.man_bits);
        const bool elementwise_rne = qntz == QuantizationMode::RND_CONV
            && dst_spec.man_bits == std::max(src1_spec.man_bits, src2_spec.man_bits);
        if (SUM_MAN_BITS <= _MAN_LIMIT_BITS) {
            _mul_short
                = _FloatingPointMultiplierShort(src1_spec, src2_spec, dst_spec, qntz);
            if constexpr ((SRC1_INC == 0) != (SRC2_INC == 0)) {
                if (elementwise_rne && SUM_MAN_BITS + 2 <= 32
                    && SUM_MAN_BITS > dst_spec.man_bits) {
                    f = &F::mul_scalar;
                    return;
                }
            }
            APY_ASSERT(!_mul_short.needs_widening_support());
            if (elementwise_rne) {
                // Each input contributes one hidden bit to the product width.
                f = SUM_MAN_BITS + 2 <= 32 ? &F::mul_rne<std::uint32_t, true>
                                           : &F::mul_rne<man_t, true>;
            } else {
                dispatch_quantization_mode(qntz, [&](auto mode) {
                    f = &F::mul_short<decltype(mode)::value>;
                });
            }
        } else {
            _mul_general
                = _FloatingPointMultiplierGeneral(src1_spec, src2_spec, dst_spec, qntz);
            // With 62 fraction bits the raw product fits in 64 bits, but the fallback
            // needs two more alignment bits, so it must use the general kernel.
            if (elementwise_rne) {
                f = SUM_MAN_BITS + 2 <= 64 ? &F::mul_rne<man_t, false>
                                           : &F::mul_rne<man_t, false, true>;
            } else {
                f = &F::mul_general;
            }
        }
    }

    // Perform a single floating-point multiplication
    void operator()(
        const APyFloatData& src1, const APyFloatData& src2, APyFloatData& dst
    ) const
    {
        std::invoke(f, this, &src1, &src2, &dst, 1);
    }

    // Perform `nitems` floating-point multiplications
    void operator()(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems = 1
    ) const
    {
        if (nitems >= 8 && vector_spec.exp_bits) {
            if constexpr ((SRC1_INC == 0) != (SRC2_INC == 0)) {
                // The scalar RNE loop already scales by signed powers of two
                // by adjusting the exponent, without multiplying or rounding.
                const auto& factor = SRC1_INC == 0 ? *src1 : *src2;
                if (vector_mode == QuantizationMode::RND_CONV && !factor.man) {
                    return std::invoke(f, this, src1, src2, dst, nitems);
                }
            }
            const auto scalar = [](const void* ctx,
                                   const APyFloatData* a,
                                   const APyFloatData* b,
                                   APyFloatData* z,
                                   std::size_t n) {
                const auto* self = static_cast<const FloatingPointMultiplier*>(ctx);
                std::invoke(self->f, self, a, b, z, n);
            };
            simd::vector_float_multiply(
                { vector_spec, vector_mode, SRC1_INC, SRC2_INC, this, scalar },
                src1,
                src2,
                dst,
                nitems
            );
        } else {
            std::invoke(f, this, src1, src2, dst, nitems);
        }
    }

private:
    // Set first during functor initialization
    _FloatingPointMultiplierShort _mul_short;
    _FloatingPointMultiplierGeneral _mul_general;
    APyFloatSpec vector_spec {};
    QuantizationMode vector_mode {};

    // Pointer `f` to the correct function based on the floating-point specs
    void (FloatingPointMultiplier::*f)(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const;

    void mul_scalar(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        if (nitems) {
            constexpr bool left = SRC1_INC == 0;
            _mul_short.multiply_scalar<left, left ? SRC2_INC : SRC1_INC, DST_INC>(
                *(left ? src1 : src2), left ? src2 : src1, dst, nitems
            );
        }
    }

    template <QuantizationMode Q>
    void mul_short(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        for (std::size_t i = 0; i < nitems; i++) {
            _mul_short.multiply_rounded<Q>(
                src1 + SRC1_INC * i, src2 + SRC2_INC * i, dst + DST_INC * i
            );
        }
    }

    void mul_general(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        for (std::size_t i = 0; i < nitems; i++) {
            _mul_general(src1 + SRC1_INC * i, src2 + SRC2_INC * i, dst + DST_INC * i);
        }
    }

    template <typename Word, bool Short, bool Wide = false>
    void mul_rne(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        const auto [a, b, out] = [&]() {
            if constexpr (Short) {
                return _mul_short.product_specs();
            } else {
                return _mul_general.product_specs();
            }
        }();
        auto fallback =
            [&](const APyFloatData& x, const APyFloatData& y, APyFloatData& z) {
                if constexpr (Short) {
                    _mul_short.multiply_rounded<QuantizationMode::RND_CONV>(&x, &y, &z);
                } else {
                    _mul_general(&x, &y, &z);
                }
            };
        if constexpr ((SRC1_INC == 0) != (SRC2_INC == 0)) {
            if (!nitems) {
                return;
            }
            constexpr bool left = SRC1_INC == 0;
            const auto& scalar = *(left ? src1 : src2);
            const auto& s = left ? a : b;
            const auto& v = left ? b : a;
            if (!scalar.man && scalar.exp && scalar.exp < (1ULL << s.exp_bits) - 1) {
                const auto offset
                    = std::int64_t(scalar.exp) + out.bias - s.bias - v.bias;
                scale_by_power_of_two<left ? SRC2_INC : SRC1_INC, DST_INC>(
                    left ? src2 : src1,
                    dst,
                    nitems,
                    v,
                    out,
                    offset,
                    scalar.sign,
                    [&](const APyFloatData& x, APyFloatData& z) {
                        fallback(left ? scalar : x, left ? x : scalar, z);
                    }
                );
                return;
            }
        }
        const NormalProduct<Word, Wide> product(a, b, out);
        for (std::size_t i = 0; i < nitems; ++i) {
            const auto& x = src1[SRC1_INC * i];
            const auto& y = src2[SRC2_INC * i];
            auto& z = dst[DST_INC * i];
            if (!product(x, y, z)) {
                fallback(x, y, z);
            }
        }
    }
};

template <std::size_t SRC1_INC = 1, std::size_t SRC2_INC = 1, std::size_t DST_INC = 1>
class FloatingPointDivider {

public:
    explicit FloatingPointDivider(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz
    )
        : src1_spec { src1_spec }
        , src2_spec { src2_spec }
        , dst_spec { dst_spec }
        , qntz { qntz }
        , RES_MAX_EXP(exp_t((1ULL << dst_spec.exp_bits) - 1))
        , shift(dst_spec.man_bits + src2_spec.man_bits - src1_spec.man_bits)
        , round(
              qntz == QuantizationMode::STOCH_WEIGHTED ? nullptr : get_qntz_func(qntz)
          )
        , wide(unsigned(dst_spec.man_bits + src2_spec.man_bits) >= _MAN_T_SIZE_BITS)
        , same_rne(
              qntz == QuantizationMode::RND_CONV && src1_spec == dst_spec
              && src2_spec == dst_spec
          )
    {
        // The scaled numerator has at most 1 + src2.man_bits + dst.man_bits bits.
        static_assert(2 + 2 * _MAN_LIMIT_BITS <= 128);
        APY_ASSERT(shift >= 0);
    }

    // Perform a single floating-point division
    void operator()(
        const APyFloatData& src1, const APyFloatData& src2, APyFloatData& dst
    ) const
    {
        this->operator()(&src1, &src2, &dst, /* nitems = */ 1);
    }

    // Perform `nitems` floating-point divisions
    void operator()(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems = 1
    ) const
    {
        auto divide_array = [&](const auto& divide) {
            floating_point_quotients<SRC1_INC, SRC2_INC, DST_INC>(
                src1,
                src2,
                dst,
                src1_spec,
                src2_spec,
                dst_spec,
                nitems,
                qntz,
                RES_MAX_EXP,
                divide
            );
        };

        if (round) {
            auto divide_words = [&](auto width) {
                constexpr bool Wide = decltype(width)::value;
                if (nitems > 1 && same_rne) {
                    divide_array(WordMantissaDivision<Wide, true> { shift, round });
                } else {
                    divide_array(WordMantissaDivision<Wide> { shift, round });
                }
            };
            if (wide) {
                divide_words(std::true_type {});
            } else {
                divide_words(std::false_type {});
            }
            return;
        }
        divide_array(FixedMantissaDivision {});
    }

private:
    // Set first during functor initialization
    const APyFloatSpec src1_spec, src2_spec, dst_spec;
    const QuantizationMode qntz;
    const exp_t RES_MAX_EXP;
    const int shift;
    const decltype(get_qntz_func(qntz)) round;
    const bool wide, same_rne;
};

template <std::size_t SRC1_INC = 1, std::size_t SRC2_INC = 1, std::size_t DST_INC = 1>
using FloatingPointAdder = _FloatingPointAddSub<false, SRC1_INC, SRC2_INC, DST_INC>;

template <std::size_t SRC1_INC = 1, std::size_t SRC2_INC = 1, std::size_t DST_INC = 1>
using FloatingPointSubtractor = _FloatingPointAddSub<true, SRC1_INC, SRC2_INC, DST_INC>;

// One schedule for real and interleaved complex arrays. Widths, lane counts
// and strides are in elements, not the number of real components.
template <class Kernel, std::size_t Components> class FloatingPointDotSchedule {
protected:
    // Return false for the kernel's existing single-accumulator fast path.
    bool configure(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        QuantizationMode qntz,
        const std::optional<APyFloatAccumulatorOption>& options,
        bool is_short_mul,
        bool is_short_add
    )
    {
        if (is_short_add) {
            add_same_wl
                = _FloatingPointAddSubSameWl<false>(dst_spec, dst_spec, dst_spec, qntz);
        } else {
            add_general = _FloatingPointAddSubGeneral<false>(
                dst_spec, dst_spec, dst_spec, qntz
            );
        }

        if (options && options->dot_size != DotSize(DotProductMode::SEPARATE)) {
            lhs = src1_spec;
            rhs = src2_spec;
            result = dst_spec;
            quantization = qntz;
            const auto* size = std::get_if<std::size_t>(&options->dot_size);
            width = size ? *size : std::numeric_limits<std::size_t>::max();
            select_schedule<Update::FUSED>(*options, is_short_add);
            return true;
        }

        if (is_short_mul) {
            mul_short
                = _FloatingPointMultiplierShort(src1_spec, src2_spec, dst_spec, qntz);
        } else {
            mul_general
                = _FloatingPointMultiplierGeneral(src1_spec, src2_spec, dst_spec, qntz);
        }
        if (options && options->accumulators > 1) {
            if (is_short_mul) {
                select_schedule<Update::SHORT>(*options, is_short_add);
            } else {
                select_schedule<Update::GENERAL>(*options, is_short_add);
            }
            return true;
        }

        return false;
    }

public:
    bool requires_row_major_order() const { return serial; }

    void operator()(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t N,
        std::size_t M = 1,
        std::size_t DST_STEP = 1
    ) const
    {
        std::invoke(f, &kernel(), src1, src2, dst, N, M, DST_STEP);
    }

private:
    const Kernel& kernel() const { return static_cast<const Kernel&>(*this); }

    enum class Update { SHORT, GENERAL, FUSED };

    template <Update U>
    void select_schedule(const APyFloatAccumulatorOption& options, bool short_add)
    {
        accumulators = options.accumulators;
        serial = options.quantization == QuantizationMode::STOCH_EQUAL
            || options.quantization == QuantizationMode::STOCH_WEIGHTED;
        const bool blocked = options.distribution == AccumulatorDistribution::BLOCKED;
        const bool tree = options.reduction == AccumulatorReduction::TREE;
        using F = FloatingPointDotSchedule;
        if (short_add) {
            f = blocked ? &F::scheduled<U, true, true> : &F::scheduled<U, true, false>;
            reduce = tree ? &F::reduce_sums<true, true> : &F::reduce_sums<true, false>;
        } else {
            f = blocked ? &F::scheduled<U, false, true>
                        : &F::scheduled<U, false, false>;
            reduce
                = tree ? &F::reduce_sums<false, true> : &F::reduce_sums<false, false>;
        }
    }

    template <bool SHORT_ADD>
    void add_to(APyFloatData* sum, const APyFloatData* term) const
    {
        for (std::size_t k = 0; k < Components; ++k) {
            if constexpr (SHORT_ADD) {
                add_same_wl(sum + k, term + k, sum + k);
            } else {
                add_general(sum + k, term + k, sum + k);
            }
        }
    }

    template <bool SHORT_ADD, bool TREE> void reduce_sums(std::size_t active) const
    {
        if constexpr (TREE) {
            // Leave an unpaired node in place for the next level.
            for (std::size_t step = 1; step < active; step *= 2) {
                for (std::size_t i = 0; i + step < active; i += 2 * step) {
                    add_to<SHORT_ADD>(
                        sums.data() + i * Components,
                        sums.data() + (i + step) * Components
                    );
                }
            }
        } else {
            for (std::size_t i = 1; i < active; ++i) {
                add_to<SHORT_ADD>(sums.data(), sums.data() + i * Components);
            }
        }
    }

    template <Update U, bool SHORT_ADD, bool BLOCKED>
    void scheduled(
        const APyFloatData* a,
        const APyFloatData* b,
        APyFloatData* dst,
        std::size_t n,
        std::size_t rows,
        std::size_t dst_step
    ) const
    {
        if (!n) {
            for (std::size_t row = 0; row < rows; ++row) {
                std::fill_n(
                    dst + row * dst_step * Components, Components, APyFloatData {}
                );
            }
            return;
        }
        // n is the current overlap, not necessarily the length of either input.
        // This form of ceil(n / width) also works for FULL and very large widths.
        const auto groups = 1 + (n - 1) / width;
        const auto active = std::min(groups, accumulators);
        const auto per_block = groups / active;
        const auto extra = groups % active;
        for (std::size_t row = 0; row < rows; ++row) {
            sums.assign(active * Components, APyFloatData {});
            std::size_t lane = 0, block_end = per_block + (extra != 0);
            for (std::size_t j = 0; j < groups; ++j) {
                auto* sum = sums.data() + lane * Components;
                if constexpr (U == Update::FUSED) {
                    const auto start = j * width;
                    kernel().fused_update(
                        a + Components * start,
                        b + Components * start,
                        std::min(width, n - start),
                        sum
                    );
                } else {
                    APyFloatData product[Components];
                    kernel().template separate_product<U == Update::SHORT, SHORT_ADD>(
                        a + Components * j, b + Components * j, product
                    );
                    add_to<SHORT_ADD>(sum, product);
                }
                if constexpr (BLOCKED) {
                    // Give one extra group to each of the first 'extra' lanes.
                    if (j + 1 == block_end) {
                        ++lane;
                        block_end += per_block + (lane < extra);
                    }
                } else if (++lane == active) {
                    lane = 0;
                }
            }
            if (active > 1) {
                (this->*reduce)(active);
            }
            std::copy_n(sums.data(), Components, dst + row * dst_step * Components);
            a += n * Components;
        }
    }

protected:
    // Pointer `f` to the correct function based on the floating-point specs
    void (Kernel::*f)(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t N,
        std::size_t M,
        std::size_t DST_STEP
    ) const;

    _FloatingPointAddSubSameWl<false> add_same_wl;
    _FloatingPointAddSubGeneral<false> add_general;
    _FloatingPointMultiplierShort mul_short;
    _FloatingPointMultiplierGeneral mul_general;

    // Keep scheduled-only state after the default loop's arithmetic functors.
    APyFloatSpec lhs {}, rhs {}, result {};
    QuantizationMode quantization {};
    std::size_t width = 1, accumulators = 1;
    bool serial = false;
    void (FloatingPointDotSchedule::*reduce)(std::size_t) const = nullptr;
    // Matrix workers each own a functor copy. Reuse its capacity across outputs.
    mutable std::vector<APyFloatData> sums;
};

class FloatingPointInnerProduct
    : public FloatingPointDotSchedule<FloatingPointInnerProduct, 1> {
    friend class FloatingPointDotSchedule<FloatingPointInnerProduct, 1>;

public:
    explicit FloatingPointInnerProduct(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz,
        const std::optional<APyFloatAccumulatorOption>& options = std::nullopt
    )
    {
        using F = FloatingPointInnerProduct;
        bool is_short_mul = src1_spec.man_bits + src2_spec.man_bits <= _MAN_LIMIT_BITS;
        bool is_short_add = qntz != QuantizationMode::STOCH_WEIGHTED
            && std::size_t(dst_spec.man_bits + 5) <= _MAN_T_SIZE_BITS;

        if (configure(
                src1_spec,
                src2_spec,
                dst_spec,
                qntz,
                options,
                is_short_mul,
                is_short_add
            )) {
            return;
        }
        // Only the ordinary, separately rounded, single-accumulator schedule
        // reaches here. Mixed inputs can still use the packed accumulator.
        if (is_short_mul && supports_packed_add(dst_spec, qntz)) {
            constexpr auto Q = QuantizationMode::RND_CONV;
            f = dst_spec.man_bits <= 15 && src1_spec == dst_spec
                    && src2_spec == dst_spec
                ? &F::inner_product<true, true, Q, true, true>
                : &F::inner_product<true, true, Q, true>;
            return;
        }

        dispatch_quantization_mode(qntz, [&](auto mode) {
            constexpr auto Q = decltype(mode)::value;
            if (is_short_mul) {
                f = is_short_add ? &F::inner_product<true, true, Q>
                                 : &F::inner_product<true, false, Q>;
            } else {
                // Neither general functor needs a mode-specific loop.
                f = is_short_add ? &F::inner_product<false, true, Q>
                                 : &F::inner_product<false, false>;
            }
        });
    }

private:
    void fused_update(
        const APyFloatData* a, const APyFloatData* b, std::size_t n, APyFloatData* sum
    ) const;

    template <bool SHORT_MUL, bool SHORT_ADD>
    void separate_product(
        const APyFloatData* a, const APyFloatData* b, APyFloatData* product
    ) const
    {
        if constexpr (SHORT_MUL) {
            mul_short(a, b, product);
        } else {
            mul_general(a, b, product);
        }
    }

    template <
        bool SHORT_MUL,
        bool SHORT_ADD,
        QuantizationMode Q = QuantizationMode::RND_CONV,
        bool PACKED_ADD = false,
        bool NORMAL_MUL = false>
    void inner_product(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t N,
        std::size_t M,
        std::size_t DST_STEP
    ) const
    {
        // Matrix-vector multiplication $`A \times b`$, where
        // * A: [ `M` x `N` ]
        // * b: [ `N` x `1` ]
        APyFloatData product { 0, 0, 0 };
        for (std::size_t m = 0; m < M; m++) {
            auto A_it = src1 + N * m;
            APyFloatData sum { 0, 0, 0 };
            for (std::size_t n = 0; n < N; n++) {
                if constexpr (NORMAL_MUL) {
                    mul_short.multiply_short_rne(A_it[n], src2[n], product);
                } else if constexpr (SHORT_MUL) {
                    mul_short.multiply_rounded<Q, true>(A_it + n, src2 + n, &product);
                } else {
                    mul_general(A_it + n, src2 + n, &product);
                }
                if constexpr (PACKED_ADD) {
                    add_same_wl.accumulate_packed(sum, product);
                } else if constexpr (SHORT_ADD) {
                    add_same_wl.add_rounded<Q>(&sum, &product, &sum);
                } else {
                    add_general(&sum, &product, &sum);
                }
            }
            *(dst + DST_STEP * m) = sum;
        }
    }
};

#undef APYTYPES_HAS_MSVC_UDIV128
#endif // _APYFLOAT_UTIL_H
