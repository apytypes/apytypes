// Numeric ndarray imports for real and interleaved complex fixed-point arrays.
#undef HWY_TARGET_INCLUDE
#define HWY_TARGET_INCLUDE "src/apyfixed_simd.cc"
#include <hwy/foreach_target.h>
#include <hwy/highway.h>

#include "apytypes_simd.h"
#include "simd_input-inl.h"

HWY_BEFORE_NAMESPACE();
namespace simd {
namespace HWY_NAMESPACE {
    namespace hn = hwy::HWY_NAMESPACE;

#if HWY_TARGET != HWY_SCALAR && HWY_HAVE_INTEGER64
    // Each component occupies one or two limbs, low limb first. A stride of
    // two inserts an imaginary zero after each real input.
    template <class D>
    HWY_INLINE void store_limbs(
        D out,
        apy_limb_t* dst,
        hn::Vec<D> low,
        hn::Vec<D> high,
        bool two_limbs,
        std::size_t stride
    )
    {
        const auto zero = hn::Zero(out);
        if (two_limbs && stride == 2) {
            hn::StoreInterleaved4(low, high, zero, zero, out, dst);
        } else if (two_limbs || stride == 2) {
            hn::StoreInterleaved2(low, two_limbs ? high : zero, out, dst);
        } else {
            hn::StoreU(low, out, dst);
        }
    }

    template <class D>
    HWY_INLINE void store_fixed(
        D d,
        apy_limb_t* dst,
        hn::Vec<D> lo,
        hn::Vec<D> hi,
        bool two_limbs,
        std::size_t stride
    )
    {
        using T = hn::TFromD<D>;
        if constexpr (sizeof(T) == sizeof(apy_limb_t)) {
            store_limbs(d, dst, lo, hi, two_limbs, stride);
        } else if constexpr (sizeof(T) > sizeof(apy_limb_t)) {
            // Split a 64-bit lane into two 32-bit limbs.
            const hn::Rebind<apy_limb_t, D> out;
            store_limbs(
                out,
                dst,
                hn::TruncateTo(out, lo),
                hn::TruncateTo(out, hn::ShiftRight<32>(lo)),
                two_limbs,
                stride
            );
        } else {
            // Sign-extend two halves of a 32-bit vector to native 64-bit limbs.
            const hn::RebindToSigned<D> ds;
            const hn::Half<decltype(ds)> half;
            const hn::Repartition<apy_limb_t, D> out;
            const hn::RebindToSigned<decltype(out)> wide;
            const auto v = hn::BitCast(ds, lo);
            const auto a
                = hn::BitCast(out, hn::PromoteTo(wide, hn::LowerHalf(half, v)));
            const auto b
                = hn::BitCast(out, hn::PromoteTo(wide, hn::UpperHalf(half, v)));
            store_limbs(out, dst, a, hn::Zero(out), false, stride);
            store_limbs(
                out, dst + stride * hn::Lanes(out), b, hn::Zero(out), false, stride
            );
        }
    }

    // Work on unsigned magnitudes. Compare before shifting so even overflow
    // beyond the high word is visible. The negative endpoint has one extra unit.
    template <bool Wide, class D>
    HWY_INLINE hn::Mask<D>
    exceeds_range(D d, hn::Vec<D> mag, hn::Vec<D> sign, hn::Vec<D> left, int bits)
    {
        const auto one = hn::Set(d, 1);
        const auto top = hn::Set(d, bits - 1);
        const auto last = hn::Set(d, 8 * sizeof(hn::TFromD<D>) - 1);
        const auto room = hn::Sub(hn::Max(top, left), left);
        const auto limit
            = hn::Add(hn::Sub(hn::Shl(one, hn::Min(room, last)), one), sign);
        auto overflow = hn::Gt(mag, hn::IfThenElseZero(hn::Le(left, top), limit));
        if constexpr (Wide) {
            overflow = hn::And(overflow, hn::Le(room, last));
        }
        return overflow;
    }

    template <bool Wide, bool IEEE, class D>
    HWY_NOINLINE std::size_t convert_fixed_blocks(
        D d,
        const unsigned char* src,
        apy_limb_t* dst,
        std::size_t n,
        FloatInput input,
        APyFixedSpec output,
        std::size_t stride,
        OverflowMode mode
    )
    {
        const auto lanes = hn::Lanes(d);
        const auto end = n - n % lanes;
        const auto zero = hn::Zero(d);
        const auto one = hn::Set(d, 1);
        using T = hn::TFromD<D>;
        constexpr int width = 8 * sizeof(T);
        const auto last = hn::Set(d, width - 1);
        const int bits = output.bits;
        const int top_bits = bits - (Wide ? 64 : 0);
        const auto mask = hn::Set(d, (T(1) << (top_bits - 1)) - 1);
        const bool two_limbs = bits > int(APY_LIMB_SIZE_BITS);
        const std::size_t step = stride * (two_limbs ? 2 : 1);
        const auto frac = std::int64_t(bits) - output.int_bits;
        const auto s = input.spec;
        const int m = s.man_bits;
        const auto exp_mask = hn::Set(d, (T(1) << s.exp_bits) - 1);
        const auto hidden = hn::Set(d, T(1) << m);
        const auto man_mask = hn::Sub(hidden, one);
        const auto delta = IEEE ? frac - s.bias - m : frac;
        const auto add = hn::Set(d, delta > 0 ? T(delta) : 0);
        const auto sub = hn::Set(d, delta < 0 ? T(-delta) : 0);

        for (std::size_t i = 0; i < end; i += lanes) {
            const auto raw = load_words(d, src + i * input.bytes, input);
            hn::Vec<D> mag, sign, left;
            if constexpr (IEEE) {
                const auto upper = hn::ShiftRightSame(raw, m);
                const auto exp = hn::And(upper, exp_mask);
                // Let the scalar loop report the first nonfinite or overflowing
                // component in source order, even within a mixed block.
                if (!hn::AllFalse(d, hn::Eq(exp, exp_mask))) {
                    return i;
                }
                sign = hn::ShiftRightSame(upper, s.exp_bits);
                const auto tiny = hn::Eq(exp, zero);
                mag = hn::Or(hn::And(raw, man_mask), hn::IfThenZeroElse(tiny, hidden));
                // Subnormals use exponent one without a hidden bit. Keep one
                // guard bit and round ties away from zero before applying sign.
                const auto biased = hn::Add(hn::IfThenElse(tiny, one, exp), add);
                const auto pivot = hn::Max(biased, sub);
                left = hn::Sub(pivot, sub);
                const auto right = hn::Min(hn::Sub(pivot, biased), last);
                const auto twice = hn::Shr(hn::ShiftLeft<1>(mag), right);
                mag = hn::ShiftRight<1>(hn::Add(twice, one));
            } else {
                sign = input.is_signed ? hn::ShiftRight<width - 1>(raw) : zero;
                mag = hn::Add(hn::Xor(raw, hn::Sub(zero, sign)), sign);
                left = add;
                if (frac < 0) {
                    if (frac < -width) {
                        mag = zero;
                    } else {
                        // Do not add a rounding bias to a full-width uint64.
                        const auto twice = hn::ShiftRightSame(mag, int(-frac - 1));
                        mag = hn::Add(hn::ShiftRight<1>(twice), hn::And(twice, one));
                    }
                }
            }

            // Sign-extend a negative word into the high limb, except when
            // rounding has already produced zero. Never shift by a lane width.
            auto negative = hn::Sub(zero, sign);
            const auto word = hn::Sub(hn::Xor(mag, negative), negative);
            const auto offset = hn::And(left, last);
            const auto shifted = hn::Shl(word, offset);
            auto lo = hn::IfThenElseZero(hn::Le(left, last), shifted);
            auto hi = zero;
            if (Wide || mode == OverflowMode::NUMERIC_STD) {
                negative = hn::IfThenZeroElse(hn::Eq(mag, zero), negative);
            }
            if constexpr (Wide) {
                const auto carry
                    = hn::ShiftRight<1>(hn::Shr(word, hn::Sub(last, offset)));
                hi = hn::IfThenElse(
                    hn::Le(left, last),
                    hn::Or(hn::Shl(negative, offset), carry),
                    shifted
                );
                hi = hn::IfThenElseZero(hn::Lt(left, hn::Set(d, 128)), hi);
            }

            auto& top = Wide ? hi : lo;
            if (mode == OverflowMode::NUMERIC_STD) {
                top = hn::Or(hn::And(mask, top), hn::AndNot(mask, negative));
            } else {
                // Subtract the sign bit instead of emulating a signed 64-bit shift.
                top = hn::Sub(hn::And(top, mask), hn::And(top, hn::Add(mask, one)));
                if (mode != OverflowMode::WRAP) {
                    const auto overflow = exceeds_range<Wide>(d, mag, sign, left, bits);
                    if (mode == OverflowMode::ERROR) {
                        if (!hn::AllFalse(d, overflow)) {
                            return i;
                        }
                    } else {
                        top = hn::IfThenElse(overflow, hn::Xor(mask, negative), top);
                        if constexpr (Wide) {
                            lo = hn::IfThenElse(overflow, hn::Not(negative), lo);
                        }
                    }
                }
            }
            store_fixed(d, dst + i * step, lo, hi, two_limbs, stride);
        }
        return end;
    }
#endif

    HWY_ATTR std::size_t fixed_convert(
        const void* src,
        apy_limb_t* dst,
        std::size_t n,
        FloatInput input,
        APyFixedSpec output,
        std::size_t stride,
        OverflowMode mode
    )
    {
#if HWY_TARGET != HWY_SCALAR && HWY_HAVE_INTEGER64
        const auto* bytes = static_cast<const unsigned char*>(src);
        auto convert = [&](auto d, auto wide) {
            if (input.kind == FloatInput::IEEE) {
                return convert_fixed_blocks<decltype(wide)::value, true>(
                    d, bytes, dst, n, input, output, stride, mode
                );
            }
            return convert_fixed_blocks<decltype(wide)::value, false>(
                d, bytes, dst, n, input, output, stride, mode
            );
        };
        if (input.bytes <= 4 && output.bits <= 32) {
            return convert(hn::CappedTag<std::uint32_t, 16>(), std::false_type {});
        }
#if HWY_TARGET == HWY_SSE2 || HWY_TARGET == HWY_SSSE3 || HWY_TARGET == HWY_SSE4
        // Emulating variable shifts in two 64-bit lanes costs more than the
        // scalar wrapping conversion. Checked and integer imports still win.
        if (input.kind == FloatInput::IEEE && mode == OverflowMode::WRAP) {
            return 0;
        }
#endif
        const hn::CappedTag<std::uint64_t, 8> d;
        if (output.bits <= 64) {
            return convert(d, std::false_type {});
        }
#if COMPILER_LIMB_SIZE == 64
        return convert(d, std::true_type {});
#endif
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
} // namespace HWY_NAMESPACE
} // namespace simd
HWY_AFTER_NAMESPACE();

#if HWY_ONCE
namespace simd {
HWY_EXPORT(fixed_convert);

std::size_t vector_fixed_convert(
    const void* src,
    apy_limb_t* dst,
    std::size_t size,
    FloatInput input,
    APyFixedSpec output,
    std::size_t stride,
    OverflowMode mode
)
{
    return HWY_DYNAMIC_DISPATCH(fixed_convert)(
        src, dst, size, input, output, stride, mode
    );
}
} // namespace simd
#endif
