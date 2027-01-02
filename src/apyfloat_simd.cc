// Elementwise floating-point arithmetic and conversion.
#undef HWY_TARGET_INCLUDE
#define HWY_TARGET_INCLUDE "src/apyfloat_simd.cc"
#include <hwy/foreach_target.h>
#include <hwy/highway.h>

#include "apytypes_simd.h"
#include "ieee754.h"
#include <cstring>

HWY_BEFORE_NAMESPACE();
namespace simd {
namespace HWY_NAMESPACE {
    namespace hn = hwy::HWY_NAMESPACE;
    using Q = QuantizationMode;

    constexpr bool packed_layout = sizeof(APyFloatData) == 16
        && offsetof(APyFloatData, sign) == 0 && offsetof(APyFloatData, exp) == 4
        && offsetof(APyFloatData, man) == 8 && sizeof(bool) == 1;

#if HWY_TARGET != HWY_SCALAR
    // A native low-half multiply alone (e.g. AVX-512DQ) is not sufficient.
    constexpr bool native_wide_multiply
        = (HWY_TARGET & (HWY_ALL_SVE | HWY_RVV | HWY_PPC10)) != 0;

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
        if constexpr (sizeof(T) == 4) {
            HWY_ALIGN T words[hn::MaxLanes(d) * 4];
            std::memcpy(words, src, hn::Lanes(d) * sizeof(APyFloatData));
#if HWY_IS_BIG_ENDIAN
            hn::LoadInterleaved4(d, words, sign, exp, high, man);
#else
            hn::LoadInterleaved4(d, words, sign, exp, man, high);
#endif
        } else {
#if HWY_TARGET == HWY_AVX2
            // MSVC otherwise copies through 128-bit stack stores followed by
            // 256-bit loads. Load object bytes directly, without aliasing as T.
            const hn::Repartition<unsigned char, D> bytes;
            const auto lo = hn::BitCast(
                d, hn::LoadU(bytes, reinterpret_cast<const unsigned char*>(src))
            );
            const auto* mid = src + hn::Lanes(d) / 2;
            const auto hi = hn::BitCast(
                d, hn::LoadU(bytes, reinterpret_cast<const unsigned char*>(mid))
            );
            sign = hn::ConcatEven(d, hi, lo);
            man = hn::ConcatOdd(d, hi, lo);
#else
            HWY_ALIGN T words[hn::MaxLanes(d) * 2];
            std::memcpy(words, src, hn::Lanes(d) * sizeof(APyFloatData));
            hn::LoadInterleaved2(d, words, sign, man);
#endif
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
    HWY_INLINE hn::Vec<D> round_magnitude(
        D d, hn::Vec<D> keep, hn::Vec<D> tail, hn::Vec<D> half, hn::Vec<D> sign
    )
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

    template <Q Mode, class D>
    HWY_INLINE void finish_result(
        D d,
        hn::Vec<D> sign,
        hn::Vec<D>& exp,
        hn::Vec<D>& man,
        hn::Vec<D> max_exp,
        hn::Vec<D> mask
    )
    {
        using T = hn::TFromD<D>;
        const auto zero = hn::Zero(d);
        const auto overflow = hn::Ge(exp, max_exp);
        const auto saturate = hn::IfThenElse(
            hn::Ne(sign, zero),
            hn::Set(d, T(!do_infinity(Mode, true))),
            hn::Set(d, T(!do_infinity(Mode, false)))
        );
        exp = hn::IfThenElse(overflow, hn::Sub(max_exp, saturate), exp);
        man = hn::IfThenElse(
            overflow, hn::IfThenElseZero(hn::Ne(saturate, zero), mask), man
        );
    }

    // Two 64-bit vectors hold the exact products of up to 62-bit significands.
    template <class D>
    HWY_INLINE void
    wide_product(D d, hn::Vec<D> x, hn::Vec<D> y, hn::Vec<D>& lo, hn::Vec<D>& hi)
    {
        if constexpr (native_wide_multiply || HWY_IS_BIG_ENDIAN) {
            lo = hn::Mul(x, y);
            hi = hn::MulHigh(x, y);
            return;
        }
        // Share four widening multiplies between the two halves. Each upper
        // digit has at most 30 bits, so both cross products and the carry
        // from the low product can be summed without overflowing a lane.
        const hn::Repartition<std::uint32_t, D> d32;
        const auto a = hn::BitCast(d32, x);
        const auto b = hn::BitCast(d32, y);
        const auto ah = hn::BitCast(d32, hn::ShiftRight<32>(x));
        const auto bh = hn::BitCast(d32, hn::ShiftRight<32>(y));
        const auto ll = hn::MulEven(a, b);
        const auto cross = hn::Add(hn::MulEven(a, bh), hn::MulEven(ah, b));
        const auto mid = hn::Add(cross, hn::ShiftRight<32>(ll));
        lo = hn::Or(hn::ShiftLeft<32>(mid), hn::And(ll, hn::Set(d, 0xffffffffULL)));
        hi = hn::Add(hn::MulEven(ah, bh), hn::ShiftRight<32>(mid));
    }

    template <Q Mode, bool WIDE, class D>
    HWY_INLINE bool multiply_block(
        D d,
        const APyFloatSpec& spec,
        hn::Vec<D> sign,
        hn::Vec<D> ea,
        hn::Vec<D> ma,
        hn::Vec<D> eb,
        hn::Vec<D> mb,
        hn::Vec<D> hidden,
        hn::Vec<D> max_exp,
        hn::Vec<D>& exp,
        hn::Vec<D>& man
    )
    {
        using T = hn::TFromD<D>;
        constexpr unsigned width = sizeof(T) * 8;
        const unsigned m = spec.man_bits;
        const auto zero = hn::Zero(d);
        const auto one = hn::Set(d, T(1));
        auto mx = hn::Or(ma, hn::IfThenElseZero(hn::Ne(ea, zero), hidden));
        auto my = hn::Or(mb, hn::IfThenElseZero(hn::Ne(eb, zero), hidden));
        auto bias = hn::Set(d, T(spec.bias));
        auto high = zero;
        hn::Vec<D> product;
        if constexpr (WIDE) {
            // Normalize inputs instead of shifting a 128-bit product left.
            if (spec.subnormals) {
                if (!hn::AllTrue(d, hn::Ne(hn::Min(ea, eb), zero))) {
                    const auto leading = hn::Set(d, T(63 - m));
                    const auto sx = hn::Sub(hn::LeadingZeroCount(mx), leading);
                    const auto sy = hn::Sub(hn::LeadingZeroCount(my), leading);
                    mx = hn::Shl(mx, sx);
                    my = hn::Shl(my, sy);
                    ea = hn::Max(ea, one);
                    eb = hn::Max(eb, one);
                    bias = hn::Add(bias, hn::Add(sx, sy));
                }
            }
            wide_product(d, mx, my, product, high);
        } else if constexpr (sizeof(T) == 4) {
            product = hn::Mul(mx, my);
        } else {
            // Only the low 32 bits of each 64-bit lane are significant.
            const hn::Repartition<std::uint32_t, D> d32;
#if HWY_IS_BIG_ENDIAN
            product = hn::MulOdd(hn::BitCast(d32, mx), hn::BitCast(d32, my));
#else
            product = hn::MulEven(hn::BitCast(d32, mx), hn::BitCast(d32, my));
#endif
        }
        auto is_zero = hn::Eq(hn::Or(product, high), zero);
        if (spec.subnormals && !WIDE) {
            // Normalize a subnormal product only once, not each operand.
            if (!hn::AllTrue(d, hn::Ne(hn::Min(ea, eb), zero))) {
                ea = hn::Max(ea, one);
                eb = hn::Max(eb, one);
                const auto leading = hn::Set(d, T(width - 1 - 2 * m));
                const auto zeros = hn::LeadingZeroCount(product);
                const auto left = hn::Sub(hn::Max(zeros, leading), leading);
                product = hn::Shl(product, left);
                bias = hn::Add(bias, left);
            }
        }
        const auto carry = hn::ShiftRightSame(
            WIDE ? high : product, int(2 * m + 1) - (WIDE ? 64 : 0)
        );
        const auto sum = hn::Add(hn::Add(ea, eb), carry);
        auto discard = hn::Add(hn::Set(d, T(m)), carry);
        // Keep the exponent unsigned. A subnormal needs extra discarded bits,
        // not a second rounding. Defer extreme shifts to the scalar underflow rules.
        const auto base = hn::Add(bias, one);
        auto adjusted = sum;
        if (!spec.subnormals) {
            // Flush the exact product, even if it would round up to a normal.
            is_zero = hn::Or(is_zero, hn::Lt(sum, base));
        } else if (!WIDE || !hn::AllTrue(d, hn::Ge(sum, base))) {
            adjusted = hn::Max(sum, base);
            const auto extra = hn::IfThenZeroElse(is_zero, hn::Sub(adjusted, sum));
            discard = hn::Add(discard, extra);
            if (!hn::AllTrue(d, hn::Lt(discard, hn::Set(d, T(width))))) {
                return false;
            }
        }
        const auto unit = hn::Shl(one, discard);
        const auto tail = hn::And(product, hn::Sub(unit, one));
        auto half = hn::ShiftRight<1>(unit);
        if constexpr (!WIDE) {
            half = hn::Max(one, half); // No discarded bits when m == 0.
        }
        auto keep = hn::Shr(product, discard);
        if constexpr (WIDE) {
            // 32 <= discard < 64. All rounding bits still reside in the low word.
            keep = hn::Or(keep, hn::Shl(high, hn::Sub(hn::Set(d, T(64)), discard)));
        }
        const auto rounded = hn::IfThenZeroElse(
            is_zero, round_magnitude<Mode>(d, keep, tail, half, sign)
        );
        // The retained hidden bit supplies one exponent unit, two on a carry.
        exp = hn::IfThenZeroElse(
            is_zero,
            hn::Add(hn::Sub(adjusted, base), hn::ShiftRightSame(rounded, int(m)))
        );
        const auto mask = hn::Sub(hidden, one);
        man = hn::And(rounded, mask);
        finish_result<Mode>(d, sign, exp, man, max_exp, mask);
        return true;
    }

    template <typename T, Q Mode, bool WIDE = false, class Op>
    HWY_NOINLINE void binary_loop(
        const Op& op,
        const APyFloatData* lhs,
        const APyFloatData* rhs,
        APyFloatData* dst,
        std::size_t n
    )
    {
        // Bound the deinterleaving scratch buffers on scalable-vector targets.
        constexpr hn::CappedTag<T, 64 / sizeof(T)> d;
        const auto lanes = hn::Lanes(d);
        // Two emulated wide products do not beat the scalar RNE fast path.
        // Use the active lane count, including on scalable-vector targets.
        if constexpr (WIDE && Mode == Q::RND_CONV && !native_wide_multiply) {
            if (lanes <= 2) {
                return op.scalar(op.context, lhs, rhs, dst, n);
            }
        }
        constexpr bool complex_product = std::is_same_v<Op, ComplexFloatMultiply>;
        bool repeat_pair = complex_product;
        bool subtract = false;
        if constexpr (std::is_same_v<Op, FloatAddSub>) {
            repeat_pair = op.repeat_pair;
            subtract = op.subtract;
        }
        // Every block and scalar tail must start on a real component.
        if (repeat_pair && lanes % 2 != 0) {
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
        const auto flip = hn::Set(d, T(subtract));
        const auto half = hn::Set(d, T(1) << (discard - 1));
        const auto low = hn::Set(d, (T(1) << discard) - 1);
        const auto leading = hn::Set(d, T(width - 1 - m - discard));
        const auto max_shift = hn::Set(d, T(width - 1));

        // Build a repeated scalar or complex pair just once per row.
        const auto lhs_inc = op.lhs_inc;
        const auto rhs_inc = op.rhs_inc;
        hn::Vec<decltype(d)> a_sign, a_exp, a_man, ha, b_sign, b_exp, b_man, hb;
        if (!lhs_inc) {
            broadcast_float(d, lhs, repeat_pair, a_sign, a_exp, a_man, ha);
        }
        if (!rhs_inc) {
            broadcast_float(d, rhs, repeat_pair, b_sign, b_exp, b_man, hb);
        }
        const auto end = n - n % lanes;
        for (std::size_t i = 0; i < end; i += lanes) {
            const auto* a = lhs + i * lhs_inc;
            const auto* b = rhs + i * rhs_inc;
            if (lhs_inc) {
                load_float(d, a, a_sign, a_exp, a_man, ha);
            }
            if (rhs_inc) {
                load_float(d, b, b_sign, b_exp, b_man, hb);
            }
            auto sa = a_sign, ea = a_exp, ma = a_man;
            auto sb = hn::Xor(b_sign, flip), eb = b_exp, mb = b_man;
            const auto invalid
                = hn::Or(hn::Or(ha, hb), hn::AndNot(mask, hn::Or(ma, mb)));
            if (!hn::AllTrue(
                    d, hn::And(hn::Lt(hn::Max(ea, eb), max_exp), hn::Eq(invalid, zero))
                )) {
                op.scalar(op.context, a, b, dst + i, lanes);
                continue;
            }
            if constexpr (std::is_same_v<Op, FloatMultiply>) {
                const auto sign = hn::Xor(sa, sb);
                hn::Vec<decltype(d)> exp, man;
                if (!multiply_block<Mode, WIDE>(
                        d, op.spec, sign, ea, ma, eb, mb, hidden, max_exp, exp, man
                    )) {
                    op.scalar(op.context, a, b, dst + i, lanes);
                } else {
                    store_float(d, dst + i, sign, exp, man);
                }
                continue;
            }
            if constexpr (complex_product) {
                // [a,b] * [c,d]: round [ac,ad] and [bd,bc] separately, then
                // subtract in even lanes and add in odd lanes. Do not overwrite
                // the broadcast inputs or store anything until both products succeed.
                sa = hn::Xor(hn::DupEven(a_sign), b_sign);
                sb = hn::Xor(hn::DupOdd(a_sign), hn::Reverse2(d, b_sign));
                if (!multiply_block<Mode, WIDE>(
                        d,
                        op.spec,
                        sa,
                        hn::DupEven(a_exp),
                        hn::DupEven(a_man),
                        b_exp,
                        b_man,
                        hidden,
                        max_exp,
                        ea,
                        ma
                    )
                    || !multiply_block<Mode, WIDE>(
                        d,
                        op.spec,
                        sb,
                        hn::DupOdd(a_exp),
                        hn::DupOdd(a_man),
                        hn::Reverse2(d, b_exp),
                        hn::Reverse2(d, b_man),
                        hidden,
                        max_exp,
                        eb,
                        mb
                    )
                    || !hn::AllTrue(d, hn::Lt(hn::Max(ea, eb), max_exp))) {
                    op.scalar(op.context, a, b, dst + i, lanes);
                    continue;
                }
                sb = hn::Xor(sb, hn::OddEven(zero, one));
            }
            auto ex = hn::Max(ea, eb);
            auto ey = hn::Min(ea, eb);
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
            if (op.spec.subnormals) {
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
            const auto needed = hn::Sub(hn::LeadingZeroCount(sum), leading);
            const auto left = hn::Min(ex, needed);
            auto norm = hn::Or(hn::Shl(sum, left), sticky);
            // Mask before rounding so flushed lanes consume no stochastic draws.
            const auto tiny = hn::Gt(needed, ex);
            if (!op.spec.subnormals) {
                norm = hn::IfThenZeroElse(tiny, norm);
            }
            auto rounded = round_magnitude<Mode>(
                d, hn::ShiftRightSame(norm, discard), hn::And(norm, low), half, sign
            );
            if constexpr (Mode == Q::JAM || Mode == Q::TRN_MAG) {
                if (!op.spec.subnormals) {
                    rounded = hn::IfThenZeroElse(tiny, rounded);
                }
            }
            if constexpr (Mode == Q::TRN_MAG) {
                // The wide scalar path returns signed zero before quantization.
                if (m > 59) {
                    rounded = hn::IfThenZeroElse(cancel, rounded);
                }
            }
            auto exp = hn::Add(hn::Sub(ex, left), hn::ShiftRightSame(rounded, int(m)));
            auto man = hn::And(rounded, mask);
            finish_result<Mode>(d, sign, exp, man, max_exp, mask);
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

    template <class Op>
    HWY_ATTR void float_binary(
        const Op& op,
        const APyFloatData* lhs,
        const APyFloatData* rhs,
        APyFloatData* dst,
        std::size_t n
    )
    {
#if HWY_TARGET != HWY_SCALAR
        if constexpr (packed_layout) {
            // E1M0 has no finite nonzero value. In particular, JAM on exact
            // cancellation cannot be implemented by the ordinary overflow clamp.
            if (op.spec.exp_bits == 1 && op.spec.man_bits == 0) {
                return op.scalar(op.context, lhs, rhs, dst, n);
            }
            return dispatch_quantization_mode(op.mode, [&](auto mode) {
                constexpr auto q = decltype(mode)::value;
                if constexpr (std::is_base_of_v<FloatMultiply, Op>) {
                    if constexpr (q != Q::STOCH_WEIGHTED && q != Q::STOCH_EQUAL) {
                        // Leave headroom for the exponent sum and bias adjustments.
                        if (op.spec.man_bits <= 15 && op.spec.exp_bits <= 30
                            && op.spec.bias <= 0x7fffffffU) {
                            return binary_loop<std::uint32_t, q>(op, lhs, rhs, dst, n);
                        }
#if HWY_HAVE_INTEGER64
                        if (op.spec.man_bits <= 31) {
                            return binary_loop<std::uint64_t, q>(op, lhs, rhs, dst, n);
                        }
                        return binary_loop<std::uint64_t, q, /* WIDE = */ true>(
                            op, lhs, rhs, dst, n
                        );
#endif
                    }
                } else if constexpr (q != Q::STOCH_WEIGHTED) {
                    if (op.spec.man_bits <= 29) {
                        return binary_loop<std::uint32_t, q>(op, lhs, rhs, dst, n);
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
                    return binary_loop<std::uint64_t, q>(op, lhs, rhs, dst, n);
#endif
                }
                op.scalar(op.context, lhs, rhs, dst, n);
            });
        }
#endif
        op.scalar(op.context, lhs, rhs, dst, n);
    }

#if HWY_TARGET != HWY_SCALAR && HWY_HAVE_INTEGER64
    // NumPy buffers need not be aligned. Read the object representation, even
    // for IEEE input, and only sign extend signed integer dtypes.
    template <class T, class D>
    HWY_INLINE hn::Vec<D> load_words(D d, const unsigned char* src)
    {
        const hn::Rebind<T, D> small;
        const hn::Repartition<unsigned char, decltype(small)> bytes;
        const auto v = hn::BitCast(small, hn::LoadU(bytes, src));
        if constexpr (sizeof(T) == 8) {
            return hn::BitCast(d, v);
        } else if constexpr (std::is_signed_v<T>) {
            return hn::BitCast(d, hn::PromoteTo(hn::RebindToSigned<D>(), v));
        } else {
            return hn::PromoteTo(d, v);
        }
    }

    template <class D>
    HWY_INLINE hn::Vec<D> load_words(D d, const unsigned char* src, FloatInput input)
    {
        switch (input.bytes) {
        case 1:
            return input.is_signed ? load_words<std::int8_t>(d, src)
                                   : load_words<std::uint8_t>(d, src);
        case 2:
            return input.is_signed ? load_words<std::int16_t>(d, src)
                                   : load_words<std::uint16_t>(d, src);
        case 4:
            return input.is_signed ? load_words<std::int32_t>(d, src)
                                   : load_words<std::uint32_t>(d, src);
        default:
            return load_words<std::uint64_t>(d, src);
        }
    }

    template <class D>
    HWY_INLINE void store_real_as_complex(
        D d, APyFloatData* dst, hn::Vec<D> sign, hn::Vec<D> exp, hn::Vec<D> man
    )
    {
        // Interleave a positive zero imaginary component with each real value.
        HWY_ALIGN std::uint64_t words[hn::MaxLanes(d) * 4];
#if HWY_IS_BIG_ENDIAN
        const auto header = hn::Or(hn::ShiftLeft<56>(sign), exp);
#else
        const auto header = hn::Or(sign, hn::ShiftLeft<32>(exp));
#endif
        hn::StoreInterleaved4(header, man, hn::Zero(d), hn::Zero(d), d, words);
        std::memcpy(dst, words, 2 * hn::Lanes(d) * sizeof(APyFloatData));
    }

    // sig has its leading one at bit 63. Keep that bit through rounding so
    // carries, including the first normal and a zero-width fraction, work alike.
    template <class D>
    HWY_INLINE void convert_significand(
        D d,
        hn::Vec<D> sig,
        hn::Vec<D> sign,
        hn::Vec<D>& exp,
        hn::Vec<D>& man,
        int src_bits,
        const APyFloatSpec& output,
        Q mode
    )
    {
        const int m = output.man_bits;
        const int discard = 63 - m;
        const auto zero = hn::Zero(d);
        const auto one = hn::Set(d, 1);
        const auto half = hn::Set(d, 1ULL << (discard - 1));
        const auto mask = hn::Set(d, (1ULL << m) - 1);
        const auto max_exp = hn::Set(d, (1ULL << output.exp_bits) - 1);
        auto is_zero = hn::Eq(sig, zero);
        // exp is a rebased exponent in two's complement. Denormalize before
        // rounding, retaining a sticky bit even for shifts of 64 or more.
        const auto tiny = hn::Ge(hn::Sub(exp, one), hn::Set(d, 1ULL << 63));
        auto distance = zero;
        if (!output.subnormals) {
            is_zero = hn::Or(is_zero, tiny);
        } else if (!hn::AllFalse(d, tiny)) {
            distance
                = hn::IfThenElseZero(tiny, hn::Min(hn::Sub(one, exp), hn::Set(d, 63)));
            const auto shifted = hn::Shr(sig, distance);
            const auto lost = hn::Ne(hn::Shl(shifted, distance), sig);
            sig = hn::Or(shifted, hn::IfThenElseZero(lost, one));
        }
        const auto keep = hn::ShiftRightSame(sig, discard);
        const auto tail = hn::And(sig, hn::Set(d, (1ULL << discard) - 1));
        exp = hn::IfThenZeroElse(tiny, hn::Sub(exp, one));
        auto finish = [&](auto tag) {
            constexpr auto q = decltype(tag)::value;
            auto rounded = round_magnitude<q>(d, keep, tail, half, sign);
            if constexpr (q == Q::TRN_MAG || q == Q::JAM) {
                // These modes can change exact values, but only when the
                // scalar cast actually removes bits.
                if (m >= src_bits) {
                    rounded = hn::IfThenElse(
                        hn::Le(distance, hn::Set(d, m - src_bits)), keep, rounded
                    );
                }
            }
            exp = hn::Add(exp, hn::ShiftRightSame(rounded, m));
            man = hn::And(rounded, mask);
            finish_result<q>(d, sign, exp, man, max_exp, mask);
        };
        if (mode == Q::RND_CONV) {
            finish(std::integral_constant<Q, Q::RND_CONV> {});
        } else {
            dispatch_quantization_mode(mode, finish);
        }
        exp = hn::IfThenZeroElse(is_zero, exp);
        man = hn::IfThenZeroElse(is_zero, man);
    }

    template <class D>
    HWY_INLINE void convert_fields(
        D d,
        hn::Vec<D> sign,
        hn::Vec<D>& exp,
        hn::Vec<D>& man,
        FloatInput input,
        const APyFloatSpec& output,
        Q mode
    )
    {
        const auto src = input.spec;
        const auto zero = hn::Zero(d);
        const auto one = hn::Set(d, 1);
        const auto special = hn::Eq(exp, hn::Set(d, (1ULL << src.exp_bits) - 1));
        const auto payload = man;
        if (src != output) {
            const auto delta = hn::Set(d, std::uint64_t(output.bias) - src.bias);
            auto sig = hn::ShiftLeftSame(man, 63 - src.man_bits);
            const auto exp_zero = hn::Eq(exp, zero);
            exp = hn::Add(exp, delta);
            // Normalize subnormals without ever shifting by the lane width.
            const auto normal = hn::Or(sig, hn::Set(d, 1ULL << 63));
            if (!src.subnormals) {
                sig = hn::IfThenZeroElse(exp_zero, normal);
            } else if (!hn::AllFalse(d, exp_zero)) {
                const auto shift = hn::Min(hn::LeadingZeroCount(sig), hn::Set(d, 63));
                sig = hn::IfThenElse(exp_zero, hn::Shl(sig, shift), normal);
                exp = hn::IfThenElse(
                    exp_zero, hn::Sub(hn::Add(delta, one), shift), exp
                );
            } else {
                sig = normal;
            }
            convert_significand(d, sig, sign, exp, man, src.man_bits, output, mode);
        }
        if (!hn::AllFalse(d, special)) {
            auto nan = payload;
            if (input.kind == FloatInput::IEEE && src.man_bits < 52) {
                // Numeric NumPy input follows widening to double, unlike
                // raw fields. Only binary16 preserves signaling NaNs.
                nan = hn::ShiftLeftSame(payload, 52 - src.man_bits);
                if (src.man_bits != 10) {
                    nan = hn::Or(
                        nan,
                        hn::IfThenElseZero(
                            hn::Ne(payload, zero), hn::Set(d, 1ULL << 51)
                        )
                    );
                }
            }
            nan = hn::IfThenElse(
                hn::Lt(nan, hn::Set(d, 1ULL << output.man_bits)), nan, one
            );
            man = hn::IfThenElse(special, nan, man);
            exp = hn::IfThenElse(
                special, hn::Set(d, (1ULL << output.exp_bits) - 1), exp
            );
        }
    }
#endif

    HWY_ATTR std::size_t float_convert(
        const void* src,
        APyFloatData* dst,
        std::size_t n,
        FloatInput input,
        APyFloatSpec output,
        std::size_t stride,
        Q mode
    )
    {
#if HWY_TARGET != HWY_SCALAR && HWY_HAVE_INTEGER64
        if constexpr (packed_layout) {
            constexpr hn::CappedTag<std::uint64_t, 8> d;
            const auto lanes = hn::Lanes(d);
            const auto end = n - n % lanes;
            const auto s = input.spec;
            const auto exp_mask = hn::Set(d, (1ULL << s.exp_bits) - 1);
            const auto man_mask = hn::Set(d, (1ULL << s.man_bits) - 1);
            for (std::size_t i = 0; i < end; i += lanes) {
                hn::Vec<decltype(d)> sign, exp, man, high;
                if (input.kind == FloatInput::FIELDS) {
                    load_float(
                        d,
                        static_cast<const APyFloatData*>(src) + i,
                        sign,
                        exp,
                        man,
                        high
                    );
                    // Raw constructors can supply fields outside the format.
                    if (!hn::AllTrue(
                            d, hn::And(hn::Le(exp, exp_mask), hn::Le(man, man_mask))
                        )) {
                        return i;
                    }
                } else {
                    const auto bits = load_words(
                        d,
                        static_cast<const unsigned char*>(src) + i * input.bytes,
                        input
                    );
                    if (input.kind == FloatInput::INTEGER) {
                        // Never route 64-bit integers through double: the low
                        // bits can decide rounding even for a short destination.
                        sign = input.is_signed ? hn::ShiftRight<63>(bits) : hn::Zero(d);
                        const auto mag
                            = hn::Add(hn::Xor(bits, hn::Sub(hn::Zero(d), sign)), sign);
                        const auto shift
                            = hn::Min(hn::LeadingZeroCount(mag), hn::Set(d, 63));
                        exp = hn::Sub(hn::Set(d, 63ULL + output.bias), shift);
                        convert_significand(
                            d,
                            hn::Shl(mag, shift),
                            sign,
                            exp,
                            man,
                            63,
                            output,
                            Q::RND_CONV
                        );
                    } else {
                        const auto upper = hn::ShiftRightSame(bits, s.man_bits);
                        sign = hn::And(
                            hn::ShiftRightSame(upper, s.exp_bits), hn::Set(d, 1)
                        );
                        exp = hn::And(upper, exp_mask);
                        man = hn::And(bits, man_mask);
                    }
                }
                if (input.kind == FloatInput::FIELDS
                    || input.kind == FloatInput::IEEE) {
                    convert_fields(d, sign, exp, man, input, output, mode);
                } else if (input.kind == FloatInput::BITS && !output.subnormals) {
                    man = hn::IfThenZeroElse(hn::Eq(exp, hn::Zero(d)), man);
                }
                if (stride == 1) {
                    store_float(d, dst + i, sign, exp, man);
                } else {
                    store_real_as_complex(d, dst + 2 * i, sign, exp, man);
                }
            }
            return end;
        }
#else
        (void)src;
        (void)dst;
        (void)n;
        (void)input;
        (void)output;
        (void)stride;
        (void)mode;
#endif
        return 0;
    }

    HWY_ATTR void float_to_double(
        const APyFloatData* src,
        double* dst,
        std::size_t n,
        const APyFloatSpec& spec,
        FloatToDouble scalar
    )
    {
        // Exponent-zero fields are already canonical in a flush-to-zero array.
        const bool binary64 = spec == APyFloatSpec { 11, 52, 1023, spec.subnormals };
        std::size_t i = 0;
#if HWY_TARGET != HWY_SCALAR && HWY_HAVE_INTEGER64 && HWY_HAVE_FLOAT64
        if constexpr (packed_layout) {
            constexpr hn::CappedTag<std::uint64_t, 8> d;
            const hn::RebindToFloat<decltype(d)> df;
            const auto lanes = hn::Lanes(d);
            const auto end = n - n % lanes;
            const auto zero = hn::Zero(d);
            const auto one = hn::Set(d, 1);
            const auto src_max = (1ULL << spec.exp_bits) - 1;
            const auto max_exp = hn::Set(d, src_max);
            const auto max_man = hn::Set(d, (1ULL << spec.man_bits) - 1);
            const auto delta = hn::Set(d, std::uint64_t(1023) - spec.bias);
            const int shift = 52 - spec.man_bits;
            // Even the smallest nonzero input becomes a normal double.
            const bool exact = shift >= 0
                && spec.bias <= 1023u - (spec.subnormals ? spec.man_bits : 0)
                && src_max - 1 <= 1023ULL + spec.bias;
            const auto inf = hn::Set(d, 0x7ff0000000000000ULL);
            const auto below_half
                = hn::Set(d, shift < 0 ? (1ULL << (-shift - 1)) - 1 : 0);
            for (; i < end; i += lanes) {
                hn::Vec<decltype(d)> sign, exp, man, high;
                load_float(d, src + i, sign, exp, man, high);
                // Raw constructors can supply fields wider than the format.
                auto fallback = hn::Or(hn::Gt(exp, max_exp), hn::Gt(man, max_man));
                auto magnitude = hn::Or(hn::ShiftLeft<52>(exp), man);
                if (exact && !binary64) {
                    const auto fraction = hn::ShiftLeftSame(man, shift);
                    magnitude
                        = hn::Or(hn::ShiftLeft<52>(hn::Add(exp, delta)), fraction);
                    const auto exp_zero = hn::Eq(exp, zero);
                    if (!spec.subnormals) {
                        magnitude = hn::IfThenZeroElse(exp_zero, magnitude);
                    } else if (!hn::AllFalse(d, exp_zero)) {
                        // Insert a hidden one at the minimum normal exponent
                        // and subtract it exactly. Neither operand nor any
                        // nonzero difference can be subnormal in binary64.
                        const auto base = hn::ShiftLeft<52>(hn::Add(delta, one));
                        const auto valid = hn::IfThenZeroElse(fallback, fraction);
                        const auto sub = hn::Sub(
                            hn::BitCast(df, hn::Or(base, valid)), hn::BitCast(df, base)
                        );
                        // Exact cancellation can produce -0 under round-down.
                        const auto bits
                            = hn::AndNot(hn::ShiftLeft<63>(one), hn::BitCast(d, sub));
                        magnitude = hn::IfThenElse(exp_zero, bits, magnitude);
                    }
                    magnitude = hn::IfThenElse(
                        hn::Eq(exp, max_exp), hn::Or(inf, man), magnitude
                    );
                } else if (!binary64) {
                    const auto biased = hn::Add(exp, delta);
                    // Source subnormals need normalization. For a binary64
                    // subnormal result, round once at its actual spacing.
                    const auto subnormal
                        = hn::And(hn::Eq(exp, zero), hn::Ne(man, zero));
                    const auto near_underflow = hn::Le(
                        hn::Add(biased, hn::Set(d, 52)), hn::Set(d, 52)
                    ); // -52 <= biased <= 0
                    fallback = hn::Or(fallback, hn::Or(subnormal, near_underflow));
                    auto fraction = man;
                    if (shift >= 0) {
                        fraction = hn::ShiftLeftSame(man, shift);
                    } else {
                        // Round to nearest, ties to even. Adding the fraction
                        // below carries directly into the exponent, even at overflow.
                        const auto odd = hn::And(hn::ShiftRightSame(man, -shift), one);
                        fraction = hn::ShiftRightSame(
                            hn::Add(man, hn::Add(below_half, odd)), -shift
                        );
                    }
                    magnitude = hn::Add(hn::ShiftLeft<52>(biased), fraction);
                    magnitude = hn::IfThenElse(
                        hn::Ge(biased, hn::Set(d, 2047)), inf, magnitude
                    );
                    // Negative rebased exponents wrap in the unsigned lane.
                    magnitude = hn::IfThenZeroElse(
                        hn::Or(
                            hn::Eq(exp, zero), hn::Gt(biased, hn::Set(d, 1ULL << 63))
                        ),
                        magnitude
                    );
                    // NaN payloads are integers, not left-aligned fractions.
                    const auto payload
                        = hn::IfThenElse(hn::Lt(man, hn::Set(d, 1ULL << 52)), man, one);
                    magnitude = hn::IfThenElse(
                        hn::Eq(exp, max_exp), hn::Or(inf, payload), magnitude
                    );
                }
                const auto bits = hn::Or(hn::ShiftLeft<63>(sign), magnitude);
                hn::StoreU(hn::BitCast(df, bits), df, dst + i);
                if (!hn::AllFalse(d, fallback)) {
                    // At most eight lanes. Repair only the affected components.
                    std::uint8_t mask[8];
                    hn::StoreMaskBits(d, fallback, mask);
                    for (std::size_t j = 0; j < lanes; ++j) {
                        if (mask[0] & (1u << j)) {
                            dst[i + j] = scalar(src[i + j], spec);
                        }
                    }
                }
            }
        }
#endif
        for (; i < n; ++i) {
            const auto& x = src[i];
            if (binary64 && x.exp < 2048 && x.man < (1ULL << 52)) {
                dst[i] = type_pun_uint64_t_to_double(
                    (std::uint64_t(x.sign) << 63) | (std::uint64_t(x.exp) << 52) | x.man
                );
            } else {
                dst[i] = scalar(x, spec);
            }
        }
    }

    HWY_ATTR void float_add_sub(
        const FloatAddSub& op,
        const APyFloatData* lhs,
        const APyFloatData* rhs,
        APyFloatData* dst,
        std::size_t n
    )
    {
        float_binary(op, lhs, rhs, dst, n);
    }

    HWY_ATTR void float_multiply(
        const FloatMultiply& op,
        const APyFloatData* lhs,
        const APyFloatData* rhs,
        APyFloatData* dst,
        std::size_t n
    )
    {
        float_binary(op, lhs, rhs, dst, n);
    }

    HWY_ATTR void complex_float_multiply(
        const ComplexFloatMultiply& op,
        const APyFloatData* lhs,
        const APyFloatData* rhs,
        APyFloatData* dst,
        std::size_t n
    )
    {
        float_binary(op, lhs, rhs, dst, n);
    }
} // namespace HWY_NAMESPACE
} // namespace simd
HWY_AFTER_NAMESPACE();

#if HWY_ONCE
namespace simd {
HWY_EXPORT(float_add_sub);
HWY_EXPORT(float_multiply);
HWY_EXPORT(complex_float_multiply);
HWY_EXPORT(float_to_double);
HWY_EXPORT(float_convert);

std::size_t vector_float_convert(
    const void* src,
    APyFloatData* dst,
    std::size_t size,
    FloatInput input,
    APyFloatSpec output,
    std::size_t stride,
    QuantizationMode mode
)
{
    return HWY_DYNAMIC_DISPATCH(float_convert)(
        src, dst, size, input, output, stride, mode
    );
}

void vector_float_to_double(
    const APyFloatData* src,
    double* dst,
    std::size_t size,
    const APyFloatSpec& spec,
    FloatToDouble scalar
)
{
    HWY_DYNAMIC_DISPATCH(float_to_double)(src, dst, size, spec, scalar);
}

void vector_complex_float_multiply(
    const ComplexFloatMultiply& op,
    const APyFloatData* lhs,
    const APyFloatData* rhs,
    APyFloatData* dst,
    std::size_t n
)
{
    HWY_DYNAMIC_DISPATCH(complex_float_multiply)(op, lhs, rhs, dst, n);
}

void vector_float_multiply(
    const FloatMultiply& op,
    const APyFloatData* lhs,
    const APyFloatData* rhs,
    APyFloatData* dst,
    std::size_t n
)
{
    HWY_DYNAMIC_DISPATCH(float_multiply)(op, lhs, rhs, dst, n);
}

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
