#ifndef APYTYPES_APYFLOAT_FUSED_DOT_H
#define APYTYPES_APYFLOAT_FUSED_DOT_H

#include "apyfloat_fma.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace apyfloat_fma_detail {

// Each nonzero term starts in a 256-bit block. Keep that block and its
// successor: even 2^64 terms of 124 bits each need at most 188 bits above
// their starting positions. Thus no carry can cross an omitted block.
class GroupSum {
    static constexpr std::int64_t block_bits = 256;
    static constexpr std::size_t block_limbs = block_bits / APY_LIMB_SIZE_BITS;
    static_assert(2 * (_MAN_LIMIT_BITS + 1) + sizeof(std::size_t) * 8 < block_bits);

    std::vector<std::int64_t> blocks;
    std::vector<apy_limb_t> positive, negative;

    // Map a stored bit back to the original exponent range. If a borrow
    // ends in an omitted run of ones, its leading bit is just below the next
    // stored block. The trailing bit can never be in an omitted run.
    std::int64_t expand(std::int64_t bit) const
    {
        if (blocks.empty()) {
            return bit;
        }
        const auto i = std::size_t(bit / block_bits);
        if (bit % block_bits == block_bits - 1 && i + 1 < blocks.size()) {
            return blocks[i + 1] * block_bits - 1;
        }
        return blocks[i] * block_bits + bit % block_bits;
    }

public:
    // Reuse the classification pass for both sparse block selection and
    // accumulation. Capacity is retained by the worker across dot products.
    struct Term {
        std::int64_t scale;
        bool sign, zero;
    };
    std::vector<Term> terms;

    // Use a bounded dense buffer for nearby terms. Otherwise store just
    // the occupied blocks and their carry space, independent of gap length.
    template <class ProductScale>
    void reset(
        std::int64_t span,
        std::int64_t addend,
        std::size_t n,
        const ProductScale& product_scale
    )
    {
        blocks.clear();
        auto count = std::size_t(span / block_bits) + 2;
        if (count > 5) {
            const auto include = [&](std::int64_t offset) {
                if (offset >= 0) {
                    const auto block = offset / block_bits;
                    blocks.push_back(block);
                    blocks.push_back(block + 1);
                }
            };
            include(addend);
            for (std::size_t i = 0; i < n; ++i) {
                include(product_scale(i));
            }
            std::sort(blocks.begin(), blocks.end());
            blocks.erase(std::unique(blocks.begin(), blocks.end()), blocks.end());
            count = blocks.size();
        }
        positive.assign(count * block_limbs, 0);
        negative.assign(count * block_limbs, 0);
    }

    // Align only within a limb. Keep signs separate so a long borrow is
    // needed just once, after all products and the incoming value are added.
    void add(bool sign, std::int64_t offset, man_t x, man_t y = 1)
    {
        if (!blocks.empty()) {
            const auto block = offset / block_bits;
            const auto it = std::lower_bound(blocks.begin(), blocks.end(), block);
            offset = (it - blocks.begin()) * block_bits + offset % block_bits;
        }
        std::array<apy_limb_t, 128 / APY_LIMB_SIZE_BITS + 1> term {};
        exact_product(term.data(), x, y);
        limb_vector_lsl(
            term.begin(), term.end(), unsigned(offset % APY_LIMB_SIZE_BITS)
        );
        auto& dst = sign ? negative : positive;
        apy_inplace_addition(
            dst.begin() + offset / APY_LIMB_SIZE_BITS,
            dst.end(),
            term.begin(),
            term.end()
        );
    }

    man_t word(std::int64_t index) const
    {
        constexpr auto words = block_bits / 64;
        if (!blocks.empty()) {
            const auto block = index / words;
            const auto it = std::lower_bound(blocks.begin(), blocks.end(), block);
            if (it == blocks.end()) {
                return 0;
            }
            const auto i = it - blocks.begin();
            if (*it != block) {
                // Before subtraction the upper bit preceding a gap was zero
                // in both sums. Afterwards it records the borrow across it.
                const auto last = positive[i * block_limbs - 1];
                return (last >> (APY_LIMB_SIZE_BITS - 1)) ? ~man_t(0) : 0;
            }
            index = i * words + index % words;
        }
        const auto limb = std::size_t(index) * (64 / APY_LIMB_SIZE_BITS);
        return limb < positive.size() ? limb_vector_to_uint64(positive, limb) : 0;
    }

    APyFloatData
    finish(std::int64_t base, const APyFloatSpec& dst, QuantizationMode qntz)
    {
        const bool sign = apy_subtraction_same_length(
            positive.data(), positive.data(), negative.data(), positive.size()
        );
        if (sign) {
            apy_inplace_negate(positive.begin(), positive.end());
        }
        const auto leading
            = limb_vector_leading_zeros(positive.begin(), positive.end());
        const auto width = positive.size() * APY_LIMB_SIZE_BITS;
        if (leading == width) {
            return float_zero_sum(qntz == QuantizationMode::TRN, dst.man_bits, qntz);
        }
        const auto trailing
            = limb_vector_trailing_zeros(positive.begin(), positive.end());
        return round_exact(
            *this, base, expand(width - leading - 1), expand(trailing), sign, dst, qntz
        );
    }
};

// Both components run in sequence, so they can reuse the same worker storage.
inline GroupSum& group_scratch()
{
    static thread_local GroupSum sum;
    return sum;
}

} // namespace apyfloat_fma_detail

enum class DotComponent { REAL, COMPLEX_REAL, COMPLEX_IMAG };

//! One rounded component, including the incoming sum. For complex pairs the
//! interleaved inputs already give ac, bd; swap the RHS indices for ad, bc.
template <DotComponent Component = DotComponent::REAL>
static inline APyFloatData floating_point_fused_dot(
    const APyFloatData* a,
    const APyFloatSpec& a_spec,
    const APyFloatData* b,
    const APyFloatSpec& b_spec,
    std::size_t n,
    const APyFloatData& c,
    const APyFloatSpec& c_spec,
    const APyFloatSpec& dst,
    QuantizationMode qntz
)
{
    using namespace apyfloat_fma_detail;
    if constexpr (Component == DotComponent::REAL) {
        if (n == 1) {
            return floating_point_fma(*a, a_spec, *b, b_spec, c, c_spec, dst, qntz);
        }
    } else {
        n *= 2; // Two signed products per complex pair, even for width one.
    }
    if (!n && c_spec == dst) {
        return c;
    }

    const exp_t max_exp = (exp_t(1) << dst.exp_bits) - 1;
    if (is_nan(c, c_spec)) {
        return { c.sign, max_exp, 1 };
    }
    bool infinite = is_inf(c, c_spec);
    bool inf_sign = c.sign;
    bool same_sign = true;
    bool nonzero = !is_zero(c);
    const auto addend_scale = scale(c, c_spec);
    auto base = addend_scale;
    auto highest = base;
    const auto rhs = [&](std::size_t i) -> const APyFloatData& {
        return b[Component == DotComponent::COMPLEX_IMAG ? (i ^ 1) : i];
    };
    const auto product_sign = [&](std::size_t i) {
        const bool subtract = Component == DotComponent::COMPLEX_REAL && (i & 1);
        return (a[i].sign != rhs(i).sign) != subtract;
    };
    auto& sum = group_scratch();
    auto& terms = sum.terms;
    if (terms.size() < n) {
        terms.resize(n);
    }
    // Classify all contributions before returning an infinity. A later
    // invalid product or opposite infinity still turns the group into NaN.
    for (std::size_t i = 0; i < n; ++i) {
        const bool sign = product_sign(i);
        same_sign &= sign == c.sign;
        const bool zero = is_zero(a[i]) || is_zero(rhs(i));
        if (is_max_exponent(a[i], a_spec) || is_max_exponent(rhs(i), b_spec)) {
            if (zero || is_nan(a[i], a_spec) || is_nan(rhs(i), b_spec)
                || (infinite && inf_sign != sign)) {
                return { sign, max_exp, 1 };
            }
            infinite = true;
            inf_sign = sign;
        } else {
            auto& term = terms[i];
            term.sign = sign;
            term.zero = zero;
            if (!zero) {
                term.scale = scale(a[i], a_spec) + scale(rhs(i), b_spec);
                base = nonzero ? std::min(base, term.scale) : term.scale;
                highest = nonzero ? std::max(highest, term.scale) : term.scale;
                nonzero = true;
            }
        }
    }
    if (infinite) {
        return { inf_sign, max_exp, 0 };
    }
    if (!nonzero) {
        return float_zero_sum(
            same_sign ? c.sign : qntz == QuantizationMode::TRN, dst.man_bits, qntz
        );
    }

    const auto addend = is_zero(c) ? -1 : addend_scale - base;
    const auto offset = [&](std::size_t i) -> std::int64_t {
        return terms[i].zero ? -1 : terms[i].scale - base;
    };
    sum.reset(highest - base, addend, n, offset);
    if (addend >= 0) {
        sum.add(c.sign, addend, true_man(c, c_spec));
    }
    for (std::size_t i = 0; i < n; ++i) {
        const auto shift = offset(i);
        if (shift >= 0) {
            sum.add(
                terms[i].sign, shift, true_man(a[i], a_spec), true_man(rhs(i), b_spec)
            );
        }
    }
    return sum.finish(base, dst, qntz);
}

#endif
