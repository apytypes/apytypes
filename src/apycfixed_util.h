#include "apyfixed_util.h"
#include "apytypes_fwd.h"
#include "apytypes_mp.h"
#include "apytypes_util.h"

#include <algorithm>
#include <cstdint>

// Two-limb results use the native double-width integer when available. With
// 64-bit limbs on MSVC, keep the same modular operations on a high/low pair.
#ifdef APY_HAVE_WIDE_LIMB
using ComplexDoubleLimb = apy_wide_limb_t;

template <std::size_t m, std::size_t n>
static APY_INLINE ComplexDoubleLimb
complex_mul_low_two(const apy_limb_t* x, const apy_limb_t* y)
{
    if constexpr (m == 1 && n == 1) {
        return apy_wide_limb_signed_t(apy_limb_signed_t(x[0]))
            * apy_limb_signed_t(y[0]);
    } else {
        return apy_wide_limb_t(fixed_load_wide(x, m))
            * apy_wide_limb_t(fixed_load_wide(y, n));
    }
}

static APY_INLINE void complex_store_two(apy_limb_t* dst, ComplexDoubleLimb x)
{
    dst[0] = apy_limb_t(x);
    // Both shifts give the same high limb after narrowing. The signed shift
    // avoids a costly emulated vector multiply in GCC's 32-bit-limb array loop.
    dst[1] = apy_limb_t(apy_wide_limb_signed_t(x) >> APY_LIMB_SIZE_BITS);
}
#else
struct ComplexDoubleLimb {
    apy_limb_t hi, lo;

    void operator+=(ComplexDoubleLimb x)
    {
        lo += x.lo;
        hi += x.hi + (lo < x.lo);
    }
    void operator-=(ComplexDoubleLimb x)
    {
        hi -= x.hi + (lo < x.lo);
        lo -= x.lo;
    }
};

template <std::size_t m, std::size_t n>
static APY_INLINE ComplexDoubleLimb
complex_mul_low_two(const apy_limb_t* x, const apy_limb_t* y)
{
    ComplexDoubleLimb result;
    if constexpr (m == 1 && n == 1) {
        std::tie(result.hi, result.lo) = long_signed_mult(x[0], y[0]);
    } else if constexpr (m == 2) {
        std::tie(result.hi, result.lo) = apy_mixed_product_low_two(x, y[0]);
    } else {
        std::tie(result.hi, result.lo) = apy_mixed_product_low_two(y, x[0]);
    }
    return result;
}

static APY_INLINE void complex_store_two(apy_limb_t* dst, ComplexDoubleLimb x)
{
    dst[0] = x.lo;
    dst[1] = x.hi;
}
#endif

struct TwoLimbComplex {
    ComplexDoubleLimb real, imag;
    void store(apy_limb_t* dst) const
    {
        complex_store_two(dst, real);
        complex_store_two(dst + 2, imag);
    }
};

template <std::size_t m, std::size_t n, bool complex_rhs>
static APY_INLINE TwoLimbComplex
complex_product_two_limbs(const apy_limb_t* x, const apy_limb_t* y)
{
    static_assert(m >= 1 && n >= 1 && m + n <= 3);
    TwoLimbComplex result { complex_mul_low_two<m, n>(x, y),
                            complex_mul_low_two<m, n>(x + m, y) };
    if constexpr (complex_rhs) {
        result.real -= complex_mul_low_two<m, n>(x + m, y + n);
        result.imag += complex_mul_low_two<m, n>(x, y + n);
    }
    return result;
}

static APY_INLINE void complex_multiplication_1_1_2(
    apy_limb_t* res, const apy_limb_t* src0, const apy_limb_t* src1
)
{
    complex_product_two_limbs<1, 1, true>(src0, src1).store(res);
}

static APY_INLINE void complex_multiplication_1_2_2(
    apy_limb_t* res, const apy_limb_t* src0, const apy_limb_t* src1
)
{
    complex_product_two_limbs<1, 2, true>(src0, src1).store(res);
}

static APY_INLINE void complex_real_multiplication_1_1_2(
    apy_limb_t* res, const apy_limb_t* src0, const apy_limb_t* src1
)
{
    complex_product_two_limbs<1, 1, false>(src0, src1).store(res);
}

static APY_INLINE void complex_real_multiplication_1_2_2(
    apy_limb_t* res, const apy_limb_t* src0, const apy_limb_t* src1
)
{
    complex_product_two_limbs<1, 2, false>(src0, src1).store(res);
}

static APY_INLINE void complex_real_multiplication_2_1_2(
    apy_limb_t* res, const apy_limb_t* src0, const apy_limb_t* src1
)
{
    complex_product_two_limbs<2, 1, false>(src0, src1).store(res);
}

/* ********************************************************************************** *
 * *     Fixed-point iterator based arithmetic functions with multi-limb support    * *
 * ********************************************************************************** */

// (a + bi)(c + di) = (ac - bd) + (ad + bc)i. Initialize each component
// with its first product and accumulate the other directly at the result width.
// Both inputs must be disjoint from the destination.
static APY_INLINE void complex_fixed_point_product(
    const apy_limb_t* lhs,
    const apy_limb_t* rhs,
    apy_limb_t* dst,
    std::size_t lhs_limbs,
    std::size_t rhs_limbs,
    std::size_t dst_limbs
)
{
    APY_ASSERT(dst_limbs >= 3);
    const auto* b = lhs + lhs_limbs;
    const auto* d = rhs + rhs_limbs;
    auto* imag = dst + dst_limbs;
    signed_component_product(dst, dst_limbs, lhs, lhs_limbs, rhs, rhs_limbs);
    apy_signed_multiply_subtract(dst, dst_limbs, b, lhs_limbs, d, rhs_limbs);
    signed_component_product(imag, dst_limbs, lhs, lhs_limbs, d, rhs_limbs);
    apy_signed_multiply_add(imag, dst_limbs, b, lhs_limbs, rhs, rhs_limbs);
}

// (a + bi)c = ac + bci. Both components can be written directly.
static APY_INLINE void complex_real_fixed_point_product(
    const apy_limb_t* lhs,
    const apy_limb_t* rhs,
    apy_limb_t* dst,
    std::size_t lhs_limbs,
    std::size_t rhs_limbs,
    std::size_t dst_limbs
)
{
    signed_component_product(dst, dst_limbs, lhs, lhs_limbs, rhs, rhs_limbs);
    signed_component_product(
        dst + dst_limbs, dst_limbs, lhs + lhs_limbs, lhs_limbs, rhs, rhs_limbs
    );
}

//! Return a complex-valued multiplicative fold function
template <typename VECTOR_TYPE, typename SCRATCH_VEC>
static APY_INLINE std::function<
    void(typename VECTOR_TYPE::iterator, typename VECTOR_TYPE::const_iterator)>
fold_complex_multiply(
    std::size_t src_limbs, std::size_t acc_limbs, SCRATCH_VEC& scratch
)
{
    if (acc_limbs <= 1) {
        /* single limb specialization */
        return [](auto acc_it, auto src_it) {
            apy_limb_signed_t acc_real = acc_it[0];
            apy_limb_signed_t acc_imag = acc_it[1];
            apy_limb_signed_t src_real = src_it[0];
            apy_limb_signed_t src_imag = src_it[1];
            acc_it[0] = acc_real * src_real - acc_imag * src_imag;
            acc_it[1] = acc_imag * src_real + acc_real * src_imag;
        };
    } else {
        return [src_limbs, acc_limbs, &scratch](auto acc_it, auto src_it) {
            // The accumulator is both input and output. Finish both components
            // in scratch before overwriting either input component.
            const auto width = acc_limbs + src_limbs;
            auto* product = scratch.data();
            complex_fixed_point_product(
                &*acc_it, &*src_it, product, acc_limbs, src_limbs, width
            );
            std::copy_n(product, acc_limbs, acc_it);
            std::copy_n(product + width, acc_limbs, acc_it + acc_limbs);
        };
    }
}

// The complex and complex-by-real kernels share the same interleaved output.
// Specialize the RHS layout once rather than testing it for every term.
template <bool complex_rhs> struct ComplexInnerProduct {
    using It = apy_limb_t*;
    using CIt = APyBuffer<apy_limb_t>::vector_type::const_iterator;
    static constexpr std::size_t rhs_components = complex_rhs ? 2 : 1;

    explicit ComplexInnerProduct(
        const APyFixedSpec& src1_spec,
        const APyFixedSpec& src2_spec,
        const APyFixedSpec& dst_spec,
        const std::optional<APyFixedAccumulatorOption> acc_mode
    )
        : src1_limbs { bits_to_limbs(src1_spec.bits) }
        , src2_limbs { bits_to_limbs(src2_spec.bits) }
        , dst_limbs { bits_to_limbs(dst_spec.bits) }
        , acc_mode { acc_mode }
    {
        if (acc_mode) {
            APY_ASSERT(acc_mode->bits == dst_spec.bits);
            APY_ASSERT(acc_mode->int_bits == dst_spec.int_bits);
            product_bits = src1_spec.bits + src2_spec.bits + int(complex_rhs);
            const int product_int_bits
                = src1_spec.int_bits + src2_spec.int_bits + int(complex_rhs);
            product_left_shift = (dst_spec.bits - dst_spec.int_bits)
                - (product_bits - product_int_bits);
            product_limbs = bits_to_limbs(fixed_point_cast_bits(
                product_bits,
                product_int_bits,
                dst_spec.bits,
                dst_spec.int_bits,
                acc_mode->overflow
            ));
        }

        // Quantization may need more limbs than the destination can hold.
        const auto width = acc_mode ? product_limbs : dst_limbs;
        if (width == 1) {
            f = acc_mode ? &ComplexInnerProduct::inner_product_one_limb_quantized
                         : &ComplexInnerProduct::inner_product_one_limb;
        } else if (width == 2) {
            // Two wide operands cannot have an exact two-limb result.
            if (src1_limbs == 2) {
                select_two_limb_kernel<2, 1>();
            } else if (src2_limbs == 2) {
                select_two_limb_kernel<1, 2>();
            } else {
                select_two_limb_kernel<1, 1>();
            }
        } else if (acc_mode) {
            product = ScratchVector<apy_limb_t, 16>(2 * product_limbs);
            f = &ComplexInnerProduct::inner_product_quantized;
        } else {
            f = &ComplexInnerProduct::inner_product_mac;
        }
    }

    void operator()(
        CIt src1,
        CIt src2,
        It dst,
        std::size_t N,
        std::size_t M = 1,
        std::size_t DST_STEP = 1
    ) const
    {
        std::invoke(f, this, src1, src2, dst, N, M, DST_STEP);
    }

private:
    template <std::size_t m, std::size_t n> void select_two_limb_kernel()
    {
        f = acc_mode ? &ComplexInnerProduct::inner_product_two_limb_quantized<m, n>
                     : &ComplexInnerProduct::inner_product_two_limbs<m, n>;
    }

    void inner_product_one_limb(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        for (std::size_t m = 0; m < M; ++m) {
            const auto row = src1 + 2 * N * m;
            auto acc = dst + m * 2 * DST_STEP;
            std::fill_n(acc, 2, 0);
            for (std::size_t i = 0; i < N; ++i) {
                if constexpr (complex_rhs) {
                    const std::complex<apy_limb_signed_t> a(row[2 * i], row[2 * i + 1]);
                    const std::complex<apy_limb_signed_t> b(
                        src2[2 * i], src2[2 * i + 1]
                    );
                    const auto product = a * b;
                    acc[0] += product.real();
                    acc[1] += product.imag();
                } else {
                    const auto b = apy_limb_signed_t(src2[i]);
                    acc[0] += apy_limb_signed_t(row[2 * i]) * b;
                    acc[1] += apy_limb_signed_t(row[2 * i + 1]) * b;
                }
            }
        }
    }

    template <std::size_t lhs_width, std::size_t rhs_width>
    void inner_product_two_limbs(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        for (std::size_t m = 0; m < M; ++m) {
            const auto row = src1 + 2 * lhs_width * N * m;
            TwoLimbComplex acc {};
            for (std::size_t i = 0; i < N; ++i) {
                const auto term
                    = complex_product_two_limbs<lhs_width, rhs_width, complex_rhs>(
                        &row[2 * lhs_width * i], &src2[rhs_components * rhs_width * i]
                    );
                acc.real += term.real;
                acc.imag += term.imag;
            }
            acc.store(dst + m * 4 * DST_STEP);
        }
    }

    void inner_product_mac(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        for (std::size_t m = 0; m < M; ++m) {
            const auto row = src1 + m * N * 2 * src1_limbs;
            auto* real = dst + m * 2 * dst_limbs * DST_STEP;
            auto* imag = real + dst_limbs;
            std::fill_n(real, 2 * dst_limbs, 0);
            for (std::size_t i = 0; i < N; ++i) {
                const auto* a = &row[i * 2 * src1_limbs];
                const auto* b = a + src1_limbs;
                const auto* c = &src2[i * rhs_components * src2_limbs];
                apy_signed_multiply_add(real, dst_limbs, a, src1_limbs, c, src2_limbs);
                apy_signed_multiply_add(imag, dst_limbs, b, src1_limbs, c, src2_limbs);
                if constexpr (complex_rhs) {
                    const auto* d = c + src2_limbs;
                    apy_signed_multiply_subtract(
                        real, dst_limbs, b, src1_limbs, d, src2_limbs
                    );
                    apy_signed_multiply_add(
                        imag, dst_limbs, a, src1_limbs, d, src2_limbs
                    );
                }
            }
        }
    }

    // Round and overflow each combined component, not the partial products.
    template <typename Accumulate>
    APY_INLINE void accumulate_quantized(
        It acc,
        It term,
        std::size_t term_width,
        std::size_t acc_width,
        Accumulate accumulate
    ) const
    {
        for (std::size_t j = 0; j < 2; ++j) {
            accumulate(
                acc + j * acc_width, term + j * term_width, term_width, acc_width
            );
        }
    }

    void inner_product_one_limb_quantized(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        with_fixed_product_accumulator<LimbWidth::SINGLE_LIMB>(
            product_bits,
            product_left_shift,
            *acc_mode,
            [&](auto accumulate, auto finish) {
                for (std::size_t m = 0; m < M; ++m) {
                    const auto row = src1 + 2 * N * m;
                    apy_limb_t acc[2] {};
                    for (std::size_t i = 0; i < N; ++i) {
                        const auto* x = &row[2 * i];
                        const auto* y = &src2[rhs_components * i];
                        apy_limb_t term[] = { x[0] * y[0], x[1] * y[0] };
                        if constexpr (complex_rhs) {
                            term[0] -= x[1] * y[1];
                            term[1] += x[0] * y[1];
                        }
                        accumulate_quantized(acc, term, 1, 1, accumulate);
                    }
                    finish(acc, acc + 1);
                    finish(acc + 1, acc + 2);
                    std::copy_n(acc, 2, dst + m * 2 * DST_STEP);
                }
            }
        );
    }

    template <std::size_t lhs_width, std::size_t rhs_width>
    void inner_product_two_limb_quantized(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        with_fixed_product_accumulator<LimbWidth::DOUBLE_LIMB>(
            product_bits,
            product_left_shift,
            *acc_mode,
            [&](auto accumulate, auto finish) {
                for (std::size_t m = 0; m < M; ++m) {
                    const auto row = src1 + 2 * lhs_width * N * m;
                    apy_limb_t acc[4] {};
                    for (std::size_t i = 0; i < N; ++i) {
                        apy_limb_t term[4];
                        complex_product_two_limbs<lhs_width, rhs_width, complex_rhs>(
                            &row[2 * lhs_width * i],
                            &src2[rhs_components * rhs_width * i]
                        )
                            .store(term);
                        accumulate_quantized(acc, term, 2, dst_limbs, accumulate);
                    }
                    finish(acc, acc + dst_limbs);
                    finish(acc + dst_limbs, acc + 2 * dst_limbs);
                    std::copy_n(acc, 2 * dst_limbs, dst + m * 2 * dst_limbs * DST_STEP);
                }
            }
        );
    }

    void inner_product_quantized(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        with_fixed_product_accumulator<LimbWidth::MULTI_LIMB>(
            product_bits,
            product_left_shift,
            *acc_mode,
            [&](auto accumulate, auto finish) {
                for (std::size_t m = 0; m < M; ++m) {
                    const auto row = src1 + m * N * 2 * src1_limbs;
                    auto* acc = dst + m * 2 * dst_limbs * DST_STEP;
                    std::fill_n(acc, 2 * dst_limbs, 0);
                    for (std::size_t i = 0; i < N; ++i) {
                        const auto* a = &row[i * 2 * src1_limbs];
                        const auto* c = &src2[i * rhs_components * src2_limbs];
                        if constexpr (complex_rhs) {
                            complex_fixed_point_product(
                                a,
                                c,
                                product.data(),
                                src1_limbs,
                                src2_limbs,
                                product_limbs
                            );
                        } else {
                            complex_real_fixed_point_product(
                                a,
                                c,
                                product.data(),
                                src1_limbs,
                                src2_limbs,
                                product_limbs
                            );
                        }
                        accumulate_quantized(
                            acc, product.data(), product_limbs, dst_limbs, accumulate
                        );
                    }
                    finish(acc, acc + dst_limbs);
                    finish(acc + dst_limbs, acc + 2 * dst_limbs);
                }
            }
        );
    }

    void (ComplexInnerProduct::*f)(
        CIt, CIt, It, std::size_t, std::size_t, std::size_t
    ) const;
    std::size_t src1_limbs, src2_limbs, dst_limbs, product_limbs = 0;
    std::optional<APyFixedAccumulatorOption> acc_mode;
    int product_bits = 0, product_left_shift = 0;
    mutable ScratchVector<apy_limb_t, 16> product;
};

using ComplexFixedPointInnerProduct = ComplexInnerProduct<true>;
using ComplexRealFixedPointInnerProduct = ComplexInnerProduct<false>;

#ifdef APY_HAVE_WIDE_LIMB
// div_bits = lhs.bits() + 2 * rhs.bits() + 1 fits in two limbs, so each
// denominator component fits in one limb. The quotient may need one or two.
struct WideComplexDenominator {
    apy_wide_limb_signed_t real, imag, norm;
    int bits;

    WideComplexDenominator(const apy_limb_t* rhs, int rhs_bits)
        : real(apy_limb_signed_t(rhs[0]))
        , imag(apy_limb_signed_t(rhs[1]))
        , norm(real * real + imag * imag)
        , bits(rhs_bits)
    {
        APY_ASSERT(unsigned(bits) <= APY_LIMB_SIZE_BITS);
    }
};

static APY_INLINE void complex_divide_wide(
    apy_limb_t* dst,
    std::size_t dst_limbs,
    apy_wide_limb_signed_t lhs_real,
    apy_wide_limb_signed_t lhs_imag,
    const WideComplexDenominator& rhs
)
{
    const auto real = fixed_divide_wide(
        lhs_real * rhs.real + lhs_imag * rhs.imag, rhs.norm, rhs.bits
    );
    const auto imag = fixed_divide_wide(
        lhs_imag * rhs.real - lhs_real * rhs.imag, rhs.norm, rhs.bits
    );
    if (dst_limbs == 1) {
        dst[0] = apy_limb_t(real);
        dst[1] = apy_limb_t(imag);
    } else {
        apy_store_two(dst, real);
        apy_store_two(dst + 2, imag);
    }
}

static APY_INLINE void complex_divide_wide(
    apy_limb_t* dst,
    std::size_t dst_limbs,
    apy_wide_limb_signed_t lhs_real,
    apy_wide_limb_signed_t lhs_imag,
    const apy_limb_t* rhs,
    int rhs_bits
)
{
    complex_divide_wide(dst, dst_limbs, lhs_real, lhs_imag, { rhs, rhs_bits });
}
#endif

struct PreparedComplexDenominator {
    std::size_t limbs;
    APyDivInverse inverse;
};

//! Prepare c^2 + d^2 in den_imm for preinverted division. One- and two-limb
//! divisors use the normalized limbs in the inverse itself.
template <typename RANDOM_ACCESS_ITERATOR_IN, typename RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE PreparedComplexDenominator prepare_complex_denominator(
    RANDOM_ACCESS_ITERATOR_IN src2,
    std::size_t src2_limbs,
    RANDOM_ACCESS_ITERATOR_INOUT den_imm,
    RANDOM_ACCESS_ITERATOR_INOUT prod_imm
)
{
    apy_signed_square(&*den_imm, &*src2, src2_limbs);
    apy_signed_square(&*prod_imm, &src2[src2_limbs], src2_limbs);
    apy_inplace_iterator_addition_same_length(
        den_imm, den_imm + 2 * src2_limbs, prod_imm
    );
    const auto limbs = significant_limbs(den_imm, den_imm + 2 * src2_limbs);
    return { limbs, APyDivInverse::prepare_inplace(&*den_imm, limbs) };
}

//! Iterator-based multi-limb two's complement complex-valued fixed-point
//! division. The scratch vector `prod_imm` must have space for
//! at least `2 + 2 * src1_limbs + 2 * src2_limbs` limbs.
//! Scratch and destination must be disjoint.
//! If prepared is supplied, den_imm must contain its matching prepared limbs.
template <
    typename RANDOM_ACCESS_ITERATOR_IN1,
    typename RANDOM_ACCESS_ITERATOR_IN2,
    typename RANDOM_ACCESS_ITERATOR_OUT,
    typename RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void complex_fixed_point_division(
    RANDOM_ACCESS_ITERATOR_IN1 src1,
    RANDOM_ACCESS_ITERATOR_IN2 src2,
    RANDOM_ACCESS_ITERATOR_OUT dst,
    std::size_t src1_limbs,
    std::size_t src2_limbs,
    std::size_t dst_limbs,
    std::size_t src2_bits,
    std::size_t div_limbs,
    RANDOM_ACCESS_ITERATOR_INOUT prod_imm,
    RANDOM_ACCESS_ITERATOR_INOUT den_imm,
    RANDOM_ACCESS_ITERATOR_INOUT num_imm,
    RANDOM_ACCESS_ITERATOR_INOUT qte_imm,
    const PreparedComplexDenominator* prepared = nullptr
)
{
    const auto denominator = prepared
        ? *prepared
        : prepare_complex_denominator(src2, src2_limbs, den_imm, prod_imm);

    // Both divisions write only this many quotient limbs. When reusing scratch
    // across array elements, a smaller previous denominator may have written more.
    const auto quotient_limbs = div_limbs - denominator.limbs + 1;
    if (quotient_limbs < dst_limbs) {
        std::fill(qte_imm + quotient_limbs, qte_imm + dst_limbs, apy_limb_t(0));
    }

    /*                                          ac + bd
     * Compute the real part of the quotient: -----------
     *                                         c^2 + d^2
     */
    std::size_t prod_len = src1_limbs + src2_limbs + 1;
    signed_component_product(
        &*prod_imm, prod_len, &*src1, src1_limbs, &*src2, src2_limbs
    );
    signed_component_product(
        &prod_imm[prod_len],
        prod_len,
        &src1[src1_limbs],
        src1_limbs,
        &src2[src2_limbs],
        src2_limbs
    );

    apy_inplace_iterator_addition_same_length(
        prod_imm, prod_imm + prod_len, prod_imm + prod_len
    );
    bool real_negative = limb_vector_is_negative(prod_imm, prod_imm + prod_len);
    if (real_negative) {
        limb_vector_negate(prod_imm, prod_imm + div_limbs, num_imm);
    } else {
        std::copy(prod_imm, prod_imm + div_limbs, num_imm);
    }
    limb_vector_lsl(num_imm, num_imm + div_limbs, src2_bits);

    apy_unsigned_division_preinverted(
        qte_imm,                     // Quotient
        num_imm,                     // Numerator
        num_imm + div_limbs,         // Numerator end
        den_imm,                     // Denominator
        den_imm + denominator.limbs, // Denominator end
        &denominator.inverse
    );

    if (real_negative) {
        limb_vector_negate(qte_imm, qte_imm + dst_limbs, dst);
    } else {
        std::copy_n(qte_imm, dst_limbs, dst);
    }

    /*                                               bc - ad
     * Compute the imaginary part of the quotient: -----------
     *                                              c^2 + d^2
     */
    signed_component_product(
        &*prod_imm, prod_len, &src1[src1_limbs], src1_limbs, &*src2, src2_limbs
    );
    signed_component_product(
        &prod_imm[prod_len], prod_len, &*src1, src1_limbs, &src2[src2_limbs], src2_limbs
    );

    apy_inplace_subtraction_same_length(
        prod_imm, prod_imm + prod_len, prod_imm + prod_len
    );
    bool imag_negative = limb_vector_is_negative(prod_imm, prod_imm + prod_len);
    if (imag_negative) {
        limb_vector_negate(prod_imm, prod_imm + div_limbs, num_imm);
    } else {
        std::copy(prod_imm, prod_imm + div_limbs, num_imm);
    }
    limb_vector_lsl(num_imm, num_imm + div_limbs, src2_bits);

    apy_unsigned_division_preinverted(
        qte_imm,                     // Quotient
        num_imm,                     // Numerator
        num_imm + div_limbs,         // Numerator end
        den_imm,                     // Denominator
        den_imm + denominator.limbs, // Denominator end
        &denominator.inverse
    );

    if (imag_negative) {
        limb_vector_negate(qte_imm, qte_imm + dst_limbs, dst + dst_limbs);
    } else {
        std::copy_n(qte_imm, dst_limbs, dst + dst_limbs);
    }
}

template <typename RANDOM_ACCESS_IT> struct ComplexFixedPointToDouble {
    FixedPointToDouble<RANDOM_ACCESS_IT> converter;
    std::size_t n_limbs;
    ComplexFixedPointToDouble(const APyFixedSpec& spec)
        : converter(spec)
        , n_limbs { bits_to_limbs(spec.bits) }
    {
    }
    std::complex<double> operator()(RANDOM_ACCESS_IT begin, RANDOM_ACCESS_IT) const
    {
        return std::complex<double>(
            converter(begin + 0 * n_limbs, begin + 1 * n_limbs),
            converter(begin + 1 * n_limbs, begin + 2 * n_limbs)
        );
    }
};

static APY_INLINE void conjugate_element(
    const apy_limb_t* src, apy_limb_t* dst, std::size_t src_limbs, std::size_t dst_limbs
)
{
    limb_vector_copy_n_sign_extend(src, src_limbs, dst, dst_limbs);
    auto src_im = src + src_limbs;
    auto dst_im = dst + dst_limbs;
    if (src_limbs == dst_limbs) {
        limb_vector_negate(src_im, src_im + src_limbs, dst_im);
    } else {
        limb_vector_copy_n_sign_extend(src_im, src_limbs, dst_im, dst_limbs);
        limb_vector_negate_inplace(dst_im, dst_im + dst_limbs);
    }
}
