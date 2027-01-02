/*
 * Arithmetic and utility functions for APyTypes complex-valued floating-point types
 */

#include "apycfloat_exact_division.h"
#include "apyfloat_util.h"
#include "apytypes_fwd.h"

#include <cmath>      // std::isnan, std::signbit
#include <cstddef>    // std::size_t
#include <functional> // std::invoke

/* ********************************************************************************** *
 * *              Complex-valued floating-point helper functions                    * *
 * ********************************************************************************** */

/*!
 * Convert a APyTypes complex-valued floating-point to a string:
 * Returns, e.g., "1.25-2.5j" or "-6+nanj"
 */
[[maybe_unused, nodiscard]] static APY_INLINE std::string
complex_floating_point_to_str_dec(
    const APyFloatData& re_data, const APyFloatData& im_data, const APyFloatSpec& spec
)
{
    // NOTE: Python, unlike C++, unconditionally encodes the string of a floating-point
    //       NaN without a minus sign.
    const double re = floating_point_to_double(re_data, spec);
    const double im = floating_point_to_double(im_data, spec);

    auto&& re_str = std::isnan(re) ? "nan" : fmt::format("{}", re);
    if (std::isnan(im)) {
        return fmt::format("{}+nanj", re_str);
    } else {
        return fmt::format("{}{}{}j", re_str, std::signbit(im) ? "" : "+", im);
    }
}

/* ********************************************************************************** *
 * *              Floating-point iterator-based arithmetic functors                 * *
 * ********************************************************************************** */

template <
    bool IS_SUBTRACT,
    std::size_t SRC1_INC,
    std::size_t SRC2_INC,
    std::size_t DST_INC>
struct _ComplexFloatingPointAddSub {
public:
    explicit _ComplexFloatingPointAddSub(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz
    )
        : functor(src1_spec, src2_spec, dst_spec, qntz)
    {
        if constexpr (DST_INC == 1 && SRC1_INC + SRC2_INC == 1) {
            // Stochastic scalar operations visit all real parts before imaginary.
            if (src1_spec == dst_spec && src2_spec == dst_spec
                && qntz != QuantizationMode::STOCH_EQUAL
                && qntz != QuantizationMode::STOCH_WEIGHTED) {
                vector_spec = dst_spec;
                vector_mode = qntz;
            }
        }
    }

    // Perform `nitems` complex-valued floating-point additions/subtractions
    void operator()(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems = 1
    ) const
    {
        if (nitems >= 4 && vector_spec.exp_bits) {
            const auto fallback = [](const void* ctx,
                                     const APyFloatData* a,
                                     const APyFloatData* b,
                                     APyFloatData* z,
                                     std::size_t n) {
                static_cast<const _ComplexFloatingPointAddSub*>(ctx)->scalar(
                    a, b, z, n / 2
                );
            };
            simd::vector_float_add_sub(
                { vector_spec,
                  vector_mode,
                  IS_SUBTRACT,
                  true,
                  SRC1_INC,
                  SRC2_INC,
                  this,
                  fallback },
                src1,
                src2,
                dst,
                2 * nitems
            );
        } else {
            scalar(src1, src2, dst, nitems);
        }
    }

private:
    void scalar(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        functor(src1 + 0, src2 + 0, dst + 0, nitems); // real
        functor(src1 + 1, src2 + 1, dst + 1, nitems); // imag
    }

    _FloatingPointAddSub<IS_SUBTRACT, 2 * SRC1_INC, 2 * SRC2_INC, 2 * DST_INC> functor;
    APyFloatSpec vector_spec {};
    QuantizationMode vector_mode {};
};

template <std::size_t SRC1_INC = 1, std::size_t SRC2_INC = 1, std::size_t DST_INC = 1>
using ComplexFloatingPointAdder = _ComplexFloatingPointAddSub<
    /*is_subtract = */ false,
    SRC1_INC,
    SRC2_INC,
    DST_INC>;

template <std::size_t SRC1_INC = 1, std::size_t SRC2_INC = 1, std::size_t DST_INC = 1>
using ComplexFloatingPointSubtractor = _ComplexFloatingPointAddSub<
    /* is_subtract = */ true,
    SRC1_INC,
    SRC2_INC,
    DST_INC>;

template <std::size_t SRC1_INC = 1, std::size_t SRC2_INC = 1, std::size_t DST_INC = 1>
struct ComplexFloatingPointMultiplier {
    /*
     * GENERAL COMPLEX-VALUED MULTIPLICATION FORMULA:
     *
     *  (a + bi) * (c + di) = (ac - bd) + (ad + bc)i
     *
     */
    explicit ComplexFloatingPointMultiplier(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz
    )
    {
        using F = ComplexFloatingPointMultiplier;
        using MUL_F_SHORT = _FloatingPointMultiplierShort;
        using MUL_F_GENERAL = _FloatingPointMultiplierGeneral;
        using ADD_F_GENERAL = _FloatingPointAddSubGeneral</*IS_SUBTRACT=*/false>;
        using ADD_F_SHORT = _FloatingPointAddSubSameWl</*IS_SUBTRACT=*/false>;
        using SUB_F_GENERAL = _FloatingPointAddSubGeneral</*IS_SUBTRACT=*/true>;
        using SUB_F_SHORT = _FloatingPointAddSubSameWl</*IS_SUBTRACT=*/true>;

        if constexpr (DST_INC == 1 && SRC1_INC <= 1 && SRC2_INC <= 1) {
            // Stochastic modes must retain the per-element ac, ad, bc, bd draw order.
            if (src1_spec == dst_spec && src2_spec == dst_spec
                && qntz != QuantizationMode::STOCH_WEIGHTED
                && qntz != QuantizationMode::STOCH_EQUAL) {
                vector_spec = dst_spec;
                vector_mode = qntz;
            }
        }

        bool is_short_mul = src1_spec.man_bits + src2_spec.man_bits <= _MAN_LIMIT_BITS;
        bool is_short_add = qntz != QuantizationMode::STOCH_WEIGHTED
            && std::size_t(dst_spec.man_bits + 5) <= _MAN_T_SIZE_BITS;

        if (is_short_add) {
            add_same_wl = ADD_F_SHORT(dst_spec, dst_spec, dst_spec, qntz);
            sub_same_wl = SUB_F_SHORT(dst_spec, dst_spec, dst_spec, qntz);
        } else {
            add_general = ADD_F_GENERAL(dst_spec, dst_spec, dst_spec, qntz);
            sub_general = SUB_F_GENERAL(dst_spec, dst_spec, dst_spec, qntz);
        }
        if (is_short_mul) {
            mul_short = MUL_F_SHORT(src1_spec, src2_spec, dst_spec, qntz);
            dispatch_quantization_mode(qntz, [&](auto mode) {
                constexpr auto Q = decltype(mode)::value;
                f = is_short_add ? &F::product<true, true, Q>
                                 : &F::product<true, false, Q>;
            });
        } else {
            mul_general = MUL_F_GENERAL(src1_spec, src2_spec, dst_spec, qntz);
            f = is_short_add ? &F::product<false, true> : &F::product<false, false>;
        }
    }

    // Perform floating-point complex multiplications
    void operator()(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems = 1
    ) const
    {
        if (nitems >= 4 && vector_spec.exp_bits) {
            const auto fallback = [](const void* ctx,
                                     const APyFloatData* a,
                                     const APyFloatData* b,
                                     APyFloatData* z,
                                     std::size_t n) {
                const auto* self
                    = static_cast<const ComplexFloatingPointMultiplier*>(ctx);
                std::invoke(self->f, self, a, b, z, n / 2);
            };
            simd::vector_complex_float_multiply(
                { { vector_spec, vector_mode, SRC1_INC, SRC2_INC, this, fallback } },
                src1,
                src2,
                dst,
                2 * nitems
            );
        } else {
            std::invoke(f, this, src1, src2, dst, nitems);
        }
    }

private:
    template <
        bool SHORT_MUL,
        bool SHORT_ADD,
        QuantizationMode Q = QuantizationMode::RND_CONV>
    void product(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        APyFloatData ac, ad, bc, bd;
        for (std::size_t i = 0; i < nitems; i++) {
            const APyFloatData* a = src1 + 2 * i * SRC1_INC + 0;
            const APyFloatData* b = src1 + 2 * i * SRC1_INC + 1;
            const APyFloatData* c = src2 + 2 * i * SRC2_INC + 0;
            const APyFloatData* d = src2 + 2 * i * SRC2_INC + 1;

            // Perform partial products: a*c, a*d, b*c, b*d
            if constexpr (SHORT_MUL) {
                mul_short.multiply_rounded<Q>(a, c, &ac);
                mul_short.multiply_rounded<Q>(a, d, &ad);
                mul_short.multiply_rounded<Q>(b, c, &bc);
                mul_short.multiply_rounded<Q>(b, d, &bd);
            } else {
                mul_general(a, c, &ac);
                mul_general(a, d, &ad);
                mul_general(b, c, &bc);
                mul_general(b, d, &bd);
            }

            // Perform additions: ac - bd, ad + bc
            if constexpr (SHORT_ADD) {
                sub_same_wl(&ac, &bd, dst + 2 * i * DST_INC + 0);
                add_same_wl(&ad, &bc, dst + 2 * i * DST_INC + 1);
            } else {
                sub_general(&ac, &bd, dst + 2 * i * DST_INC + 0);
                add_general(&ad, &bc, dst + 2 * i * DST_INC + 1);
            }
        }
    }

    // Pointer `f` to the correct function based on the floating-point specs
    void (ComplexFloatingPointMultiplier::*f)(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const;

    _FloatingPointAddSubSameWl<false> add_same_wl;
    _FloatingPointAddSubGeneral<false> add_general;
    _FloatingPointAddSubSameWl<true> sub_same_wl;
    _FloatingPointAddSubGeneral<true> sub_general;
    _FloatingPointMultiplierShort mul_short;
    _FloatingPointMultiplierGeneral mul_general;
    APyFloatSpec vector_spec {};
    QuantizationMode vector_mode {};
};

template <std::size_t SRC1_INC = 1, std::size_t SRC2_INC = 1, std::size_t DST_INC = 1>
struct ComplexFloatingPointDivider {
    /*
     * For valuable information on floating-point complex-valued division arithmetic,
     * read ``Annex G, IEC 60559-compatible complex arithmetic'' of the C99 standard:
     * https://open-std.org/JTC1/SC22/WG14/www/docs/n1256.pdf
     *
     * The default complex-valued division formula (Smith) can be found here:
     * https://dl.acm.org/doi/pdf/10.1145/368637.368661
     *
     * Normalization is especially important to achieve equivalence between real-valued
     * floating-point division and complex-valued floating-point division of real-valued
     * operands. Logic for restoring proper NaNs and infs is further needed to have
     * equivalent behaviour between real-valued and complex-valued divisions.
     *
     * GENERAL COMPLEX-VALUED DIVISION FORMULA:
     *
     *   a + bi        ac + bd       bc - ad
     *  --------  =  ----------- + ----------- i
     *   c + di       c^2 + d^2     c^2 + d^2
     *
     */
    explicit ComplexFloatingPointDivider(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz
    )
        : src1_spec(src1_spec)
        , src2_spec(src2_spec)
        , dst_spec(dst_spec)
        , work_spec(
              src1_spec.bias == dst_spec.bias && src2_spec.bias == dst_spec.bias
                  ? dst_spec
                  : APyFloatSpec { 32, dst_spec.man_bits, ieee_bias(32) }
          )
        , qntz(qntz)
        , qntz_f(get_qntz_func(qntz))
        , add(work_spec, work_spec, work_spec, qntz)
        , sub(work_spec, work_spec, work_spec, qntz)
        , mul(work_spec, work_spec, work_spec, qntz)
        , ratio_div(work_spec, work_spec, work_spec, qntz)
        , div({ work_spec.exp_bits, work_spec.man_bits, src1_spec.bias },
              { work_spec.exp_bits, work_spec.man_bits, src2_spec.bias },
              dst_spec,
              qntz)
    {
        using F = ComplexFloatingPointDivider<SRC1_INC, SRC2_INC, DST_INC>;
        if (src1_spec == dst_spec && src2_spec == dst_spec) {
            f = &F::template complex_div<false>;
        } else {
            f = &F::template complex_div<true>;
        }
    }

    // Perform floating-point complex divisions
    void operator()(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems = 1
    ) const
    {
        std::invoke(f, this, src1, src2, dst, nitems);
    }

private:
    // Set first during functor initialization
    const APyFloatSpec src1_spec, src2_spec, dst_spec;
    // Mixed biases may make even a finite operand unrepresentable in the
    // result format. Keep the requested precision but restrict the exponent
    // range only on the final two divisions.
    const APyFloatSpec work_spec;
    const ComplexDivisionMode mode = get_complex_division_mode();
    const QuantizationMode qntz;

    // Pointer to quantization function
    decltype(get_qntz_func(qntz)) qntz_f;

    // Exact division rounds a magnitude, not a signed two's-complement value.
    const apycfloat_division_detail::Rounding exact_rounding {
        dst_spec,
        qntz,
        qntz == QuantizationMode::TRN_MAG ? get_qntz_func(QuantizationMode::TRN_ZERO)
                                          : qntz_f
    };

    FloatingPointAdder<> add;
    FloatingPointSubtractor<> sub;
    FloatingPointMultiplier<> mul;
    FloatingPointDivider<> ratio_div, div;

    // Pointer `f` to the correct function based on the floating-point specs
    void (ComplexFloatingPointDivider::*f)(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const {};

    template <bool PROMOTE>
    APyFloatData operand(const APyFloatData& x, const APyFloatSpec& spec) const
    {
        if constexpr (PROMOTE) {
            auto scaled = spec;
            // Scale each complex operand by its own 2^bias. The divisor
            // ratio is unchanged. The final divider restores both biases;
            // the common work bias cancels in the exponent difference.
            if (work_spec != dst_spec) {
                scaled.bias = 0;
            }
            return floating_point_cast(x, scaled, work_spec, qntz, qntz_f);
        }
        return x;
    }

    struct Divisor {
        APyFloatData c, d, ratio, denominator;
        bool real_dominant;
    };

    void compute_ratio(Divisor& rhs) const
    {
        rhs.real_dominant = mode == ComplexDivisionMode::MSVC
            ? floating_point_less_than_abs_same_wl(rhs.d, rhs.c)
            : !floating_point_less_than_abs_same_wl(rhs.c, rhs.d);
        if (rhs.real_dominant) {
            ratio_div(rhs.d, rhs.c, rhs.ratio);
        } else {
            ratio_div(rhs.c, rhs.d, rhs.ratio);
        }
    }

    void compute_denominator(Divisor& rhs) const
    {
        APyFloatData product;
        if (rhs.real_dominant) {
            mul(rhs.d, rhs.ratio, product);
            add(rhs.c, product, rhs.denominator);
        } else {
            mul(rhs.c, rhs.ratio, product);
            add(product, rhs.d, rhs.denominator);
        }
    }

    // Scale by a power of two without first representing that power in the
    // working format. Only an overflow or a subnormal can require rounding.
    APyFloatData
    scale_by(const APyFloatData& x, std::int64_t shift, const APyFloatSpec& out) const
    {
        const auto max_exp = exp_t((1ULL << out.exp_bits) - 1);
        if (!is_finite(x, work_spec)) {
            return { x.sign, max_exp, x.man };
        }
        if (is_zero(x)) {
            return x;
        }
        const auto [e, width] = pure_exp(x, work_spec);
        const auto exp = e + shift + out.bias;
        const auto one = man_t(1) << out.man_bits;
        if (exp >= max_exp) {
            return float_overflow(x.sign, max_exp, one, qntz);
        }
        const auto man = true_man(x, work_spec) << (out.man_bits + 1 - width);
        if (exp <= 0) {
            if (!out.subnormals)
                return { x.sign, 0, 0 };
            return round_subnormal(
                x.sign, man, 1 - exp, max_exp, out.man_bits, qntz, qntz_f
            );
        }
        return { x.sign, exp_t(exp), man - one };
    }

    struct ConjugateDivisor {
        APyFloatData c, d, den;
        std::int64_t shift;
    };

    ConjugateDivisor prepare_conjugate(APyFloatData c, APyFloatData d) const
    {
        std::int64_t shift = 0;
        if (mode == ComplexDivisionMode::LLVM) {
            const auto& dominant = floating_point_less_than_abs_same_wl(c, d) ? d : c;
            shift = -std::get<0>(pure_exp(dominant, work_spec));
            c = scale_by(c, shift, work_spec);
            d = scale_by(d, shift, work_spec);
        }
        APyFloatData cc, dd, den;
        mul(c, c, cc);
        mul(d, d, dd);
        add(cc, dd, den);
        return { c, d, den, shift + std::int64_t(src2_spec.bias) - src1_spec.bias };
    }

    void conjugate_divide(
        const APyFloatData& a,
        const APyFloatData& b,
        const ConjugateDivisor& rhs,
        APyFloatData* dst
    ) const
    {
        const auto& [c, d, den, shift] = rhs;
        APyFloatData ac, bd, bc, ad, real, imag;
        mul(a, c, ac);
        mul(b, d, bd);
        add(ac, bd, real);
        mul(b, c, bc);
        mul(a, d, ad);
        sub(bc, ad, imag);
        if (mode == ComplexDivisionMode::DIRECT) {
            div(real, den, dst[0]);
            div(imag, den, dst[1]);
        } else {
            // LLVM scales back after the two rounded real divisions. Undo
            // any independent operand scaling used for mixed biases as well.
            APyFloatData result;
            ratio_div(real, den, result);
            dst[0] = scale_by(result, shift, dst_spec);
            ratio_div(imag, den, result);
            dst[1] = scale_by(result, shift, dst_spec);
        }
    }

    // Adapt libgcc's scaled ratio method to the working exponent range and
    // precision. Work with exponents so epsilon need not be representable.
    void
    gcc_divide(APyFloatData a, APyFloatData b, Divisor rhs, APyFloatData* dst) const
    {
        const auto& large
            = floating_point_less_than_abs_same_wl(rhs.c, rhs.d) ? rhs.d : rhs.c;
        const auto p = int(work_spec.man_bits);
        const auto max_exp
            = (std::int64_t(1) << work_spec.exp_bits) - 2 - work_spec.bias;
        const auto below = [&](const APyFloatData& x, std::int64_t e) {
            return is_zero(x) || std::get<0>(pure_exp(x, work_spec)) < e;
        };
        const auto below_half_max = [&](const APyFloatData& x, int shift) {
            if (is_zero(x)) {
                return true;
            }
            const auto [e, width] = pure_exp(x, work_spec);
            const auto limit = max_exp - 1 - shift;
            return e < limit
                || (e == limit
                    && (width <= std::size_t(p) || x.man != (man_t(1) << p) - 1));
        };
        const auto rescale = [&](int shift) {
            a = scale_by(a, shift, work_spec);
            b = scale_by(b, shift, work_spec);
            rhs.c = scale_by(rhs.c, shift, work_spec);
            rhs.d = scale_by(rhs.d, shift, work_spec);
        };
        if (!below_half_max(large, 0)) {
            rescale(-1);
        }
        if (below(large, -p)
            || (below_half_max(large, p)
                && ((!a.exp && below_half_max(b, p))
                    || (!b.exp && below_half_max(a, p))))) {
            rescale(p);
        }
        compute_ratio(rhs);
        compute_denominator(rhs);
        APyFloatData ar, br;
        if (rhs.ratio.exp == 0 || (rhs.ratio.exp == 1 && !rhs.ratio.man)) {
            // Avoid losing a tiny ratio before multiplying it by the numerator.
            const auto& small = rhs.real_dominant ? rhs.d : rhs.c;
            const auto& big = rhs.real_dominant ? rhs.c : rhs.d;
            APyFloatData tmp;
            ratio_div(a, big, tmp);
            mul(small, tmp, ar);
            ratio_div(b, big, tmp);
            mul(small, tmp, br);
        } else {
            mul(a, rhs.ratio, ar);
            mul(b, rhs.ratio, br);
        }
        finish_ratio(a, b, ar, br, rhs, dst);
    }

    void finish_ratio(
        const APyFloatData& a,
        const APyFloatData& b,
        const APyFloatData& ar,
        const APyFloatData& br,
        const Divisor& rhs,
        APyFloatData* dst
    ) const
    {
        APyFloatData real, imag;
        if (rhs.real_dominant) {
            add(a, br, real);
            sub(b, ar, imag);
        } else {
            add(ar, b, real);
            sub(br, a, imag);
        }
        div(real, rhs.denominator, dst[0]);
        div(imag, rhs.denominator, dst[1]);
    }

    template <bool PROMOTE>
    void complex_div(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems
    ) const
    {
        Divisor rhs;
        const bool deterministic = qntz != QuantizationMode::STOCH_EQUAL
            && qntz != QuantizationMode::STOCH_WEIGHTED;
        if (mode != ComplexDivisionMode::SMITH && mode != ComplexDivisionMode::MSVC) {
            using namespace apycfloat_division_detail;
            const auto ordinary = [&](const APyFloatData* y) {
                return is_finite(y[0], src2_spec) && is_finite(y[1], src2_spec)
                    && !(is_zero(y[0]) && is_zero(y[1]));
            };
            const bool scalar = SRC2_INC == 0 && nitems && ordinary(src2);
            const bool reuse = scalar && deterministic && nitems > 1;
            std::optional<ProductSum> norm;
            ConjugateDivisor prepared {};
            if (mode == ComplexDivisionMode::EXACT) {
                // Exact products consume no randomness, even in stochastic modes.
                if (scalar) {
                    norm = squared_norm(src2, src2_spec);
                }
            } else if (reuse) {
                rhs.c = operand<PROMOTE>(src2[0], src2_spec);
                rhs.d = operand<PROMOTE>(src2[1], src2_spec);
                // GCC's rescaling depends on the numerator as well.
                if (mode != ComplexDivisionMode::GCC) {
                    prepared = prepare_conjugate(rhs.c, rhs.d);
                }
            }
            for (std::size_t i = 0; i < nitems; ++i) {
                const auto* x = src1 + 2 * i * SRC1_INC;
                const auto* y = src2 + 2 * i * SRC2_INC;
                auto* out = dst + 2 * i * DST_INC;
                if (!is_finite(x[0], src1_spec) || !is_finite(x[1], src1_spec)
                    || !(SRC2_INC == 0 ? scalar : ordinary(y))) {
                    // Recovery can overwrite its divisor; keep cached operands intact.
                    Divisor special;
                    divide_loop<PROMOTE, false>(x, y, out, 1, special);
                } else if (mode == ComplexDivisionMode::EXACT) {
                    if constexpr (SRC2_INC != 0) {
                        norm = squared_norm(y, src2_spec);
                    }
                    exact_divide(
                        x, src1_spec, y, src2_spec, out, *norm, exact_rounding
                    );
                } else {
                    const auto a = operand<PROMOTE>(x[0], src1_spec);
                    const auto b = operand<PROMOTE>(x[1], src1_spec);
                    if (!reuse) {
                        rhs.c = operand<PROMOTE>(y[0], src2_spec);
                        rhs.d = operand<PROMOTE>(y[1], src2_spec);
                    }
                    if (mode == ComplexDivisionMode::GCC) {
                        gcc_divide(a, b, Divisor { rhs.c, rhs.d, {}, {}, false }, out);
                    } else {
                        if (!reuse) {
                            prepared = prepare_conjugate(rhs.c, rhs.d);
                        }
                        conjugate_divide(a, b, prepared, out);
                    }
                }
            }
            return;
        }
        if constexpr (SRC2_INC == 0) {
            // Stochastic modes must round every intermediate in its original order.
            if (nitems > 1 && deterministic) {
                rhs.c = operand<PROMOTE>(src2[0], src2_spec);
                rhs.d = operand<PROMOTE>(src2[1], src2_spec);
                if (is_finite(rhs.c, work_spec) && is_finite(rhs.d, work_spec)
                    && !(is_zero(rhs.c) && is_zero(rhs.d))) {
                    compute_ratio(rhs);
                    compute_denominator(rhs);
                    divide_loop<PROMOTE, true>(src1, src2, dst, nitems, rhs);
                    return;
                }
            }
        }
        divide_loop<PROMOTE, false>(src1, src2, dst, nitems, rhs);
    }

    template <bool PROMOTE, bool PREPARED>
    void divide_loop(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t nitems,
        Divisor& rhs
    ) const
    {
        for (std::size_t i = 0; i < nitems; i++) {
            const auto a = operand<PROMOTE>(src1[2 * i * SRC1_INC], src1_spec);
            const auto b = operand<PROMOTE>(src1[2 * i * SRC1_INC + 1], src1_spec);
            if constexpr (!PREPARED) {
                rhs.c = operand<PROMOTE>(src2[2 * i * SRC2_INC], src2_spec);
                rhs.d = operand<PROMOTE>(src2[2 * i * SRC2_INC + 1], src2_spec);
            }
            const auto& c = rhs.c;
            const auto& d = rhs.d;

            // Destination
            APyFloatData& dst_real = *(dst + 2 * i * DST_INC + 0);
            APyFloatData& dst_imag = *(dst + 2 * i * DST_INC + 1);

            if (!PREPARED && is_zero(c) && is_zero(d)
                && (!is_nan(a, work_spec) || !is_nan(b, work_spec))) {
                // This branch should be removed once the zeros and infs recovery logic
                // is added to floating-point complex division.
                const exp_t DST_MAX_EXP = exp_t((1ULL << dst_spec.exp_bits) - 1);
                bool re = a.sign ^ c.sign;
                bool im = b.sign ^ c.sign;
                dst_real = { re, DST_MAX_EXP, is_zero(a) || is_nan(a, work_spec) };
                dst_imag = { im, DST_MAX_EXP, is_zero(b) || is_nan(b, work_spec) };
                continue;
#if PY_VERSION_HEX >= 0x030E0000
                /*
                 * Recovering-zeros-and-infs logic was added to Python in Python 3.14:
                 * See: ``gh-119372: Recover inf's and zeros in _Py_c_quot (GH-119457)''
                 * (*) https://github.com/python/cpython/pull/119457
                 */
            } else if (!PREPARED && is_nan(c, work_spec) && is_nan(d, work_spec)) {
#else
            } else if (!PREPARED && (is_nan(c, work_spec) || is_nan(d, work_spec))) {
#endif
                const exp_t DST_MAX_EXP = exp_t((1ULL << dst_spec.exp_bits) - 1);
                dst_real = { 0, DST_MAX_EXP, 1 }; // NaN
                dst_imag = { 0, DST_MAX_EXP, 1 }; // NaN
                continue;
            }
            if constexpr (!PREPARED) {
                compute_ratio(rhs);
            }
            APyFloatData ar, br;
            mul(a, rhs.ratio, ar);
            mul(b, rhs.ratio, br);
            if constexpr (!PREPARED) {
                compute_denominator(rhs);
            }
            finish_ratio(a, b, ar, br, rhs, &dst_real);

#if PY_VERSION_HEX >= 0x030E0000
            /*
             * Recovering-zeros-and-infs logic was added to Python in Python 3.14:
             * See: ``gh-119372: Recover inf's and zeros in _Py_c_quot (GH-119457)''
             * (*) https://github.com/python/cpython/pull/119457
             */
            if (is_nan(dst_real, dst_spec) && is_nan(dst_imag, dst_spec)) {
                const FloatingPointMultiplier<> recover(
                    work_spec, work_spec, dst_spec, qntz
                );
                if ((is_inf(a, work_spec) || is_inf(b, work_spec))
                    && is_finite(c, work_spec) && is_finite(d, work_spec)) {
                    APyFloatData INF
                        = { 0, exp_t((1ULL << work_spec.exp_bits)) - 1, 0 };
                    APyFloatData xc, xd, yc, yd, xc_yd, yc_xd;
                    exp_t x_exp = is_inf(a, work_spec) ? work_spec.bias : exp_t(0);
                    exp_t y_exp = is_inf(b, work_spec) ? work_spec.bias : exp_t(0);
                    APyFloatData x { a.sign, x_exp, 0 };
                    APyFloatData y { b.sign, y_exp, 0 };
                    mul(x, c, xc);
                    mul(y, d, yd);
                    mul(y, c, yc);
                    mul(x, d, xd);
                    add(xc, yd, xc_yd);
                    sub(yc, xd, yc_xd);
                    recover(INF, xc_yd, dst_real);
                    recover(INF, yc_xd, dst_imag);
                } else if (
                    (is_inf(c, work_spec) || is_inf(d, work_spec))
                    && is_finite(a, work_spec) && is_finite(b, work_spec)
                ) {
                    APyFloatData ZERO = { 0, 0, 0 };
                    APyFloatData ax, ay, bx, by, ax_by, bx_ay;
                    exp_t x_exp = is_inf(c, work_spec) ? work_spec.bias : exp_t(0);
                    exp_t y_exp = is_inf(d, work_spec) ? work_spec.bias : exp_t(0);
                    APyFloatData x { c.sign, x_exp, 0 };
                    APyFloatData y { d.sign, y_exp, 0 };
                    mul(a, x, ax);
                    mul(a, y, ay);
                    mul(b, x, bx);
                    mul(b, y, by);
                    add(ax, by, ax_by);
                    sub(bx, ay, bx_ay);
                    recover(ZERO, ax_by, dst_real);
                    recover(ZERO, bx_ay, dst_imag);
                }
            }
#endif
        }
    }
};

struct ComplexFloatingPointInnerProduct
    : FloatingPointDotSchedule<ComplexFloatingPointInnerProduct, 2> {
    friend class FloatingPointDotSchedule<ComplexFloatingPointInnerProduct, 2>;

    explicit ComplexFloatingPointInnerProduct(
        const APyFloatSpec& src1_spec,
        const APyFloatSpec& src2_spec,
        const APyFloatSpec& dst_spec,
        const QuantizationMode& qntz,
        const std::optional<APyFloatAccumulatorOption>& options = std::nullopt
    )
    {
        using F = ComplexFloatingPointInnerProduct;
        using SUB_F_GENERAL = _FloatingPointAddSubGeneral</*IS_SUBTRACT=*/true>;
        using SUB_F_SHORT = _FloatingPointAddSubSameWl</*IS_SUBTRACT=*/true>;

        bool is_short_mul = src1_spec.man_bits + src2_spec.man_bits <= _MAN_LIMIT_BITS;
        bool is_short_add = qntz != QuantizationMode::STOCH_WEIGHTED
            && std::size_t(dst_spec.man_bits + 5) <= _MAN_T_SIZE_BITS;

        if (is_short_add) {
            sub_same_wl = SUB_F_SHORT(dst_spec, dst_spec, dst_spec, qntz);
        } else {
            sub_general = SUB_F_GENERAL(dst_spec, dst_spec, dst_spec, qntz);
        }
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

        if (!is_short_mul && !is_short_add) {
            f = &F::inner_product<false, false>;
            return;
        }
        dispatch_quantization_mode(qntz, [&](auto mode) {
            constexpr auto Q = decltype(mode)::value;
            if (!is_short_mul) {
                f = &F::inner_product<false, true, Q>;
            } else if (mul_short.needs_widening_support()) {
                f = is_short_add ? &F::short_inner_product<Q, true>
                                 : &F::inner_product<true, false, Q, true>;
            } else {
                f = is_short_add ? &F::short_inner_product<Q, false>
                                 : &F::inner_product<true, false, Q>;
            }
        });
    }

private:
    void fused_update(
        const APyFloatData* a, const APyFloatData* b, std::size_t n, APyFloatData* sum
    ) const;

    // Separate mode rounds all four products, then the real and imaginary
    // parts, before the schedule adds them to the selected accumulator.
    template <bool SHORT_MUL, bool SHORT_ADD>
    void separate_product(
        const APyFloatData* x, const APyFloatData* y, APyFloatData* product
    ) const
    {
        const auto multiply = [&](const APyFloatData* a, const APyFloatData* b) {
            APyFloatData p;
            if constexpr (SHORT_MUL) {
                mul_short(a, b, &p);
            } else {
                mul_general(a, b, &p);
            }
            return p;
        };
        const auto ac = multiply(x, y);
        const auto ad = multiply(x, y + 1);
        const auto bc = multiply(x + 1, y);
        const auto bd = multiply(x + 1, y + 1);
        if constexpr (SHORT_ADD) {
            sub_same_wl(&ac, &bd, product);
            add_same_wl(&ad, &bc, product + 1);
        } else {
            sub_general(&ac, &bd, product);
            add_general(&ad, &bc, product + 1);
        }
    }

    // Keep the four short multiplies and the rounded sums in one loop. Otherwise
    // sharing multiply specializations with elementwise kernels can prevent inlining.
    template <QuantizationMode Q, bool ALLOW_WIDENING>
#if __has_cpp_attribute(gnu::flatten) && !defined(_APY_PROFILING)
    [[gnu::flatten]]
#endif
    void short_inner_product(
        const APyFloatData* src1,
        const APyFloatData* src2,
        APyFloatData* dst,
        std::size_t N,
        std::size_t M,
        std::size_t DST_STEP
    ) const
    {
        inner_product<true, true, Q, ALLOW_WIDENING>(src1, src2, dst, N, M, DST_STEP);
    }

    template <
        bool SHORT_MUL,
        bool SHORT_ADD,
        QuantizationMode Q = QuantizationMode::RND_CONV,
        bool ALLOW_WIDENING = false>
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
        APyFloatData prod_re { 0, 0, 0 };
        APyFloatData prod_im { 0, 0, 0 };
        for (std::size_t m = 0; m < M; m++) {
            auto A_it = src1 + 2 * N * m;
            APyFloatData sum_re { 0, 0, 0 };
            APyFloatData sum_im { 0, 0, 0 };
            for (std::size_t n = 0; n < N; n++) {
                auto lhs = A_it + 2 * n;
                auto rhs = src2 + 2 * n;
                complex_product<SHORT_MUL, SHORT_ADD, Q, ALLOW_WIDENING>(
                    lhs, rhs, &prod_re, &prod_im
                );
                complex_sum<SHORT_ADD, Q>(
                    &prod_re, &prod_im, &sum_re, &sum_im, &sum_re, &sum_im
                );
            }
            *(dst + 2 * DST_STEP * m + 0) = sum_re;
            *(dst + 2 * DST_STEP * m + 1) = sum_im;
        }
    }

    template <bool SHORT_MUL, bool SHORT_ADD, QuantizationMode Q, bool ALLOW_WIDENING>
    void complex_product(
        const APyFloatData* x,
        const APyFloatData* y,
        APyFloatData* z_re,
        APyFloatData* z_im
    ) const
    {
        // Perform partial products: a*c, a*d, b*c, b*d
        APyFloatData ac, ad, bc, bd;
        if constexpr (SHORT_MUL) {
            mul_short.multiply_rounded<Q, ALLOW_WIDENING>(x, y, &ac);
            mul_short.multiply_rounded<Q, ALLOW_WIDENING>(x, y + 1, &ad);
            mul_short.multiply_rounded<Q, ALLOW_WIDENING>(x + 1, y, &bc);
            mul_short.multiply_rounded<Q, ALLOW_WIDENING>(x + 1, y + 1, &bd);
        } else {
            mul_general(x, y, &ac);
            mul_general(x, y + 1, &ad);
            mul_general(x + 1, y, &bc);
            mul_general(x + 1, y + 1, &bd);
        }

        // Perform additions: ac - bd, ad + bc
        if constexpr (SHORT_ADD) {
            sub_same_wl.add_rounded<Q>(&ac, &bd, z_re);
            add_same_wl.add_rounded<Q>(&ad, &bc, z_im);
        } else {
            sub_general(&ac, &bd, z_re);
            add_general(&ad, &bc, z_im);
        }
    }

    template <bool SHORT_ADD, QuantizationMode Q>
    void complex_sum(
        const APyFloatData* x_re,
        const APyFloatData* x_im,
        const APyFloatData* y_re,
        const APyFloatData* y_im,
        APyFloatData* z_re,
        APyFloatData* z_im
    ) const
    {

        if constexpr (SHORT_ADD) {
            add_same_wl.add_rounded<Q>(x_re, y_re, z_re);
            add_same_wl.add_rounded<Q>(x_im, y_im, z_im);
        } else {
            add_general(x_re, y_re, z_re);
            add_general(x_im, y_im, z_im);
        }
    }

    _FloatingPointAddSubSameWl<true> sub_same_wl;
    _FloatingPointAddSubGeneral<true> sub_general;
};

template <typename RANDOM_ACCESS_IT> struct ComplexFloatingPointToDouble {
    FloatingPointToDouble<RANDOM_ACCESS_IT> converter;
    ComplexFloatingPointToDouble(const APyFloatSpec& spec)
        : converter(spec)
    {
    }
    std::complex<double> operator()(RANDOM_ACCESS_IT begin, RANDOM_ACCESS_IT _) const
    {
        return std::complex<double>(converter(begin + 0, _), converter(begin + 1, _));
    }
};
