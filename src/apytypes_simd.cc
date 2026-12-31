// Generates code for every target that this compiler can support.
#undef HWY_TARGET_INCLUDE
#define HWY_TARGET_INCLUDE "src/apytypes_simd.cc" // this file
#include <hwy/foreach_target.h>                   // must come before highway.h
#include <hwy/highway.h>

#include <fmt/format.h>
#include <string>
#include <vector>

#include "apybuffer.h"
#include "apytypes_util.h"

namespace simd {
namespace HWY_NAMESPACE { // required: unique per target

    // Can skip hn:: prefixes if already inside hwy::HWY_NAMESPACE.
    namespace hn = hwy::HWY_NAMESPACE;

    HWY_ATTR void _hwy_vector_shift_add(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        const apy_limb_t* HWY_RESTRICT src2,
        unsigned src1_shift_amount,
        unsigned src2_shift_amount,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1
                = hn::ShiftLeftSame(hn::LoadU(d, src1 + i), src1_shift_amount);
            const auto v2
                = hn::ShiftLeftSame(hn::LoadU(d, src2 + i), src2_shift_amount);
            const auto res = hn::Add(v1, v2);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = (src1[i] << src1_shift_amount) + (src2[i] << src2_shift_amount);
        }
    }

    HWY_ATTR void _hwy_vector_shift_add_const(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        apy_limb_t constant,
        unsigned src1_shift_amount,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        const auto c1 = hn::Set(d, constant);
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1
                = hn::ShiftLeftSame(hn::LoadU(d, src1 + i), src1_shift_amount);
            const auto res = hn::Add(v1, c1);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = (src1[i] << src1_shift_amount) + constant;
        }
    }

    HWY_ATTR void _hwy_vector_shift_add_const_even_odd(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        apy_limb_t even_constant,
        apy_limb_t odd_constant,
        unsigned src1_shift_amount,
        unsigned src2_shift_amount,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const std::size_t size_simd = size - size % lanes;

        auto shifted_even_constant = even_constant << src2_shift_amount;
        auto shifted_odd_constant = odd_constant << src2_shift_amount;
        const auto even = (hn::Set(d, shifted_even_constant));
        const auto odd = (hn::Set(d, shifted_odd_constant));
        const auto constants_even_start = hn::OddEven(odd, even);
        std::size_t i = 0;
        if ((lanes & 1U) == 0U) {
            for (; i < size_simd; i += lanes) {
                const auto v1
                    = hn::ShiftLeftSame(hn::LoadU(d, src1 + i), src1_shift_amount);
                const auto res = hn::Add(v1, constants_even_start);
                hn::StoreU(res, d, dst + i);
            }
            for (; i < size; i += 2) {
                dst[i] = (src1[i] << src1_shift_amount) + shifted_even_constant;
                dst[i + 1] = (src1[i + 1] << src1_shift_amount) + shifted_odd_constant;
            }
        } else {
            const auto constants_odd_start = hn::OddEven(even, odd);
            for (; i < size_simd; i += lanes) {
                const auto constants
                    = (i & 1) ? constants_odd_start : constants_even_start;
                const auto v1
                    = hn::ShiftLeftSame(hn::LoadU(d, src1 + i), src1_shift_amount);
                const auto res = hn::Add(v1, constants);
                hn::StoreU(res, d, dst + i);
            }
            for (; i < size; i++) {
                dst[i] = (src1[i] << src1_shift_amount)
                    + (((i & 1) ? shifted_odd_constant : shifted_even_constant));
            }
        }
    }

    HWY_ATTR void _hwy_vector_shift_sub_const_even_odd(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        apy_limb_t even_constant,
        apy_limb_t odd_constant,
        unsigned src1_shift_amount,
        unsigned src2_shift_amount,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const std::size_t size_simd = size - size % lanes;

        auto shifted_even_constant = even_constant << src2_shift_amount;
        auto shifted_odd_constant = odd_constant << src2_shift_amount;
        const auto even = hn::Set(d, shifted_even_constant);
        const auto odd = hn::Set(d, shifted_odd_constant);
        const auto constants_even_start = hn::OddEven(odd, even);
        std::size_t i = 0;
        if ((lanes & 1U) == 0U) {
            for (; i < size_simd; i += lanes) {
                const auto v1
                    = hn::ShiftLeftSame(hn::LoadU(d, src1 + i), src1_shift_amount);
                const auto res = hn::Sub(v1, constants_even_start);
                hn::StoreU(res, d, dst + i);
            }
            for (; i < size; i += 2) {
                dst[i] = (src1[i] << src1_shift_amount) - shifted_even_constant;
                dst[i + 1] = (src1[i + 1] << src1_shift_amount) - shifted_odd_constant;
            }
        } else {
            const auto constants_odd_start = hn::OddEven(even, odd);
            for (; i < size_simd; i += lanes) {
                const auto constants
                    = (i & 1) ? constants_odd_start : constants_even_start;
                const auto v1
                    = hn::ShiftLeftSame(hn::LoadU(d, src1 + i), src1_shift_amount);
                const auto res = hn::Sub(v1, constants);
                hn::StoreU(res, d, dst + i);
            }
            for (; i < size; i++) {
                dst[i] = (src1[i] << src1_shift_amount)
                    - (((i & 1) ? shifted_odd_constant : shifted_even_constant));
            }
        }
    }

    HWY_ATTR void _hwy_vector_shift_sub(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        const apy_limb_t* HWY_RESTRICT src2,
        unsigned src1_shift_amount,
        unsigned src2_shift_amount,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1
                = hn::ShiftLeftSame(hn::LoadU(d, src1 + i), src1_shift_amount);
            const auto v2
                = hn::ShiftLeftSame(hn::LoadU(d, src2 + i), src2_shift_amount);
            const auto res = hn::Sub(v1, v2);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = (src1[i] << src1_shift_amount) - (src2[i] << src2_shift_amount);
        }
    }

    HWY_ATTR void _hwy_vector_shift_sub_const(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        apy_limb_t constant,
        unsigned src1_shift_amount,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        const auto c1 = hn::Set(d, constant);
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1
                = hn::ShiftLeftSame(hn::LoadU(d, src1 + i), src1_shift_amount);
            const auto res = hn::Sub(v1, c1);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = (src1[i] << src1_shift_amount) - constant;
        }
    }

    HWY_ATTR void _hwy_vector_neg(
        apy_limb_signed_t* HWY_RESTRICT dst,
        const apy_limb_signed_t* HWY_RESTRICT src,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto res = hn::Neg(hn::LoadU(d, src + i));
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = -apy_limb_signed_t(src[i]);
        }
    }

    HWY_ATTR void _hwy_vector_conj(
        apy_limb_signed_t* HWY_RESTRICT dst,
        const apy_limb_signed_t* HWY_RESTRICT src,
        const std::size_t size
    )
    {
        // HWY_SCALAR has no odd lane. Use the scalar tail for all complex pairs.
        std::size_t i = 0;
#if HWY_TARGET != HWY_SCALAR
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        for (; i < size_simd; i += hn::Lanes(d)) {
            auto a = hn::LoadU(d, src + i);
            const auto res = hn::OddEven(hn::Neg(a), a);
            hn::StoreU(res, d, dst + i);
        }
#endif
        for (; i < size; i += 2) {
            dst[i] = src[i];
            dst[i + 1] = -src[i + 1];
        }
    }

    HWY_ATTR void _hwy_vector_not(
        apy_limb_signed_t* HWY_RESTRICT dst,
        const apy_limb_signed_t* HWY_RESTRICT src,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto res = hn::Not(hn::LoadU(d, src + i));
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = ~apy_limb_signed_t(src[i]);
        }
    }

    HWY_ATTR void _hwy_vector_abs(
        apy_limb_signed_t* HWY_RESTRICT dst,
        const apy_limb_signed_t* HWY_RESTRICT src,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto res = hn::Abs(hn::LoadU(d, src + i));
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = std::abs(apy_limb_signed_t(src[i]));
        }
    }

    HWY_ATTR void _hwy_vector_shift_div_signed(
        apy_limb_signed_t* HWY_RESTRICT dst,
        const apy_limb_signed_t* HWY_RESTRICT src1,
        const apy_limb_signed_t* HWY_RESTRICT src2,
        unsigned src1_shift_amount,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1
                = hn::ShiftLeftSame(hn::LoadU(d, src1 + i), src1_shift_amount);
            const auto v2 = hn::LoadU(d, src2 + i);
            const auto res = hn::Div(v1, v2);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = apy_limb_signed_t(src1[i] << src1_shift_amount)
                / apy_limb_signed_t(src2[i]);
        }
    }

    HWY_ATTR void _hwy_vector_shift_div_const_signed(
        apy_limb_signed_t* HWY_RESTRICT dst,
        const apy_limb_signed_t* HWY_RESTRICT src1,
        apy_limb_t constant,
        unsigned src1_shift_amount,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        const auto c1 = hn::Set(d, constant);
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1
                = hn::ShiftLeftSame(hn::LoadU(d, src1 + i), src1_shift_amount);
            const auto res = hn::Div(v1, c1);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = apy_limb_signed_t(src1[i] << src1_shift_amount)
                / apy_limb_signed_t(constant);
        }
    }

    // AVX2 has a signed 32x32 -> 64 lane multiply, but no 64x64 lane multiply.
    // The low half of each sign-extended limb is an exact operand in this case.
    template <class D, class V>
    HWY_ATTR HWY_INLINE V mul_limb(D d, V a, V b, [[maybe_unused]] int operand_bits)
    {
#if HWY_TARGET == HWY_AVX2 && COMPILER_LIMB_SIZE == 64
        if (operand_bits <= 32) {
            const hn::Repartition<std::int32_t, D> d32;
            return hn::BitCast(
                d, hn::MulEven(hn::BitCast(d32, a), hn::BitCast(d32, b))
            );
        }
#else
        (void)d;
#endif
        return hn::Mul(a, b);
    }

#if HWY_TARGET != HWY_SCALAR
    template <class D, class V>
    HWY_ATTR HWY_INLINE V mul_complex_limb(D d, V a, V b, int operand_bits)
    {
        // Each pair holds [real, imag]. Form [ac, ad] and [bd, bc] with two
        // vector multiplies instead of duplicating all four scalar products.
        const auto direct = mul_limb(d, hn::DupEven(a), b, operand_bits);
        const auto cross = mul_limb(d, hn::DupOdd(a), hn::Reverse2(d, b), operand_bits);
        return hn::OddEven(hn::Add(direct, cross), hn::Sub(direct, cross));
    }
#endif

    HWY_ATTR void _hwy_vector_mul(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        const apy_limb_t* HWY_RESTRICT src2,
        const std::size_t size,
        int operand_bits
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1 = hn::LoadU(d, src1 + i);
            const auto v2 = hn::LoadU(d, src2 + i);
            const auto res = mul_limb(d, v1, v2, operand_bits);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = src1[i] * src2[i];
        }
    }

    HWY_ATTR void _hwy_vector_mul_complex(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        const apy_limb_t* HWY_RESTRICT src2,
        const std::size_t size,
        [[maybe_unused]] int operand_bits
    )
    {
        const auto* signed_src1 = reinterpret_cast<const apy_limb_signed_t*>(src1);
        const auto* signed_src2 = reinterpret_cast<const apy_limb_signed_t*>(src2);
        auto* signed_dst = reinterpret_cast<apy_limb_signed_t*>(dst);
        std::size_t i = 0;
#if HWY_TARGET != HWY_SCALAR
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const std::size_t size_simd = size - size % lanes;

        for (; i < size_simd; i += lanes) {
            const auto v1 = hn::LoadU(d, signed_src1 + i);
            const auto v2 = hn::LoadU(d, signed_src2 + i);
            const auto res = mul_complex_limb(d, v1, v2, operand_bits);
            hn::StoreU(res, d, signed_dst + i);
        }
#endif
        for (; i < size; i += 2) {
            const auto real = signed_src1[i] * signed_src2[i]
                - signed_src1[i + 1] * signed_src2[i + 1];
            const auto imag = signed_src1[i] * signed_src2[i + 1]
                + signed_src1[i + 1] * signed_src2[i];
            signed_dst[i] = real;
            signed_dst[i + 1] = imag;
        }
    }

    HWY_ATTR void _hwy_vector_mul_complex_const(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src,
        apy_limb_t real_constant,
        apy_limb_t imag_constant,
        const std::size_t size,
        [[maybe_unused]] int operand_bits
    )
    {
        const auto* signed_src = reinterpret_cast<const apy_limb_signed_t*>(src);
        auto* signed_dst = reinterpret_cast<apy_limb_signed_t*>(dst);
        std::size_t i = 0;
#if HWY_TARGET != HWY_SCALAR
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const std::size_t size_simd = size - size % lanes;
        const auto constants = hn::OddEven(
            hn::Set(d, apy_limb_signed_t(imag_constant)),
            hn::Set(d, apy_limb_signed_t(real_constant))
        );

        for (; i < size_simd; i += lanes) {
            const auto v = hn::LoadU(d, signed_src + i);
            const auto res = mul_complex_limb(d, v, constants, operand_bits);
            hn::StoreU(res, d, signed_dst + i);
        }
#endif
        for (; i < size; i += 2) {
            const auto real = signed_src[i] * apy_limb_signed_t(real_constant)
                - signed_src[i + 1] * apy_limb_signed_t(imag_constant);
            const auto imag = signed_src[i] * apy_limb_signed_t(imag_constant)
                + signed_src[i + 1] * apy_limb_signed_t(real_constant);
            signed_dst[i] = real;
            signed_dst[i + 1] = imag;
        }
    }

    HWY_ATTR void _hwy_vector_mul_complex_real(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src,
        const apy_limb_t* HWY_RESTRICT real_src,
        const std::size_t size,
        [[maybe_unused]] int operand_bits
    )
    {
        const auto* signed_src = reinterpret_cast<const apy_limb_signed_t*>(src);
        const auto* signed_real_src
            = reinterpret_cast<const apy_limb_signed_t*>(real_src);
        auto* signed_dst = reinterpret_cast<apy_limb_signed_t*>(dst);
        std::size_t i = 0;
#if HWY_TARGET != HWY_SCALAR
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const std::size_t n_complex = size / 2;
        const std::size_t size_simd
            = n_complex < lanes ? 0 : 2 * (n_complex - lanes + 1);

        for (; i < size_simd; i += lanes) {
            const auto values = hn::LoadU(d, signed_src + i);
            const auto real_values = hn::LoadU(d, signed_real_src + i / 2);
            const auto duplicated_real_values
                = hn::InterleaveWholeLower(d, real_values, real_values);
            const auto res = mul_limb(d, values, duplicated_real_values, operand_bits);
            hn::StoreU(res, d, signed_dst + i);
        }
#endif
        for (; i < size; i += 2) {
            const auto real = signed_real_src[i / 2];
            signed_dst[i] = signed_src[i] * real;
            signed_dst[i + 1] = signed_src[i + 1] * real;
        }
    }

#if HWY_TARGET == HWY_AVX2 && HWY_NATIVE_FMA && COMPILER_LIMB_SIZE == 64
    // AVX2 emulates packed int64 division. Use binary64 when the unscaled
    // conjugate products and squared norm are exactly representable.
    template <class LoadNumerator, class LoadDenominator>
    HWY_ATTR std::size_t divide_complex_binary64(
        apy_limb_signed_t* dst,
        unsigned numerator_bits,
        unsigned denominator_bits,
        std::size_t size,
        LoadNumerator load_numerator,
        LoadDenominator load_denominator
    )
    {
        if (numerator_bits + denominator_bits > 52 || denominator_bits > 27) {
            return 0; // Use the full-width integer kernel.
        }
        constexpr hn::ScalableTag<apy_limb_signed_t> d;
        const hn::RebindToFloat<decltype(d)> df;
        const auto scale = hn::Set(df, double(std::uint64_t(1) << denominator_bits));

        // AVX2 lacks packed int64 <-> double conversions. Adding signed integers
        // to the bit pattern of this bias is exact for magnitudes <= 2^51.
        const auto bias = hn::Set(df, 0x1.8p52);
        const auto bias_bits = hn::BitCast(d, bias);
        const auto as_double = [&](auto v) HWY_ATTR {
            return hn::Sub(hn::BitCast(df, hn::Add(v, bias_bits)), bias);
        };

        std::size_t i = 0;
        const auto size_simd = size - size % hn::Lanes(d);
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto num = as_double(load_numerator(d, i));
            const auto den = as_double(load_denominator(d, i));
            const auto squares = hn::Mul(den, den);
            const auto norm = hn::Add(squares, hn::Reverse2(df, squares));
            const auto product = hn::Mul(hn::MulComplexConj(num, den), scale);
            const auto magnitude = hn::Abs(product);
            const auto q = hn::Trunc(hn::Div(magnitude, norm));

            // |c| + |d| <= c*c + d*d for integer divisor components, so
            // |quotient| <= 2^(numerator_bits + denominator_bits - 1) <= 2^51.
            // Division can round up to the next integer. The fused residual
            // detects that overshoot even when q * norm alone would round.
            const auto remainder = hn::NegMulAdd(q, norm, magnitude);
            const auto overshoot = hn::Lt(remainder, hn::Zero(df));
            const auto corrected
                = hn::Sub(q, hn::IfThenElseZero(overshoot, hn::Set(df, 1.0)));
            const auto result = hn::CopySign(corrected, product);
            hn::StoreU(
                hn::Sub(hn::BitCast(d, hn::Add(result, bias)), bias_bits), d, dst + i
            );
        }
        return i;
    }
#endif

    HWY_ATTR void _hwy_vector_shift_div_complex_const(
        apy_limb_signed_t* HWY_RESTRICT dst,
        const apy_limb_signed_t* HWY_RESTRICT src,
        apy_limb_signed_t real_constant,
        apy_limb_signed_t imag_constant,
        [[maybe_unused]] unsigned numerator_bits,
        unsigned src_shift_amount,
        const std::size_t size
    )
    {
        const apy_limb_signed_t denominator
            = real_constant * real_constant + imag_constant * imag_constant;
        std::size_t i = 0;
#if HWY_TARGET != HWY_SCALAR
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const auto constants
            = hn::OddEven(hn::Set(d, imag_constant), hn::Set(d, real_constant));
        const auto denominator_vector = hn::Set(d, denominator);
        const std::size_t size_simd = size - size % lanes;

#if HWY_TARGET == HWY_AVX2 && HWY_NATIVE_FMA && COMPILER_LIMB_SIZE == 64
        i = divide_complex_binary64(
            dst,
            numerator_bits,
            src_shift_amount,
            size,
            [src](auto tag, std::size_t j) HWY_ATTR { return hn::LoadU(tag, src + j); },
            [&](auto, std::size_t) HWY_ATTR { return constants; }
        );
#endif
        for (; i < size_simd; i += lanes) {
            const auto values = hn::LoadU(d, src + i);
            const auto product = hn::MulComplexConj(values, constants);
            const auto shifted = hn::ShiftLeftSame(product, src_shift_amount);
            hn::StoreU(hn::Div(shifted, denominator_vector), d, dst + i);
        }
#endif
        for (; i < size; i += 2) {
            const auto numerator_real
                = src[i] * real_constant + src[i + 1] * imag_constant;
            const auto numerator_imag
                = src[i + 1] * real_constant - src[i] * imag_constant;
            dst[i] = (numerator_real << src_shift_amount) / denominator;
            dst[i + 1] = (numerator_imag << src_shift_amount) / denominator;
        }
    }

    HWY_ATTR void _hwy_vector_shift_div_complex(
        apy_limb_signed_t* HWY_RESTRICT dst,
        const apy_limb_signed_t* HWY_RESTRICT src1,
        const apy_limb_signed_t* HWY_RESTRICT src2,
        [[maybe_unused]] unsigned numerator_bits,
        unsigned src_shift_amount,
        const std::size_t size
    )
    {
        std::size_t i = 0;
#if HWY_TARGET != HWY_SCALAR
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const std::size_t size_simd = size - size % lanes;

#if HWY_TARGET == HWY_AVX2 && HWY_NATIVE_FMA && COMPILER_LIMB_SIZE == 64
        i = divide_complex_binary64(
            dst,
            numerator_bits,
            src_shift_amount,
            size,
            [src1](auto tag, std::size_t j)
                HWY_ATTR { return hn::LoadU(tag, src1 + j); },
            [src2](auto tag, std::size_t j)
                HWY_ATTR { return hn::LoadU(tag, src2 + j); }
        );
#endif
        for (; i < size_simd; i += lanes) {
            const auto numerator = hn::LoadU(d, src1 + i);
            const auto denominator = hn::LoadU(d, src2 + i);
            const auto denominator_real = hn::DupEven(denominator);
            const auto denominator_imag = hn::DupOdd(denominator);
            const auto product = hn::MulComplexConj(numerator, denominator);
            const auto norm = hn::Add(
                hn::Mul(denominator_real, denominator_real),
                hn::Mul(denominator_imag, denominator_imag)
            );
            const auto shifted_product = hn::ShiftLeftSame(product, src_shift_amount);
            hn::StoreU(hn::Div(shifted_product, norm), d, dst + i);
        }
#endif
        for (; i < size; i += 2) {
            const auto denominator = src2[i] * src2[i] + src2[i + 1] * src2[i + 1];
            const auto real = src1[i] * src2[i] + src1[i + 1] * src2[i + 1];
            const auto imag = src1[i + 1] * src2[i] - src1[i] * src2[i + 1];
            dst[i] = (real << src_shift_amount) / denominator;
            dst[i + 1] = (imag << src_shift_amount) / denominator;
        }
    }

    HWY_ATTR void _hwy_vector_shift_rdiv_complex(
        apy_limb_signed_t real_constant,
        apy_limb_signed_t imag_constant,
        const apy_limb_signed_t* HWY_RESTRICT src,
        apy_limb_signed_t* HWY_RESTRICT dst,
        [[maybe_unused]] unsigned numerator_bits,
        unsigned src_shift_amount,
        const std::size_t size
    )
    {
        std::size_t i = 0;
#if HWY_TARGET != HWY_SCALAR
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const auto numerator
            = hn::OddEven(hn::Set(d, imag_constant), hn::Set(d, real_constant));
        const std::size_t size_simd = size - size % lanes;

#if HWY_TARGET == HWY_AVX2 && HWY_NATIVE_FMA && COMPILER_LIMB_SIZE == 64
        i = divide_complex_binary64(
            dst,
            numerator_bits,
            src_shift_amount,
            size,
            [&](auto, std::size_t) HWY_ATTR { return numerator; },
            [src](auto tag, std::size_t j) HWY_ATTR { return hn::LoadU(tag, src + j); }
        );
#endif
        for (; i < size_simd; i += lanes) {
            const auto denominator = hn::LoadU(d, src + i);
            const auto denominator_real = hn::DupEven(denominator);
            const auto denominator_imag = hn::DupOdd(denominator);
            const auto norm = hn::Add(
                hn::Mul(denominator_real, denominator_real),
                hn::Mul(denominator_imag, denominator_imag)
            );
            const auto product = hn::MulComplexConj(numerator, denominator);
            const auto shifted_product = hn::ShiftLeftSame(product, src_shift_amount);
            hn::StoreU(hn::Div(shifted_product, norm), d, dst + i);
        }
#endif
        for (; i < size; i += 2) {
            const auto norm = src[i] * src[i] + src[i + 1] * src[i + 1];
            const auto numerator_real
                = real_constant * src[i] + imag_constant * src[i + 1];
            const auto numerator_imag
                = imag_constant * src[i] - real_constant * src[i + 1];
            dst[i] = (numerator_real << src_shift_amount) / norm;
            dst[i + 1] = (numerator_imag << src_shift_amount) / norm;
        }
    }

    HWY_ATTR void _hwy_vector_mul_const(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        const apy_limb_t constant,
        const std::size_t size,
        int operand_bits
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        const auto c1 = hn::Set(d, constant);
        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1 = hn::LoadU(d, src1 + i);
            const auto res = mul_limb(d, v1, c1, operand_bits);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = src1[i] * constant;
        }
    }

    HWY_ATTR void _hwy_vector_add(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        const apy_limb_t* HWY_RESTRICT src2,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1 = hn::LoadU(d, src1 + i);
            const auto v2 = hn::LoadU(d, src2 + i);
            const auto res = hn::Add(v1, v2);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = src1[i] + src2[i];
        }
    }

    HWY_ATTR void _hwy_vector_sub(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        const apy_limb_t* HWY_RESTRICT src2,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1 = hn::LoadU(d, src1 + i);
            const auto v2 = hn::LoadU(d, src2 + i);
            const auto res = hn::Sub(v1, v2);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = src1[i] - src2[i];
        }
    }

    HWY_ATTR void _hwy_vector_add_const(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        apy_limb_t constant,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        const auto c1 = hn::Set(d, constant);
        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1 = hn::LoadU(d, src1 + i);
            const auto res = hn::Add(v1, c1);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = src1[i] + constant;
        }
    }

    HWY_ATTR void _hwy_vector_add_const_even_odd(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        apy_limb_t even_constant,
        apy_limb_t odd_constant,
        const std::size_t size
    )
    {
        APY_ASSERT(
            (size & 1U) == 0U && "size must be even for vector_add_const_even_odd"
        );
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const std::size_t size_simd = size - size % lanes;

        const auto even = hn::Set(d, even_constant);
        const auto odd = hn::Set(d, odd_constant);
        const auto constants_even_start = hn::OddEven(odd, even);
        std::size_t i = 0;
        if ((lanes & 1U) == 0U) {
            for (; i < size_simd; i += lanes) {
                const auto v1 = hn::LoadU(d, src1 + i);
                const auto res = hn::Add(v1, constants_even_start);
                hn::StoreU(res, d, dst + i);
            }
            for (; i < size; i += 2) {
                dst[i] = src1[i] + even_constant;
                dst[i + 1] = src1[i + 1] + odd_constant;
            }
        } else {
            const auto constants_odd_start = hn::OddEven(even, odd);
            for (; i < size_simd; i += lanes) {
                const auto constants
                    = (i & 1) ? constants_odd_start : constants_even_start;
                const auto v1 = hn::LoadU(d, src1 + i);
                const auto res = hn::Add(v1, constants);
                hn::StoreU(res, d, dst + i);
            }
            for (; i < size; i++) {
                dst[i] = src1[i] + ((i & 1) ? odd_constant : even_constant);
            }
        }
    }

    HWY_ATTR void _hwy_vector_sub_const(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        apy_limb_t constant,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        const auto c1 = hn::Set(d, constant);
        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1 = hn::LoadU(d, src1 + i);
            const auto res = hn::Sub(v1, c1);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = src1[i] - constant;
        }
    }

    HWY_ATTR void _hwy_vector_rsub_const(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        apy_limb_t constant,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        const auto c1 = hn::Set(d, constant);
        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1 = hn::LoadU(d, src1 + i);
            const auto res = hn::Sub(c1, v1);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = constant - src1[i];
        }
    }

    HWY_ATTR void _hwy_vector_rdiv_const_signed(
        apy_limb_signed_t* HWY_RESTRICT dst,
        const apy_limb_signed_t* HWY_RESTRICT src1,
        apy_limb_signed_t constant,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_signed_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        const auto c1 = hn::Set(d, constant);
        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1 = hn::LoadU(d, src1 + i);
            const auto res = hn::Div(c1, v1);
            hn::StoreU(res, d, dst + i);
        }
        for (; i < size; i++) {
            dst[i] = constant / src1[i];
        }
    }

    HWY_ATTR apy_limb_t _hwy_vector_multiply_accumulate(
        const apy_limb_t* HWY_RESTRICT src1,
        const apy_limb_t* HWY_RESTRICT src2,
        const std::size_t size
    )
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        auto simd_sum = hn::Zero(d);
        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v1 = hn::LoadU(d, src1 + i);
            const auto v2 = hn::LoadU(d, src2 + i);
            simd_sum = hn::MulAdd(v1, v2, simd_sum);
        }

        apy_limb_t sum = hn::ReduceSum(d, simd_sum);
        for (; i < size; i++) {
            sum += apy_limb_signed_t(src1[i]) * apy_limb_signed_t(src2[i]);
        }
        return sum;
    }

    HWY_ATTR void _hwy_vector_sub_const_even_odd(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        apy_limb_t even_constant,
        apy_limb_t odd_constant,
        const std::size_t size
    )
    {
        // APY_ASSERT(
        //     (size & 1U) == 0U && "size must be even for vector_sub_const_even_odd"
        // );
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const std::size_t size_simd = size - size % lanes;

        const auto even = hn::Set(d, even_constant);
        const auto odd = hn::Set(d, odd_constant);
        const auto constants_even_start = hn::OddEven(odd, even);
        std::size_t i = 0;
        if ((lanes & 1U) == 0U) {
            for (; i < size_simd; i += lanes) {
                const auto v1 = hn::LoadU(d, src1 + i);
                const auto res = hn::Sub(v1, constants_even_start);
                hn::StoreU(res, d, dst + i);
            }
            for (; i < size; i += 2) {
                dst[i] = src1[i] - even_constant;
                dst[i + 1] = src1[i + 1] - odd_constant;
            }
        } else {
            const auto constants_odd_start = hn::OddEven(even, odd);
            for (; i < size_simd; i += lanes) {
                const auto constants
                    = (i & 1) ? constants_odd_start : constants_even_start;
                const auto v1 = hn::LoadU(d, src1 + i);
                const auto res = hn::Sub(v1, constants);
                hn::StoreU(res, d, dst + i);
            }
            for (; i < size; i++) {
                dst[i] = src1[i] - ((i & 1) ? odd_constant : even_constant);
            }
        }
    }

    HWY_ATTR bool
    _hwy_vector_any_zero(const apy_limb_t* HWY_RESTRICT src, const std::size_t size)
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t size_simd = size - size % hn::Lanes(d);

        const auto zeros = hn::Zero(d);
        const auto ones = hn::Set(d, apy_limb_t(1));
        std::size_t i = 0;
        for (; i < size_simd; i += hn::Lanes(d)) {
            const auto v = hn::LoadU(d, src + i);
            const auto is_zero_mask = hn::Eq(v, zeros);
            const auto flagged = hn::IfThenElseZero(is_zero_mask, ones);
            if (hn::ReduceSum(d, flagged) != 0) {
                return true;
            }
        }

        for (; i < size; i++) {
            if (src[i] == 0) {
                return true;
            }
        }
        return false;
    }

    HWY_ATTR bool _hwy_vector_any_zero_pairwise(
        const apy_limb_t* HWY_RESTRICT src, const std::size_t size
    )
    {
        const std::size_t size_pairwise = size - size % 2;
        std::size_t i = 0;
#if HWY_TARGET != HWY_SCALAR
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const std::size_t size_simd = size_pairwise - size_pairwise % lanes;
        const auto zeros = hn::Zero(d);

        for (; i < size_simd; i += lanes) {
            const auto v = hn::LoadU(d, src + i);
            const auto even = hn::DupEven(v);
            const auto odd = hn::DupOdd(v);
            const auto is_zero_pair = hn::And(hn::Eq(even, zeros), hn::Eq(odd, zeros));
            if (hn::CountTrue(d, is_zero_pair) != 0) {
                return true;
            }
        }
#endif
        for (; i < size_pairwise; i += 2) {
            if (src[i] == 0 && src[i + 1] == 0) {
                return true;
            }
        }
        return false;
    }

    HWY_ATTR void _hwy_vector_rsub_const_even_odd(
        apy_limb_t* HWY_RESTRICT dst,
        const apy_limb_t* HWY_RESTRICT src1,
        apy_limb_t even_constant,
        apy_limb_t odd_constant,
        const std::size_t size
    )
    {
        APY_ASSERT(
            (size & 1U) == 0U && "size must be even for vector_rsub_const_even_odd"
        );
        constexpr const hn::ScalableTag<apy_limb_t> d;
        const std::size_t lanes = hn::Lanes(d);
        const std::size_t size_simd = size - size % lanes;

        const auto even = hn::Set(d, even_constant);
        const auto odd = hn::Set(d, odd_constant);
        const auto constants_even_start = hn::OddEven(odd, even);
        std::size_t i = 0;
        if ((lanes & 1U) == 0U) {
            for (; i < size_simd; i += lanes) {
                const auto v1 = hn::LoadU(d, src1 + i);
                const auto res = hn::Sub(constants_even_start, v1);
                hn::StoreU(res, d, dst + i);
            }
            for (; i < size; i += 2) {
                dst[i] = even_constant - src1[i];
                dst[i + 1] = odd_constant - src1[i + 1];
            }
        } else {
            const auto constants_odd_start = hn::OddEven(even, odd);
            for (; i < size_simd; i += lanes) {
                const auto constants
                    = (i & 1) ? constants_odd_start : constants_even_start;
                const auto v1 = hn::LoadU(d, src1 + i);
                const auto res = hn::Sub(constants, v1);
                hn::StoreU(res, d, dst + i);
            }
            for (; i < size; i++) {
                dst[i] = ((i & 1) ? odd_constant : even_constant) - src1[i];
            }
        }
    }

    HWY_ATTR std::string _hwy_simd_version_str()
    {
        constexpr const hn::ScalableTag<apy_limb_t> d;
        return fmt::format(
            "APyTypes SIMD:\n"
            "    * SIMD runtime target: {}\n"
            "    * Runtime parallel-limb support: {} x {}-bit",
            hwy::TargetName(HWY_TARGET),
            hn::Lanes(d),
            APY_LIMB_SIZE_BITS
        );
    }

} // namespace HWY_NAMESPACE
} // namespace simd

// The table of pointers to the various implementations in HWY_NAMESPACE must
// be compiled only once (foreach_target #includes this file multiple times).
// HWY_ONCE is true for only one of these 'compilation passes'.
#if HWY_ONCE

namespace simd {

HWY_EXPORT(_hwy_simd_version_str);

HWY_EXPORT(_hwy_vector_shift_add);
HWY_EXPORT(_hwy_vector_shift_add_const);
HWY_EXPORT(_hwy_vector_shift_add_const_even_odd);
HWY_EXPORT(_hwy_vector_shift_sub);
HWY_EXPORT(_hwy_vector_shift_sub_const);
HWY_EXPORT(_hwy_vector_shift_sub_const_even_odd);
HWY_EXPORT(_hwy_vector_shift_div_signed);
HWY_EXPORT(_hwy_vector_shift_div_const_signed);
HWY_EXPORT(_hwy_vector_mul);
HWY_EXPORT(_hwy_vector_mul_complex);
HWY_EXPORT(_hwy_vector_mul_complex_const);
HWY_EXPORT(_hwy_vector_mul_complex_real);
HWY_EXPORT(_hwy_vector_shift_div_complex_const);
HWY_EXPORT(_hwy_vector_shift_div_complex);
HWY_EXPORT(_hwy_vector_shift_rdiv_complex);
HWY_EXPORT(_hwy_vector_mul_const);
HWY_EXPORT(_hwy_vector_add);
HWY_EXPORT(_hwy_vector_sub);
HWY_EXPORT(_hwy_vector_neg);
HWY_EXPORT(_hwy_vector_conj);
HWY_EXPORT(_hwy_vector_abs);
HWY_EXPORT(_hwy_vector_not);
HWY_EXPORT(_hwy_vector_add_const);
HWY_EXPORT(_hwy_vector_add_const_even_odd);
HWY_EXPORT(_hwy_vector_sub_const);
HWY_EXPORT(_hwy_vector_sub_const_even_odd);
HWY_EXPORT(_hwy_vector_rsub_const);
HWY_EXPORT(_hwy_vector_rsub_const_even_odd);
HWY_EXPORT(_hwy_vector_rdiv_const_signed);
HWY_EXPORT(_hwy_vector_multiply_accumulate);
HWY_EXPORT(_hwy_vector_any_zero);
HWY_EXPORT(_hwy_vector_any_zero_pairwise);

std::string get_simd_version_str()
{
    return HWY_DYNAMIC_DISPATCH(_hwy_simd_version_str)();
}

void vector_shift_add(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src2_begin,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    unsigned src1_shift_amount,
    unsigned src2_shift_amount,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_shift_add)(
        &*dst_begin,
        &*src1_begin,
        &*src2_begin,
        src1_shift_amount,
        src2_shift_amount,
        size
    );
}

void vector_shift_add_const(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    unsigned src1_shift_amount,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_shift_add_const)(
        &*dst_begin, &*src1_begin, constant, src1_shift_amount, size
    );
}

void vector_shift_add_const_even_odd(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t even_constant,
    apy_limb_t odd_constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    unsigned src1_shift_amount,
    unsigned src2_shift_amount,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_shift_add_const_even_odd)(
        &*dst_begin,
        &*src1_begin,
        even_constant,
        odd_constant,
        src1_shift_amount,
        src2_shift_amount,
        size
    );
}

void vector_shift_sub(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src2_begin,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    unsigned src1_shift_amount,
    unsigned src2_shift_amount,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_shift_sub)(
        &*dst_begin,
        &*src1_begin,
        &*src2_begin,
        src1_shift_amount,
        src2_shift_amount,
        size
    );
}

void vector_shift_sub_const(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    unsigned src1_shift_amount,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_shift_sub_const)(
        &*dst_begin, &*src1_begin, constant, src1_shift_amount, size
    );
}

void vector_shift_sub_const_even_odd(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t even_constant,
    apy_limb_t odd_constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    unsigned src1_shift_amount,
    unsigned src2_shift_amount,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_shift_sub_const_even_odd)(
        &*dst_begin,
        &*src1_begin,
        even_constant,
        odd_constant,
        src1_shift_amount,
        src2_shift_amount,
        size
    );
}

void vector_neg(
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_neg)(
        reinterpret_cast<apy_limb_signed_t*>(&*dst_begin),
        reinterpret_cast<const apy_limb_signed_t*>(&*src_begin),
        size
    );
}

void vector_conj(
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_conj)(
        reinterpret_cast<apy_limb_signed_t*>(&*dst_begin),
        reinterpret_cast<const apy_limb_signed_t*>(&*src_begin),
        size
    );
}

void vector_not(
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_not)(
        reinterpret_cast<apy_limb_signed_t*>(&*dst_begin),
        reinterpret_cast<const apy_limb_signed_t*>(&*src_begin),
        size
    );
}

void vector_abs(
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_abs)(
        reinterpret_cast<apy_limb_signed_t*>(&*dst_begin),
        reinterpret_cast<const apy_limb_signed_t*>(&*src_begin),
        size
    );
}

void vector_shift_div_signed(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src2_begin,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    unsigned src1_shift_amount,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_shift_div_signed)(
        reinterpret_cast<apy_limb_signed_t*>(&*dst_begin),
        reinterpret_cast<const apy_limb_signed_t*>(&*src1_begin),
        reinterpret_cast<const apy_limb_signed_t*>(&*src2_begin),
        src1_shift_amount,
        size
    );
}

void vector_shift_div_const_signed(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    unsigned src1_shift_amount,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_shift_div_const_signed)(
        reinterpret_cast<apy_limb_signed_t*>(&*dst_begin),
        reinterpret_cast<const apy_limb_signed_t*>(&*src1_begin),
        constant,
        src1_shift_amount,
        size
    );
}

void vector_mul(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src2_begin,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size,
    int operand_bits
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_mul)(
        &*dst_begin, &*src1_begin, &*src2_begin, size, operand_bits
    );
}

void vector_mul_complex(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src2_begin,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size,
    int operand_bits
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_mul_complex)(
        &*dst_begin, &*src1_begin, &*src2_begin, size, operand_bits
    );
}

void vector_mul_complex_const(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src_begin,
    apy_limb_t real_constant,
    apy_limb_t imag_constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size,
    int operand_bits
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_mul_complex_const)(
        &*dst_begin, &*src_begin, real_constant, imag_constant, size, operand_bits
    );
}

void vector_mul_complex_real(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator real_src_begin,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size,
    int operand_bits
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_mul_complex_real)(
        &*dst_begin, &*src_begin, &*real_src_begin, size, operand_bits
    );
}

void vector_shift_div_complex_const(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src_begin,
    apy_limb_t real_constant,
    apy_limb_t imag_constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    unsigned numerator_bits,
    unsigned src_shift_amount,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_shift_div_complex_const)(
        reinterpret_cast<apy_limb_signed_t*>(&*dst_begin),
        reinterpret_cast<const apy_limb_signed_t*>(&*src_begin),
        apy_limb_signed_t(real_constant),
        apy_limb_signed_t(imag_constant),
        numerator_bits,
        src_shift_amount,
        size
    );
}

void vector_shift_div_complex(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src2_begin,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    unsigned numerator_bits,
    unsigned src_shift_amount,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_shift_div_complex)(
        reinterpret_cast<apy_limb_signed_t*>(&*dst_begin),
        reinterpret_cast<const apy_limb_signed_t*>(&*src1_begin),
        reinterpret_cast<const apy_limb_signed_t*>(&*src2_begin),
        numerator_bits,
        src_shift_amount,
        size
    );
}

void vector_shift_rdiv_complex(
    apy_limb_t real_constant,
    apy_limb_t imag_constant,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src_begin,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    unsigned numerator_bits,
    unsigned src_shift_amount,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_shift_rdiv_complex)(
        apy_limb_signed_t(real_constant),
        apy_limb_signed_t(imag_constant),
        reinterpret_cast<const apy_limb_signed_t*>(&*src_begin),
        reinterpret_cast<apy_limb_signed_t*>(&*dst_begin),
        numerator_bits,
        src_shift_amount,
        size
    );
}

void vector_mul_const(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size,
    int operand_bits
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_mul_const)(
        &*dst_begin, &*src1_begin, constant, size, operand_bits
    );
}

void vector_add(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src2_begin,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_add)(
        &*dst_begin, &*src1_begin, &*src2_begin, size
    );
}

void vector_sub(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src2_begin,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_sub)(
        &*dst_begin, &*src1_begin, &*src2_begin, size
    );
}

void vector_add_const(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_add_const)(
        &*dst_begin, &*src1_begin, constant, size
    );
}

void vector_add_const_even_odd(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t even_constant,
    apy_limb_t odd_constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_add_const_even_odd)(
        &*dst_begin, &*src1_begin, even_constant, odd_constant, size
    );
}

void vector_sub_const(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_sub_const)(
        &*dst_begin, &*src1_begin, constant, size
    );
}

void vector_sub_const_even_odd(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t even_constant,
    apy_limb_t odd_constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_sub_const_even_odd)(
        &*dst_begin, &*src1_begin, even_constant, odd_constant, size
    );
}

void vector_rsub_const(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_rsub_const)(
        &*dst_begin, &*src1_begin, constant, size
    );
}

void vector_rsub_const_even_odd(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t even_constant,
    apy_limb_t odd_constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_rsub_const_even_odd)(
        &*dst_begin, &*src1_begin, even_constant, odd_constant, size
    );
}

void vector_rdiv_const_signed(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    apy_limb_t constant,
    APyBuffer<apy_limb_t>::vector_type::iterator dst_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_rdiv_const_signed)(
        reinterpret_cast<apy_limb_signed_t*>(&*dst_begin),
        reinterpret_cast<const apy_limb_signed_t*>(&*src1_begin),
        constant,
        size
    );
}

apy_limb_t vector_multiply_accumulate(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src1_begin,
    APyBuffer<apy_limb_t>::vector_type::const_iterator src2_begin,
    std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_multiply_accumulate)(
        &*src1_begin, &*src2_begin, size
    );
}

bool vector_any_zero(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src_begin, std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_any_zero)(&*src_begin, size);
}

bool vector_any_zero_pairwise(
    APyBuffer<apy_limb_t>::vector_type::const_iterator src_begin, std::size_t size
)
{
    return HWY_DYNAMIC_DISPATCH(_hwy_vector_any_zero_pairwise)(&*src_begin, size);
}

} // namespace simd
#endif // HWY_ONCE
