#ifndef APYTYPES_APYFLOAT_FMA_H
#define APYTYPES_APYFLOAT_FMA_H

#include "apyfloat_util.h"

#include <array>
#include <cstdint>
#include <iterator>

namespace apyfloat_fma_detail {

// Each term fits in 128 bits. Keep both terms and up to 63 alignment bits,
// representing any intervening whole words implicitly. A subtraction borrows
// through that gap, so its words are all ones rather than all zeros.
constexpr std::int64_t storage_bits = 2 * 128 + 64;
using Magnitude = std::array<apy_limb_t, storage_bits / APY_LIMB_SIZE_BITS>;

struct ExactSum {
    Magnitude limbs {};
    std::int64_t gap_words = 0;
    bool subtract = false;

    man_t word(std::int64_t index) const
    {
        if (index >= 2) {
            if (index < 2 + gap_words) {
                return subtract ? ~man_t(0) : 0;
            }
            index -= gap_words;
        }
        return index >= storage_bits / 64
            ? 0
            : limb_vector_to_uint64(limbs, index * (64 / APY_LIMB_SIZE_BITS));
    }

    // Read 64 consecutive bits, zero-extended past either end.
    man_t window(std::int64_t start) const
    {
        if (start <= -64) {
            return 0;
        }
        if (start < 0) {
            return word(0) << -start;
        }
        const auto index = start / 64;
        const auto shift = start % 64;
        const auto low = word(index) >> shift;
        return shift ? low | (word(index + 1) << (64 - shift)) : low;
    }

    // Compare the entire discarded fraction to a uniform random fraction,
    // drawing another word only on a tie. A sticky bit cannot encode its weight.
    bool weighted_increment(std::int64_t cut, std::int64_t bottom) const
    {
        while (cut > bottom) {
            cut -= 64;
            const auto part = window(cut);
            const auto threshold = ~rnd64_fp();
            if (part != threshold) {
                return part > threshold;
            }
        }
        return false;
    }
};

} // namespace apyfloat_fma_detail

//! Round a*b + c once, directly into dst, without bounding the product exponent.
static inline APyFloatData floating_point_fma(
    const APyFloatData& a,
    const APyFloatSpec& a_spec,
    const APyFloatData& b,
    const APyFloatSpec& b_spec,
    const APyFloatData& c,
    const APyFloatSpec& c_spec,
    const APyFloatSpec& dst,
    QuantizationMode qntz
)
{
    using namespace apyfloat_fma_detail;
    const exp_t max_exp = (exp_t(1) << dst.exp_bits) - 1;
    bool sign = a.sign != b.sign;
    const bool subtract = sign != c.sign;
    const bool product_zero = is_zero(a) || is_zero(b);
    const bool product_inf = is_inf(a, a_spec) || is_inf(b, b_spec);
    if (is_nan(a, a_spec) || is_nan(b, b_spec) || is_nan(c, c_spec)
        || (product_inf && (product_zero || (subtract && is_inf(c, c_spec))))) {
        return { sign, max_exp, 1 };
    }
    if (product_inf || is_inf(c, c_spec)) {
        return { product_inf ? sign : c.sign, max_exp, 0 };
    }

    const apy_limb_t x[] = { UINT64_TO_LIMB(true_man(a, a_spec)) };
    const apy_limb_t y[] = { UINT64_TO_LIMB(true_man(b, b_spec)) };
    ExactSum sum;
    auto& high = sum.limbs;
    unsigned_product<true>(high.data(), x, std::size(x), y, std::size(y));
    Magnitude low { UINT64_TO_LIMB(true_man(c, c_spec)) };

    // Exponents here refer to the least significant bit, including for subnormals.
    auto high_exp
        = true_exp(a, a_spec) - a_spec.man_bits + true_exp(b, b_spec) - b_spec.man_bits;
    auto low_exp = true_exp(c, c_spec) - c_spec.man_bits;
    if (product_zero) {
        high_exp = low_exp;
    } else if (is_zero(c)) {
        low_exp = high_exp;
    }
    if (high_exp < low_exp) {
        std::swap(high_exp, low_exp);
        std::swap(high, low);
        sign = c.sign;
    }

    const auto delta = high_exp - low_exp;
    sum.gap_words = delta > 128 ? (delta - 128) / 64 : 0;
    sum.subtract = subtract;
    limb_vector_lsl(high.begin(), high.end(), unsigned(delta - 64 * sum.gap_words));
    if (!subtract) {
        apy_addition_same_length(high.data(), high.data(), low.data(), high.size());
    } else if (
        apy_subtraction_same_length(high.data(), high.data(), low.data(), high.size())
    ) {
        apy_inplace_negate(high.begin(), high.end());
        sign = !sign;
    }

    const auto leading = limb_vector_leading_zeros(high.begin(), high.end());
    if (leading == storage_bits) {
        return { subtract ? qntz == QuantizationMode::TRN : sign,
                 0,
                 man_t(qntz == QuantizationMode::JAM) };
    }
    // With a gap both terms are nonzero. Even for a borrow from a power of
    // two the leading bit is at least bit 127, and the low bit is below 128.
    const auto top = storage_bits - 1 - std::int64_t(leading) + 64 * sum.gap_words;
    const auto bottom
        = std::int64_t(limb_vector_trailing_zeros(high.begin(), high.end()));
    const auto biased = low_exp + top + dst.bias;
    const man_t one = man_t(1) << dst.man_bits;
    if (biased >= max_exp) {
        return do_infinity(qntz, sign) ? APyFloatData { sign, max_exp, 0 }
                                       : APyFloatData { sign, max_exp - 1, one - 1 };
    }

    // Move the rounding point for gradual underflow, not the rounded result.
    exp_t exp = biased > 0 ? exp_t(biased) : 0;
    const auto cut = top - dst.man_bits + (biased < 1 ? 1 - biased : 0);
    man_t man;
    if (qntz == QuantizationMode::STOCH_WEIGHTED) {
        man = sum.window(cut) + sum.weighted_increment(cut, bottom);
        if (man == 2 * one) {
            ++exp;
            man = 0;
        }
    } else {
        // Keep the hidden bit for tie parity even with zero explicit bits.
        // TRN_MAG acts on an unsigned magnitude; overflow used the original mode.
        man = (sum.window(cut - 1) << 1) | man_t(bottom < cut - 1);
        const auto round = get_qntz_func(
            qntz == QuantizationMode::TRN_MAG ? QuantizationMode::TRN_ZERO : qntz
        );
        round(man, exp, max_exp, 2, sign, 2 * one, 1);
    }
    if (!exp && man >= one) {
        exp = 1; // rounded up to the smallest normal
    }
    return { sign, exp, man & (one - 1) };
}

#endif
