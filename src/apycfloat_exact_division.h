#ifndef APYTYPES_APYCFLOAT_EXACT_DIVISION_H
#define APYTYPES_APYCFLOAT_EXACT_DIVISION_H

#include "apyfloat_fma.h"
#include "apytypes_scratch_vector.h"

#include <algorithm>
#include <array>

namespace apycfloat_division_detail {

// Cache exact products, not their alignment: the gaps also depend on the
// numerator and on the number of quotient bits requested.
struct Product {
    std::array<apy_limb_t, 128 / APY_LIMB_SIZE_BITS> limbs {};
    std::int64_t scale;
    bool sign, is_zero;

    Product(
        const APyFloatData& a,
        const APyFloatSpec& as,
        const APyFloatData& b,
        const APyFloatSpec& bs,
        bool negate = false
    )
        : scale(apyfloat_fma_detail::scale(a, as) + apyfloat_fma_detail::scale(b, bs))
        , sign((a.sign != b.sign) != negate)
    {
        const auto x = true_man(a, as);
        const auto y = true_man(b, bs);
        is_zero = !x || !y;
        apyfloat_fma_detail::exact_product(limbs.data(), x, y);
    }

    bool zero() const { return is_zero; }
};

// The first 128 quotient bits need at most two 512-bit gaps and one product.
// Only weighted rounding with a tied random prefix can need more space.
using Limbs = ScratchVector<apy_limb_t, 1152 / APY_LIMB_SIZE_BITS>;

struct ProductSum {
    Product high, low;

    ProductSum(Product a, Product b)
        : high(a)
        , low(b)
    {
        if (high.zero() || (!low.zero() && high.scale < low.scale)) {
            std::swap(high, low);
        }
    }

    std::int64_t gap() const { return low.zero() ? 0 : high.scale - low.scale; }

    bool materialize(Limbs& result, std::size_t offset, std::size_t gap) const
    {
        Limbs other(result.size());
        std::copy(high.limbs.begin(), high.limbs.end(), result.begin());
        std::copy(low.limbs.begin(), low.limbs.end(), other.begin());
        limb_vector_lsl(result.begin(), result.end(), unsigned(offset));
        limb_vector_lsl(other.begin(), other.end(), unsigned(offset - gap));
        if (high.sign == low.sign) {
            apy_addition_same_length(
                result.data(), result.data(), other.data(), result.size()
            );
        } else if (
            apy_subtraction_same_length(
                result.data(), result.data(), other.data(), result.size()
            )
        ) {
            apy_inplace_negate(result.begin(), result.end());
            return !high.sign;
        }
        return high.sign;
    }
};

// Binary long division of two exact two-product sums. Normalizing the
// integer operands separates the (unbounded) exponent from the quotient.
class Quotient {
    Limbs rem, divisor;

    bool less() const
    {
        return std::lexicographical_compare(
            rem.rbegin(), rem.rend(), divisor.rbegin(), divisor.rend()
        );
    }

public:
    bool sign;
    std::int64_t exponent;

    Quotient(const ProductSum& n, const ProductSum& d, std::int64_t bits)
        : exponent(n.high.scale - d.high.scale)
    {
        // Align the two high products at the same bit. Only three starting
        // positions remain: 0, -n.gap(), -d.gap(). Shorten empty runs in
        // BOTH integers together. A quotient-prefix comparison is the sign
        // of a sum of four shifted products. Each has <=124 bits, normalization
        // shifts by <256 bits (even after cancellation), and a prefix adds
        // at most 'bits' more. No term can reach across a retained gap.
        const auto limit = 384 + bits;
        const auto near_gap = std::min(n.gap(), d.gap());
        const auto far_gap = std::max(n.gap(), d.gap());
        const auto near_pos = std::min(near_gap, limit);
        const auto far_pos = near_pos + std::min(far_gap - near_gap, limit);
        const auto size = (far_pos + 128 + APY_LIMB_SIZE_BITS - 1) / APY_LIMB_SIZE_BITS;
        rem = Limbs(size);
        divisor = Limbs(size);
        sign = n.materialize(rem, far_pos, n.gap() == near_gap ? near_pos : far_pos);
        d.materialize(divisor, far_pos, d.gap() == near_gap ? near_pos : far_pos);
        if (!nonzero()) {
            return;
        }
        const auto rem_zeros = limb_vector_leading_zeros(rem.begin(), rem.end());
        const auto divisor_zeros
            = limb_vector_leading_zeros(divisor.begin(), divisor.end());
        exponent += std::int64_t(divisor_zeros) - std::int64_t(rem_zeros);
        // Leave headroom for normalization and the next remainder shift.
        limb_vector_lsl(rem.begin(), rem.end(), unsigned(rem_zeros - 2));
        limb_vector_lsl(divisor.begin(), divisor.end(), unsigned(divisor_zeros - 2));
        if (less()) {
            limb_vector_lsl(rem.begin(), rem.end(), 1);
            --exponent;
        }
    }

    bool nonzero() const
    {
        return std::any_of(rem.begin(), rem.end(), [](auto x) { return x != 0; });
    }

    man_t take(std::int64_t bits)
    {
        man_t result = 0;
        for (; bits > 0; --bits) {
            result <<= 1;
            if (!less()) {
                apy_subtraction_same_length(
                    rem.data(), rem.data(), divisor.data(), rem.size()
                );
                result |= 1;
            }
            limb_vector_lsl(rem.begin(), rem.end(), 1);
        }
        return result;
    }
};

struct Rounding {
    APyFloatSpec dst;
    QuantizationMode mode;
    decltype(get_qntz_func(mode)) round;
    exp_t max_exp = exp_t((1ULL << dst.exp_bits) - 1);
    man_t one = man_t(1) << dst.man_bits;
};

inline APyFloatData
component(const ProductSum& n, const ProductSum& d, const Rounding& rounding)
{
    const auto& [dst, mode, round, max_exp, one] = rounding;
    Quotient q(n, d, 128);
    if (!q.nonzero()) {
        const bool sign
            = n.high.sign == n.low.sign ? n.high.sign : mode == QuantizationMode::TRN;
        return float_zero_sum(sign, dst, mode);
    }
    const auto biased = q.exponent + dst.bias;
    if (biased >= max_exp) {
        return float_overflow(q.sign, max_exp, one, mode);
    }
    if (!dst.subnormals && biased <= 0)
        return { q.sign, 0, 0 };
    exp_t exp = biased > 0 ? exp_t(biased) : 0;
    const auto keep = dst.man_bits + std::min<std::int64_t>(1, biased);
    man_t man = q.take(keep);
    if (mode == QuantizationMode::STOCH_WEIGHTED) {
        // Compare a uniform binary fraction to the actual discarded quotient,
        // not to a sticky-bit approximation. Extend only on a 64-bit tie.
        if (q.nonzero() && (keep >= 0 || weighted_passes_zeros(-keep))) {
            auto consumed = std::max<std::int64_t>(keep, 0);
            for (;;) {
                const auto part = q.take(64);
                const auto threshold = ~rnd64_fp();
                if (part != threshold || !q.nonzero()) {
                    man += part > threshold;
                    break;
                }
                consumed += 64;
                q = Quotient(n, d, consumed + 64);
                q.take(consumed);
            }
        }
        if (man == 2 * one) {
            ++exp;
            man = 0;
        }
    } else {
        const auto guard = keep < 0 ? 0 : q.take(1);
        man = (man << 2) | (guard << 1) | man_t(q.nonzero());
        round(man, exp, max_exp, 2, q.sign, 2 * one, 1);
    }
    if (!exp && man >= one) {
        exp = 1;
    }
    return { q.sign, exp, man & (one - 1) };
}

inline ProductSum squared_norm(const APyFloatData* y, const APyFloatSpec& spec)
{
    return { { y[0], spec, y[0], spec }, { y[1], spec, y[1], spec } };
}

inline void exact_divide(
    const APyFloatData* lhs,
    const APyFloatSpec& xs,
    const APyFloatData* rhs,
    const APyFloatSpec& ys,
    APyFloatData* dst,
    const ProductSum& denominator,
    const Rounding& rounding
)
{
    const auto& a = lhs[0];
    const auto& b = lhs[1];
    const auto& c = rhs[0];
    const auto& d = rhs[1];
    const ProductSum real({ a, xs, c, ys }, { b, xs, d, ys });
    const ProductSum imag({ b, xs, c, ys }, { a, xs, d, ys, true });
    dst[0] = component(real, denominator, rounding);
    dst[1] = component(imag, denominator, rounding);
}

} // namespace apycfloat_division_detail

#endif
