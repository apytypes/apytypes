// Elementwise addition/subtraction in a common floating-point format.
#undef HWY_TARGET_INCLUDE
#define HWY_TARGET_INCLUDE "src/apyfloat_simd.cc"
#include <hwy/foreach_target.h>
#include <hwy/highway.h>

#include "apytypes_simd.h"
#include <cstring>

HWY_BEFORE_NAMESPACE();
namespace simd {
namespace HWY_NAMESPACE {
    namespace hn = hwy::HWY_NAMESPACE;
    using Q = QuantizationMode;

#if HWY_TARGET != HWY_SCALAR
    template <class D>
    HWY_INLINE void broadcast_float(
        D d,
        const APyFloatData* src,
        bool repeat_pair,
        hn::Vec<D>& sign,
        hn::Vec<D>& exp,
        hn::Vec<D>& man,
        hn::Vec<D>& high
    )
    {
        using T = hn::TFromD<D>;
        high = hn::Zero(d);
        sign = hn::Set(d, T(src->sign));
        exp = hn::Set(d, T(src->exp));
        man = hn::Set(d, T(src->man));
        if constexpr (sizeof(T) == 4) {
            high = hn::Set(d, T(src->man >> 32));
        }
        if (repeat_pair) {
            sign = hn::OddEven(hn::Set(d, T(src[1].sign)), sign);
            exp = hn::OddEven(hn::Set(d, T(src[1].exp)), exp);
            man = hn::OddEven(hn::Set(d, T(src[1].man)), man);
            if constexpr (sizeof(T) == 4) {
                high = hn::OddEven(hn::Set(d, T(src[1].man >> 32)), high);
            }
        }
    }

    // Copy object representations instead of aliasing APyFloatData as integers.
    // Each record is four 32-bit words or two 64-bit words. Only the bool byte
    // of the first word is meaningful; never use its padding in comparisons.
    template <class D>
    HWY_INLINE void load_float(
        D d,
        const APyFloatData* src,
        hn::Vec<D>& sign,
        hn::Vec<D>& exp,
        hn::Vec<D>& man,
        hn::Vec<D>& high
    )
    {
        using T = hn::TFromD<D>;
        high = hn::Zero(d);
        HWY_ALIGN T words[hn::MaxLanes(d) * (16 / sizeof(T))];
        std::memcpy(words, src, hn::Lanes(d) * sizeof(APyFloatData));
        if constexpr (sizeof(T) == 4) {
#if HWY_IS_BIG_ENDIAN
            hn::LoadInterleaved4(d, words, sign, exp, high, man);
#else
            hn::LoadInterleaved4(d, words, sign, exp, man, high);
#endif
        } else {
            hn::LoadInterleaved2(d, words, sign, man);
#if HWY_IS_BIG_ENDIAN
            exp = hn::And(sign, hn::Set(d, T(0xffffffff)));
#else
            exp = hn::ShiftRight<32>(sign);
#endif
        }
#if HWY_IS_BIG_ENDIAN
        sign = hn::ShiftRight<8 * (sizeof(T) - 1)>(sign);
#else
        sign = hn::And(sign, hn::Set(d, T(1)));
#endif
    }

    template <class D>
    HWY_INLINE void
    store_float(D d, APyFloatData* dst, hn::Vec<D> sign, hn::Vec<D> exp, hn::Vec<D> man)
    {
        using T = hn::TFromD<D>;
        HWY_ALIGN T words[hn::MaxLanes(d) * (16 / sizeof(T))];
#if HWY_IS_BIG_ENDIAN
        sign = hn::ShiftLeft<8 * (sizeof(T) - 1)>(sign);
        if constexpr (sizeof(T) == 4) {
            hn::StoreInterleaved4(sign, exp, hn::Zero(d), man, d, words);
        } else {
            hn::StoreInterleaved2(hn::Or(sign, exp), man, d, words);
        }
#else
        if constexpr (sizeof(T) == 4) {
            hn::StoreInterleaved4(sign, exp, man, hn::Zero(d), d, words);
        } else {
            hn::StoreInterleaved2(hn::Or(sign, hn::ShiftLeft<32>(exp)), man, d, words);
        }
#endif
        std::memcpy(dst, words, hn::Lanes(d) * sizeof(APyFloatData));
    }

    // keep includes the hidden bit. tail contains a guard bit and a sticky
    // remainder, so comparing it with half also detects exact halfway cases.
    template <Q Mode, class D>
    HWY_INLINE hn::Vec<D>
    round_sum(D d, hn::Vec<D> keep, hn::Vec<D> tail, hn::Vec<D> half, hn::Vec<D> sign)
    {
        using T = hn::TFromD<D>;
        const auto one = hn::Set(d, T(1));
        const auto inexact = hn::Ne(tail, hn::Zero(d));
        if constexpr (Mode == Q::TRN_ZERO) {
            return keep;
        } else if constexpr (Mode == Q::TRN_MAG) {
            return hn::Add(keep, sign);
        } else if constexpr (Mode == Q::JAM) {
            return hn::Or(keep, one);
        } else if constexpr (Mode == Q::JAM_UNBIASED) {
            return hn::Or(keep, hn::IfThenElseZero(inexact, one));
        } else if constexpr (
            Mode == Q::TRN || Mode == Q::TRN_INF || Mode == Q::TRN_AWAY
        ) {
            const auto up = Mode == Q::TRN ? sign
                : Mode == Q::TRN_INF       ? hn::Xor(sign, one)
                                           : one;
            return hn::Add(keep, hn::IfThenElseZero(inexact, up));
        } else if constexpr (Mode == Q::STOCH_EQUAL) {
            // Draw once per inexact element, in the same order as the scalar loop.
            if (hn::AllFalse(d, inexact)) {
                return keep;
            }
            HWY_ALIGN T draws[hn::MaxLanes(d)];
            hn::Store(hn::VecFromMask(d, inexact), d, draws);
            for (std::size_t i = 0; i < hn::Lanes(d); ++i) {
                if (draws[i]) {
                    draws[i] = T(rnd64_fp() & 1);
                }
            }
            return hn::Add(keep, hn::Load(d, draws));
        } else {
            auto tie = hn::Zero(d); // RND_ZERO
            if constexpr (Mode == Q::RND_CONV) {
                tie = hn::And(keep, one);
            } else if constexpr (Mode == Q::RND_CONV_ODD) {
                tie = hn::AndNot(keep, one);
            } else if constexpr (Mode == Q::RND_INF) {
                tie = one;
            } else if constexpr (Mode == Q::RND) {
                tie = hn::Xor(sign, one);
            } else if constexpr (Mode == Q::RND_MIN_INF) {
                tie = sign;
            }
            const auto up = hn::Gt(hn::Add(tail, tie), half);
            return hn::Add(keep, hn::IfThenElseZero(up, one));
        }
    }

    // The hidden bit and two alignment bits must fit in a lane. The exponent
    // is kept separately, so its width does not limit the fraction width.
    template <typename T, Q Mode, bool SUBNORMALS = true>
    HWY_NOINLINE void add_loop(
        const FloatAddSub& op,
        const APyFloatData* lhs,
        const APyFloatData* rhs,
        APyFloatData* dst,
        std::size_t n
    )
    {
        // Bound the deinterleaving scratch buffers on scalable-vector targets.
        constexpr hn::CappedTag<T, 64 / sizeof(T)> d;
        const auto lanes = hn::Lanes(d);
        // Every block and scalar tail must start on a real component.
        if (op.repeat_pair && lanes % 2 != 0) {
            return op.scalar(op.context, lhs, rhs, dst, n);
        }
        constexpr unsigned width = sizeof(T) * 8;
        const unsigned m = op.spec.man_bits;
        const bool full = m == width - 3;
        const int discard = full ? 2 : 3;
        const auto zero = hn::Zero(d);
        const auto one = hn::Set(d, T(1));
        const auto hidden = hn::Set(d, T(1) << m);
        const auto mask = hn::Sub(hidden, one);
        const auto max_exp = hn::Set(d, (T(1) << op.spec.exp_bits) - 1);
        const auto flip = hn::Set(d, T(op.subtract));
        const auto half = hn::Set(d, T(1) << (discard - 1));
        const auto low = hn::Set(d, (T(1) << discard) - 1);
        const auto leading = hn::Set(d, T(width - 1 - m - discard));
        const auto max_shift = hn::Set(d, T(width - 1));

        // Build a repeated scalar or complex pair just once per row.
        const auto lhs_inc = op.lhs_inc;
        const auto rhs_inc = op.rhs_inc;
        hn::Vec<decltype(d)> sa, ea, ma, ha, raw_sb, eb, mb, hb;
        if (!lhs_inc) {
            broadcast_float(d, lhs, op.repeat_pair, sa, ea, ma, ha);
        }
        if (!rhs_inc) {
            broadcast_float(d, rhs, op.repeat_pair, raw_sb, eb, mb, hb);
        }
        const auto end = n - n % lanes;
        for (std::size_t i = 0; i < end; i += lanes) {
            const auto* a = lhs + i * lhs_inc;
            const auto* b = rhs + i * rhs_inc;
            if (lhs_inc) {
                load_float(d, a, sa, ea, ma, ha);
            }
            if (rhs_inc) {
                load_float(d, b, raw_sb, eb, mb, hb);
            }
            auto ex = hn::Max(ea, eb);
            auto ey = hn::Min(ea, eb);
            const auto invalid
                = hn::Or(hn::Or(ha, hb), hn::AndNot(mask, hn::Or(ma, mb)));
            if (!hn::AllTrue(d, hn::And(hn::Lt(ex, max_exp), hn::Eq(invalid, zero)))) {
                op.scalar(op.context, a, b, dst + i, lanes);
                continue;
            }
            const auto sb = hn::Xor(raw_sb, flip);
            const auto swap
                = hn::Or(hn::Gt(eb, ea), hn::And(hn::Eq(ea, eb), hn::Gt(mb, ma)));
            auto sign = hn::IfThenElse(swap, sb, sa);
            // Subnormals have exponent one but no implicit leading bit.
            const auto mx = hn::ShiftLeft<2>(hn::Or(
                hn::IfThenElse(swap, mb, ma),
                hn::IfThenElseZero(hn::Ne(ex, zero), hidden)
            ));
            const auto my = hn::ShiftLeft<2>(hn::Or(
                hn::IfThenElse(swap, ma, mb),
                hn::IfThenElseZero(hn::Ne(ey, zero), hidden)
            ));
            if constexpr (SUBNORMALS) {
                ex = hn::Max(ex, one);
                ey = hn::Max(ey, one);
            }
            // Otherwise exponent-zero inputs are already signed zeros.
            const auto delta = hn::Sub(ex, ey);
            // Per-lane shifts must be in range even on targets that mask the count.
            const auto shift = hn::Min(delta, max_shift);
            const auto y
                = hn::IfThenElseZero(hn::Le(delta, max_shift), hn::Shr(my, shift));
            auto sticky = hn::IfThenElseZero(hn::Ne(hn::Shl(y, shift), my), one);
            const auto add = hn::Eq(sa, sb);
            // On subtraction borrow one unit for a discarded positive remainder.
            auto sum
                = hn::IfThenElse(add, hn::Add(mx, y), hn::Sub(hn::Sub(mx, y), sticky));
            if (full) {
                // With 29 or 61 fraction bits the carry is outside the lane.
                const auto carry = hn::And(add, hn::Lt(sum, mx));
                sticky = hn::Or(sticky, hn::IfThenElseZero(carry, hn::And(sum, one)));
                sum = hn::IfThenElse(
                    carry,
                    hn::Or(hn::ShiftRight<1>(sum), hn::Set(d, T(1) << (width - 1))),
                    sum
                );
                ex = hn::Sub(ex, hn::IfThenElseZero(hn::Not(carry), one));
            }
            const auto cancel = hn::Eq(sum, zero);
            sign = hn::IfThenElse(
                cancel, Mode == Q::TRN ? hn::Or(sa, sb) : hn::And(sa, sb), sign
            );
            ex = hn::IfThenZeroElse(cancel, ex);
            // Stop normalization at the subnormal boundary. The hidden bit of
            // the rounded result contributes one to the exponent (two on carry).
            const auto left = hn::Min(ex, hn::Sub(hn::LeadingZeroCount(sum), leading));
            const auto norm = hn::Or(hn::Shl(sum, left), sticky);
            auto rounded = round_sum<Mode>(
                d, hn::ShiftRightSame(norm, discard), hn::And(norm, low), half, sign
            );
            if constexpr (Mode == Q::TRN_MAG) {
                // The wide scalar path returns signed zero before quantization.
                if (m > 59) {
                    rounded = hn::IfThenZeroElse(cancel, rounded);
                }
            }
            auto exp = hn::Add(hn::Sub(ex, left), hn::ShiftRightSame(rounded, int(m)));
            auto man = hn::And(rounded, mask);
            const auto overflow = hn::Ge(exp, max_exp);
            const auto saturate = hn::IfThenElse(
                hn::Eq(sign, one),
                hn::Set(d, T(!do_infinity(Mode, true))),
                hn::Set(d, T(!do_infinity(Mode, false)))
            );
            exp = hn::IfThenElse(overflow, hn::Sub(max_exp, saturate), exp);
            man = hn::IfThenElse(
                overflow, hn::IfThenElseZero(hn::Ne(saturate, zero), mask), man
            );
            if constexpr (!SUBNORMALS) {
                man = hn::IfThenZeroElse(hn::Eq(exp, zero), man);
            }
            store_float(d, dst + i, sign, exp, man);
        }
        if (end != n) {
            op.scalar(
                op.context,
                lhs + end * op.lhs_inc,
                rhs + end * op.rhs_inc,
                dst + end,
                n - end
            );
        }
    }
#endif

    HWY_ATTR void float_add_sub(
        const FloatAddSub& op,
        const APyFloatData* lhs,
        const APyFloatData* rhs,
        APyFloatData* dst,
        std::size_t n
    )
    {
#if HWY_TARGET != HWY_SCALAR
        if constexpr (
            sizeof(APyFloatData) == 16 && offsetof(APyFloatData, sign) == 0
            && offsetof(APyFloatData, exp) == 4 && offsetof(APyFloatData, man) == 8
            && sizeof(bool) == 1
        ) {
            // E1M0 has no finite nonzero value. In particular, JAM on exact
            // cancellation cannot be implemented by the ordinary overflow clamp.
            if (op.spec.exp_bits == 1 && op.spec.man_bits == 0) {
                return op.scalar(op.context, lhs, rhs, dst, n);
            }
            return dispatch_quantization_mode(op.mode, [&](auto mode) {
                constexpr auto q = decltype(mode)::value;
                if constexpr (q != Q::STOCH_WEIGHTED) {
                    if (op.spec.man_bits <= 29) {
                        return add_loop<std::uint32_t, q>(op, lhs, rhs, dst, n);
                    }
#if HWY_HAVE_INTEGER64
#if HWY_TARGET == HWY_SSE2 || HWY_TARGET == HWY_SSSE3
                    // Emulated 64-bit comparisons and shifts cost more than
                    // the packed scalar ties-to-even loop on these targets.
                    if constexpr (q == Q::RND_CONV) {
                        if (op.spec.man_bits <= 59
                            && op.spec.exp_bits + op.spec.man_bits <= 64) {
                            return op.scalar(op.context, lhs, rhs, dst, n);
                        }
                    }
#endif
                    return add_loop<std::uint64_t, q>(op, lhs, rhs, dst, n);
#endif
                }
                op.scalar(op.context, lhs, rhs, dst, n);
            });
        }
#endif
        op.scalar(op.context, lhs, rhs, dst, n);
    }
} // namespace HWY_NAMESPACE
} // namespace simd
HWY_AFTER_NAMESPACE();

#if HWY_ONCE
namespace simd {
HWY_EXPORT(float_add_sub);

void vector_float_add_sub(
    const FloatAddSub& op,
    const APyFloatData* lhs,
    const APyFloatData* rhs,
    APyFloatData* dst,
    std::size_t n
)
{
    HWY_DYNAMIC_DISPATCH(float_add_sub)(op, lhs, rhs, dst, n);
}
} // namespace simd
#endif
