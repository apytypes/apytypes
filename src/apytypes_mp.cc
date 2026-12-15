/* For std::size_t */
#include <cassert>
#include <cstddef>
#include <cstring>

#include "apytypes_intrinsics.h"
#include "apytypes_mp.h"

// Shift
apy_limb_t apy_inplace_left_shift(
    apy_limb_t* dest, const std::size_t limbs, const unsigned int shift_amount
)
{
    APY_ASSERT(limbs > 0);
    APY_ASSERT(shift_amount > 0);
    APY_ASSERT(shift_amount < APY_LIMB_SIZE_BITS);

    const unsigned int overlap = APY_LIMB_SIZE_BITS - shift_amount;
    std::size_t n = limbs - 1;
    apy_limb_t high_limb = dest[n];
    const apy_limb_t retval = high_limb >> overlap;
    apy_limb_t low_limb = (high_limb << shift_amount);
    for (; n > 0; n--) {
        high_limb = dest[n - 1];
        dest[n] = low_limb | (high_limb >> overlap);
        low_limb = (high_limb << shift_amount);
    }
    dest[0] = low_limb;

    return retval;
}

apy_limb_t apy_inplace_right_shift(
    apy_limb_t* dest, const std::size_t limbs, const unsigned int shift_amount
)
{
    APY_ASSERT(limbs > 0);
    APY_ASSERT(shift_amount > 0);
    APY_ASSERT(shift_amount < APY_LIMB_SIZE_BITS);

    const unsigned int overlap = APY_LIMB_SIZE_BITS - shift_amount;
    apy_limb_t low_limb = dest[0];
    const apy_limb_t retval = (low_limb << overlap);
    apy_limb_t high_limb = low_limb >> shift_amount;
    for (std::size_t n = 1; n < limbs; n++) {
        low_limb = dest[n];
        dest[n - 1] = high_limb | (low_limb << overlap);
        high_limb = low_limb >> shift_amount;
    }
    dest[limbs - 1] = high_limb;

    return retval;
}

apy_limb_t apy_left_shift(
    apy_limb_t* dest,
    const apy_limb_t* src,
    const std::size_t limbs,
    const unsigned int shift_amount
)
{
    APY_ASSERT(limbs > 0);
    APY_ASSERT(shift_amount > 0);
    APY_ASSERT(shift_amount < APY_LIMB_SIZE_BITS);

    const unsigned int overlap = APY_LIMB_SIZE_BITS - shift_amount;
    std::size_t n = limbs - 1;
    apy_limb_t high_limb = src[n];
    const apy_limb_t retval = high_limb >> overlap;
    apy_limb_t low_limb = (high_limb << shift_amount);

    for (; n > 0; n--) {
        high_limb = src[n - 1];
        dest[n] = low_limb | (high_limb >> overlap);
        low_limb = (high_limb << shift_amount);
    }
    dest[0] = low_limb;

    return retval;
}

/* Currently unused. Remove?
apy_limb_t apy_rshift(
    apy_limb_t* dest,
    const apy_limb_t* src,
    const std::size_t limbs,
    const unsigned int shift_amount
)
{
    APY_ASSERT(limbs > 0);
    APY_ASSERT(shift_amount > 0);
    APY_ASSERT(shift_amount < APY_LIMB_SIZE_BITS);

    const unsigned int overlap = APY_LIMB_SIZE_BITS - shift_amount;
    apy_limb_t low_limb = *src++;
    const apy_limb_t retval = (low_limb << overlap);
    apy_limb_t high_limb = low_limb >> shift_amount;
    std::size_t n = limbs;

    // TODO: Rewrite as for-loop?
    while (--n != 0) {
        low_limb = *src++;
        *dest++ = high_limb | (low_limb << overlap);
        high_limb = low_limb >> shift_amount;
    }
    *dest = high_limb;

    return retval;
}
*/

// Multiplication

apy_limb_t apy_submul_single_limb(
    apy_limb_t* dest, const apy_limb_t* src0, std::size_t limbs, apy_limb_t src1
)
{
    APY_ASSERT(limbs > 0);

    // TODO: Rewrite to use __int128 on supported architectures
    auto [carry, subtrahend] = long_unsigned_mult(src0[0], src1);
    subtrahend = dest[0] - subtrahend;
    carry += (subtrahend > dest[0]);
    dest[0] = subtrahend;
    for (std::size_t i = 1; i < limbs; i++) {
        carry = apy_mul_add_with_carry(src0[i], src1, carry, &subtrahend);
        subtrahend = dest[i] - subtrahend;
        carry += (subtrahend > dest[i]);
        dest[i] = subtrahend;
    }

    return carry;
}

// A full-precision fixed-point result sometimes needs m+n-1 limbs rather
// than m+n. In that case only the final carry falls outside the destination.
template <bool store_high>
static APY_INLINE apy_limb_t unsigned_product(
    apy_limb_t* dest,
    const apy_limb_t* src0,
    const std::size_t src0_limbs,
    const apy_limb_t* src1,
    const std::size_t src1_limbs
)
{
    APY_ASSERT(src0_limbs >= src1_limbs);
    APY_ASSERT(src1_limbs > 0);

#if COMPILER_LIMB_SIZE == 32 || defined(__SIZEOF_INT128__)
#if COMPILER_LIMB_SIZE == 32
    using wide_t = std::uint64_t;
#else
    using wide_t = unsigned __int128;
#endif
    // The first row initializes the destination; later rows add to it.
    wide_t carry = 0;
    const wide_t first_rhs = src1[0];
    for (std::size_t j = 0; j < src0_limbs; j++) {
        const wide_t acc = src0[j] * first_rhs + carry;
        dest[j] = apy_limb_t(acc);
        carry = acc >> COMPILER_LIMB_SIZE;
    }
    if (store_high || src1_limbs > 1) {
        dest[src0_limbs] = apy_limb_t(carry);
    }

    for (std::size_t i = 1; i < src1_limbs; i++) {
        carry = 0;
        const wide_t rhs = src1[i];
        for (std::size_t j = 0; j < src0_limbs; j++) {
            const wide_t acc = src0[j] * rhs + dest[i + j] + carry;
            dest[i + j] = apy_limb_t(acc);
            carry = acc >> COMPILER_LIMB_SIZE;
        }
        if (store_high || i + 1 < src1_limbs) {
            dest[i + src0_limbs] = apy_limb_t(carry);
        }
    }
#else
    // Fallback for 64-bit limbs on compilers
    // without __int128 support.
    apy_limb_t carry = apy_mul_add_with_carry(src0[0], src1[0], 0, &dest[0]);
    for (std::size_t i = 1; i < src0_limbs; i++) {
        carry = apy_mul_add_with_carry(src0[i], src1[0], carry, &dest[i]);
    }

    if (store_high || src1_limbs > 1) {
        dest[src0_limbs] = carry;
    }

    for (std::size_t i = 1; i < src1_limbs; i++) {
        carry = apy_mul_add_accumulate(&dest[i], src0[0], src1[i], 0);
        for (std::size_t j = 1; j < src0_limbs; j++) {
            carry = apy_mul_add_accumulate(&dest[i + j], src0[j], src1[i], carry);
        }

        if (store_high || i + 1 < src1_limbs) {
            dest[i + src0_limbs] = carry;
        }
    }
#endif

    return apy_limb_t(carry);
}

apy_limb_t apy_unsigned_multiplication(
    apy_limb_t* dst,
    const apy_limb_t* lhs,
    std::size_t m,
    const apy_limb_t* rhs,
    std::size_t n
)
{
    return unsigned_product<true>(dst, lhs, m, rhs, n);
}

void apy_signed_multiplication(
    apy_limb_t* dst,
    std::size_t limbs,
    const apy_limb_t* lhs,
    std::size_t m,
    const apy_limb_t* rhs,
    std::size_t n
)
{
    APY_ASSERT(m >= n && n > 0);
    APY_ASSERT(limbs == m + n || limbs == m + n - 1);
    if (limbs == m + n) {
        unsigned_product<true>(dst, lhs, m, rhs, n);
    } else {
        unsigned_product<false>(dst, lhs, m, rhs, n);
    }

    // Signed lhs = unsigned lhs - sign(lhs) * B^m, where B is the limb radix.
    // The sign(lhs)*sign(rhs)*B^(m+n) term is outside the destination.
    if (apy_limb_signed_t(lhs[m - 1]) < 0 && m < limbs) {
        apy_inplace_subtraction_same_length(dst + m, dst + limbs, rhs);
    }
    if (apy_limb_signed_t(rhs[n - 1]) < 0 && n < limbs) {
        apy_inplace_subtraction_same_length(dst + n, dst + limbs, lhs);
    }
}

apy_limb_t apy_unsigned_square(
    apy_limb_t* dest, const apy_limb_t* src, const std::size_t src_limbs
)
{
    APY_ASSERT(src_limbs > 0);

    // Zero the output buffer
    std::memset(dest, 0, 2 * src_limbs * sizeof(*dest));

#if COMPILER_LIMB_SIZE == 64 && defined(__SIZEOF_INT128__)

    // Phase 1: accumulate upper-triangle products for i < j.
    for (std::size_t i = 0; i < src_limbs - 1; i++) {
        unsigned __int128 carry = 0;
        const unsigned __int128 lhs = src[i];

        for (std::size_t j = i + 1; j < src_limbs; j++) {
            const unsigned __int128 acc
                = lhs * (unsigned __int128)src[j] + dest[i + j] + carry;
            dest[i + j] = (apy_limb_t)acc;
            carry = acc >> COMPILER_LIMB_SIZE;
        }
        for (std::size_t k = i + src_limbs; carry && k < 2 * src_limbs; k++) {
            const unsigned __int128 acc = (unsigned __int128)dest[k] + carry;
            dest[k] = (apy_limb_t)acc;
            carry = acc >> COMPILER_LIMB_SIZE;
        }
    }

    // Phase 2: double the cross-term sum.
    apy_inplace_left_shift(dest, 2 * src_limbs, 1);

    // Phase 3: add diagonal terms src[i]^2 at dest[2i..2i+1].
    unsigned __int128 add_carry = 0;
    for (std::size_t i = 0; i < src_limbs; i++) {
        const unsigned __int128 sq = (unsigned __int128)src[i] * src[i];
        const unsigned __int128 acc0
            = (unsigned __int128)dest[2 * i] + (apy_limb_t)sq + add_carry;
        dest[2 * i] = (apy_limb_t)acc0;
        const unsigned __int128 acc1 = (unsigned __int128)dest[2 * i + 1]
            + (apy_limb_t)(sq >> COMPILER_LIMB_SIZE) + (acc0 >> COMPILER_LIMB_SIZE);
        dest[2 * i + 1] = (apy_limb_t)acc1;
        add_carry = acc1 >> COMPILER_LIMB_SIZE;
    }

#elif COMPILER_LIMB_SIZE == 32
    // Phase 1: accumulate upper-triangle products for i < j.
    for (std::size_t i = 0; i < src_limbs - 1; i++) {
        std::uint64_t carry = 0;
        const std::uint64_t lhs = src[i];

        for (std::size_t j = i + 1; j < src_limbs; j++) {
            const std::uint64_t acc = lhs * (std::uint64_t)src[j] + dest[i + j] + carry;
            dest[i + j] = (apy_limb_t)acc;
            carry = acc >> COMPILER_LIMB_SIZE;
        }
        for (std::size_t k = i + src_limbs; carry && k < 2 * src_limbs; k++) {
            const std::uint64_t acc = (std::uint64_t)dest[k] + carry;
            dest[k] = (apy_limb_t)acc;
            carry = acc >> COMPILER_LIMB_SIZE;
        }
    }

    // Phase 2: double the cross-term sum.
    apy_inplace_left_shift(dest, 2 * src_limbs, 1);

    // Phase 3: add diagonal terms src[i]^2 at dest[2i..2i+1].
    std::uint64_t add_carry = 0;
    for (std::size_t i = 0; i < src_limbs; i++) {
        const std::uint64_t sq = (std::uint64_t)src[i] * src[i];
        const std::uint64_t acc0
            = (std::uint64_t)dest[2 * i] + (apy_limb_t)sq + add_carry;
        dest[2 * i] = (apy_limb_t)acc0;
        const std::uint64_t acc1 = (std::uint64_t)dest[2 * i + 1]
            + (apy_limb_t)(sq >> COMPILER_LIMB_SIZE) + (acc0 >> COMPILER_LIMB_SIZE);
        dest[2 * i + 1] = (apy_limb_t)acc1;
        add_carry = acc1 >> COMPILER_LIMB_SIZE;
    }

#else

    // Phase 1: Accumulate upper-triangle products src[i]*src[j] for i < j.
    // Each cross term src[i]*src[j] == src[j]*src[i], so computing it once and
    // doubling in Phase 2 halves the number of multiplications vs. naive squaring.
    for (std::size_t i = 0; i < src_limbs - 1; i++) {
        apy_limb_t carry = 0;
        for (std::size_t j = i + 1; j < src_limbs; j++) {
            carry = apy_mul_add_accumulate(&dest[i + j], src[i], src[j], carry);
        }
        // Propagate the carry left over from the j-loop
        for (std::size_t k = i + src_limbs; carry && k < 2 * src_limbs; k++) {
            dest[k] += carry;
            carry = (dest[k] < carry);
        }
    }

    // Phase 2: Double the cross-term sum (left-shift by 1 bit)
    apy_inplace_left_shift(dest, 2 * src_limbs, 1);

    // Phase 3: Add the diagonal terms src[i]^2 at positions dest[2i..2i+1]
    apy_limb_t add_carry = 0;
    for (std::size_t i = 0; i < src_limbs; i++) {
        auto [ph, pl] = long_unsigned_mult(src[i], src[i]);

        pl += add_carry;
        apy_limb_t c = (pl < add_carry);
        pl += dest[2 * i];
        c += (pl < dest[2 * i]);
        dest[2 * i] = pl;

        ph += c;
        add_carry = (ph < c);
        ph += dest[2 * i + 1];
        add_carry += (ph < dest[2 * i + 1]);
        dest[2 * i + 1] = ph;
    }
#endif

    return dest[2 * src_limbs - 1];
}

//! Utility function to avoid automatic promotion to signed int in case apy_limb_t
//! is smaller than int.
//! Should rarely happen, but better safe than sorry...
inline apy_limb_t apy_limb_multiplication(apy_limb_t src0, apy_limb_t src1)
{
    static_assert(
        APY_LIMB_SIZE_BYTES >= sizeof(int),
        "You are trying to build APyTypes on a platform which has default types that "
        "are not currently supported. Please open an issue at "
        "https://github.com/apytypes/apytypes/issues with information about the "
        "platform and we will be happy to add support for it."
    );
    return src0 * src1;
}

/* The 3/2 inverse is defined as

    inverse = floor( (B^3-1) / (B norm_denominator_1 + norm_denominator_0)) - B
*/
void APyDivInverse::compute_3by2_inverse()
{
    static_assert(
        sizeof(unsigned) * 2 >= APY_LIMB_SIZE_BYTES,
        "You are trying to build APyTypes on a platform which has default types that "
        "are not currently supported. Please open an issue at "
        "https://github.com/apytypes/apytypes/issues with information about the "
        "platform and we will be happy to add support for it."
    );
    /* For notation, let b denote the half-limb base, so that B = b^2.
        Split norm_denominator_1 = b norm_denominator_1_high + norm_denominator_1_low.
     */
    unsigned norm_denominator_1_low = norm_denominator_1 & APY_LOWER_LIMB_MASK;
    unsigned norm_denominator_1_high = norm_denominator_1 >> APY_HALF_LIMB_SIZE_BITS;

    /* Approximation of the high half of quotient. Differs from the 2/1
        inverse of the half limb norm_denominator_1_high, since we have already
       subtracted norm_denominator_0. */
    unsigned quotient_high_approx
        = (norm_denominator_1 ^ APY_NUMBER_MASK) / norm_denominator_1_high;

    /* Adjust to get a half-limb 3/2 inverse, i.e., we want

        quotient_high_approx' = floor( (b^3 - 1) / u) - b
                              = floor ((b^3 - b u - 1) / u
                              = floor( (b (~u) + b-1) / u),

        and the remainder

        remainder = b (~u) + b-1 - quotient_high_approx (b norm_denominator_1_high +
       norm_denominator_1_low) = b (~u - quotient_high_approx norm_denominator_1_high) +
                    b-1 - quotient_high_approx norm_denominator_1_low

        Subtraction of quotient_high_approx norm_denominator_1_low may underflow, which
       implies adjustments. But by normalization, 2 u >= B > quotient_high_approx
       norm_denominator_1_low, so we need to adjust by at most 2.
    */

    apy_limb_t remainder
        = ((~norm_denominator_1
            - (apy_limb_t)quotient_high_approx * norm_denominator_1_high)
           << APY_HALF_LIMB_SIZE_BITS)
        | APY_LOWER_LIMB_MASK;

    apy_limb_t p = (apy_limb_t)quotient_high_approx * norm_denominator_1_low;
    /* Adjustment steps taken from udiv_qrnnd_c */
    if (remainder < p) {
        quotient_high_approx--;
        remainder += norm_denominator_1;
        if (remainder >= norm_denominator_1) /* i.e. we didn't get carry when adding to
                                                remainder */
            if (remainder < p) {
                quotient_high_approx--;
                remainder += norm_denominator_1;
            }
    }
    remainder -= p;

    /* Low half of the quotient is

        quotient_low = floor ( (b remainder + b-1) / norm_denominator_1).

        This is a 3/2 division (on half-limbs), for which quotient_high_approx is a
        suitable inverse. */

    p = (remainder >> APY_HALF_LIMB_SIZE_BITS) * quotient_high_approx + remainder;
    /* Unlike full-limb 3/2, we can add 1 without overflow. For this to
        work, it is essential that quotient_low is a full apy_limb_t. */
    apy_limb_t quotient_low = (p >> APY_HALF_LIMB_SIZE_BITS) + 1;

    /* By the 3/2 trick, we don't need the high half limb. */
    remainder = (remainder << APY_HALF_LIMB_SIZE_BITS) + APY_LOWER_LIMB_MASK
        - apy_limb_multiplication(quotient_low, norm_denominator_1);

    if (remainder >= (APY_NUMBER_MASK & (p << APY_HALF_LIMB_SIZE_BITS))) {
        quotient_low--;
        remainder += norm_denominator_1;
    }
    apy_limb_t tmp_inverse
        = ((apy_limb_t)quotient_high_approx << APY_HALF_LIMB_SIZE_BITS) + quotient_low;
    if (remainder >= norm_denominator_1) {
        tmp_inverse++;
        remainder -= norm_denominator_1;
    }

    /* Now m is the 2/1 inverse of norm_denominator_1. If norm_denominator_0 > 0, adjust
       it to become a 3/2 inverse. */
    if (norm_denominator_0 > 0) {
        remainder = ~remainder;
        remainder += norm_denominator_0;
        if (remainder < norm_denominator_0) {
            tmp_inverse--;
            if (remainder >= norm_denominator_1) {
                tmp_inverse--;
                remainder -= norm_denominator_1;
            }
            remainder -= norm_denominator_1;
        }
        auto [prod_high, prod_low]
            = long_unsigned_mult(norm_denominator_0, tmp_inverse);
        remainder += prod_high;
        if (remainder < prod_high) {
            tmp_inverse--;
            tmp_inverse
                -= ((remainder > norm_denominator_1)
                    | ((remainder == norm_denominator_1)
                       & (prod_low > norm_denominator_0)));
        }
    }

    inverse = tmp_inverse;
}

APyDivInverse::APyDivInverse(
    const apy_limb_t* denominator, const std::size_t denominator_limbs
)
{
    APY_ASSERT(denominator_limbs > 0);
    switch (denominator_limbs) {
    case 1:
        APY_ASSERT(denominator[0] > 0);
        norm_shift = leading_zeros(denominator[0]);
        norm_denominator_1 = denominator[0] << norm_shift;
        norm_denominator_0 = 0;
        break;
    case 2:
        norm_denominator_1 = denominator[1];
        norm_denominator_0 = denominator[0];
        APY_ASSERT(norm_denominator_1 > 0);
        norm_shift = leading_zeros(norm_denominator_1);
        if (norm_shift > 0) {
            norm_denominator_1 = (norm_denominator_1 << norm_shift)
                | (norm_denominator_0 >> (APY_LIMB_SIZE_BITS - norm_shift));
            norm_denominator_0 <<= norm_shift;
        }
        break;
    default:
        norm_denominator_1 = denominator[denominator_limbs - 1];
        norm_denominator_0 = denominator[denominator_limbs - 2];
        APY_ASSERT(norm_denominator_1 > 0);
        norm_shift = leading_zeros(norm_denominator_1);
        if (norm_shift > 0) {
            norm_denominator_1 = (norm_denominator_1 << norm_shift)
                | (norm_denominator_0 >> (APY_LIMB_SIZE_BITS - norm_shift));
            norm_denominator_0 = (norm_denominator_0 << norm_shift)
                | (denominator[denominator_limbs - 3]
                   >> (APY_LIMB_SIZE_BITS - norm_shift));
        }
    }
    compute_3by2_inverse();
}

apy_limb_t apy_division_single_limb_preinverted(
    apy_limb_t* quotient,
    const apy_limb_t* numerator,
    const std::size_t numerator_limbs,
    const APyDivInverse* inv
)
{
    APY_ASSERT(quotient != NULL);

    apy_limb_t remainder;

    // Normalize numerator
    if (inv->norm_shift > 0) {
        /* Shift, reusing quotient area. */
        remainder
            = apy_left_shift(quotient, numerator, numerator_limbs, inv->norm_shift);
        numerator = quotient;
    } else {
        remainder = 0;
    }

    for (apy_size_t limbs = numerator_limbs - 1; limbs >= 0; limbs--) {
        auto [quotient_high, quotient_low]
            = long_unsigned_mult(remainder, inv->inverse);
        /* Compute [quotient_high, quotient_low] += [remainder + 1, numerator[limbs] */
        apy_limb_t carry;
        add_single_limbs_with_carry(
            quotient_low, numerator[limbs], &quotient_low, 0, &carry
        );
        add_single_limbs_with_carry(
            quotient_high, remainder, &quotient_high, carry, &carry
        );
        quotient_high++;

        remainder = numerator[limbs]
            - apy_limb_multiplication(quotient_high, inv->norm_denominator_1);
        apy_limb_t mask
            = -(apy_limb_t)(remainder > quotient_low); /* both > and >= are OK */
        quotient_high += mask;
        remainder += mask & inv->norm_denominator_1;
        if (remainder >= inv->norm_denominator_1) {
            remainder -= inv->norm_denominator_1;
            quotient_high++;
        }

        quotient[limbs] = quotient_high;
    }

    // Denormalize numerator back and return
    return remainder >> inv->norm_shift;
}

apy_limb_t apy_division_3by2(
    apy_limb_t* remainder_1,
    apy_limb_t* remainder_0,
    const apy_limb_t numerator_tmp,
    const APyDivInverse* inv
)
{
    auto [quotient_high, quotient_low] = long_unsigned_mult(*remainder_1, inv->inverse);
    /* Compute [quotient_high, quotient_low] += [remainder_1, remainder_0] */
    apy_limb_t carry;
    add_single_limbs_with_carry(quotient_low, *remainder_0, &quotient_low, 0, &carry);
    add_single_limbs_with_carry(
        quotient_high, *remainder_1, &quotient_high, carry, &carry
    );

    /* Compute the two most significant limbs of limbs - quotient_high'd */
    *remainder_1 = *remainder_0
        - apy_limb_multiplication((inv->norm_denominator_1), quotient_high);

    /* Compute [remainder_1, remainder_0] = [remainder_1, numerator_tmp] -
     * [inv->norm_denominator_1, inv->norm_denominator_0] */
    sub_single_limbs_with_carry(
        numerator_tmp, inv->norm_denominator_0, remainder_0, 0, &carry
    );
    sub_single_limbs_with_carry(
        *remainder_1, inv->norm_denominator_1, remainder_1, carry, &carry
    );

    auto [t_high, t_low] = long_unsigned_mult(inv->norm_denominator_0, quotient_high);

    /* Compute [remainder_1, remainder_0] -= [t_high, t_low] */
    sub_single_limbs_with_carry(*remainder_0, t_low, remainder_0, 0, &carry);
    sub_single_limbs_with_carry(*remainder_1, t_high, remainder_1, carry, &carry);

    (quotient_high)++;

    /* Conditionally adjust quotient_tmp and the remainders */
    apy_limb_t mask = -(apy_limb_t)(*remainder_1 >= quotient_low);
    quotient_high += mask;

    /* Compute [remainder_1, remainder_0] += [inv->norm_denominator_1,
     * inv->norm_denominator_0], if mask */
    add_single_limbs_with_carry(
        *remainder_0, mask & inv->norm_denominator_0, remainder_0, 0, &carry
    );
    add_single_limbs_with_carry(
        *remainder_1, mask & inv->norm_denominator_1, remainder_1, carry, &carry
    );

    if (*remainder_1 >= inv->norm_denominator_1) {
        if (*remainder_1 > inv->norm_denominator_1
            || *remainder_0 >= inv->norm_denominator_0) {
            // TODO: This can be rewritten to avoid carry if we know *remainder_0 >=
            // inv->norm_denominator_0 But better to get code coverage first...
            /* Compute [remainder_1, remainder_0] -= [inv->norm_denominator_1,
             * inv->norm_denominator_0] */
            apy_limb_t carry = (apy_limb_t)(*remainder_0 < inv->norm_denominator_0);
            *remainder_0 -= inv->norm_denominator_0;
            *remainder_1 -= inv->norm_denominator_1 + carry;

            (quotient_high)++;
        }
    }
    return quotient_high;
}

void apy_division_multiple_limbs_preinverted(
    apy_limb_t* quotient,
    apy_limb_t* numerator,
    const std::size_t numerator_limbs,
    const apy_limb_t* denominator,
    const std::size_t denominator_limbs,
    const APyDivInverse* inv
)
{
    APY_ASSERT(denominator_limbs > 2);
    APY_ASSERT(numerator_limbs >= denominator_limbs);
    APY_ASSERT(quotient != NULL);
    APY_ASSERT((inv->norm_denominator_1 & APY_LIMB_MSBWEIGHT) != 0);

    const bool needs_norm = inv->norm_shift > 0;

    // Normalize numerator
    apy_limb_t numerator_1
        = (needs_norm
               ? apy_inplace_left_shift(numerator, numerator_limbs, inv->norm_shift)
               : 0);
    /* Iteration variable is the index of the quotient_tmp limb.
     *
     * We divide <numerator_1, numerator[denominator_limbs-1+i],
     * numerator[denominator_limbs-2+i], numerator[denominator_limbs-3+i],...,
     * numerator[i]> by <inv->norm_denominator_1, inv->norm_denominator_0,
     * denominator[denominator_limbs-3],
     * ..., denominator[0] >
     */

    apy_limb_t quotient_tmp;
    for (apy_size_t i = numerator_limbs - denominator_limbs; i >= 0; i--) {
        apy_limb_t numerator_0 = numerator[denominator_limbs - 1 + i];

        if (numerator_1 == inv->norm_denominator_1
            && numerator_0 == inv->norm_denominator_0) {
            quotient_tmp = APY_NUMBER_MASK;
            apy_submul_single_limb(
                &numerator[i], denominator, denominator_limbs, quotient_tmp
            );
            numerator_1
                = numerator[denominator_limbs - 1 + i]; /* update numerator_1, last
                                                  loop's value will now be invalid */
        } else {
            quotient_tmp = apy_division_3by2(
                &numerator_1, &numerator_0, numerator[denominator_limbs - 2 + i], inv
            );

            apy_limb_t carry = apy_submul_single_limb(
                &numerator[i], denominator, denominator_limbs - 2, quotient_tmp
            );

            apy_limb_t carry1 = numerator_0 < carry;
            numerator_0 -= carry;
            carry = numerator_1 < carry1;
            numerator_1 -= carry1;
            numerator[denominator_limbs - 2 + i] = numerator_0;

            if (carry != 0) {
                numerator_1 += inv->norm_denominator_1
                    + apy_inplace_addition_same_length(
                                   &numerator[i],
                                   denominator,
                                   (std::size_t)(denominator_limbs - 1)
                    );
                quotient_tmp--;
            }
        }

        quotient[i] = quotient_tmp;
    };

    numerator[denominator_limbs - 1] = numerator_1;

    // Denormalize numerator back
    if (needs_norm) {
        apy_limb_t carry
            = apy_inplace_right_shift(numerator, denominator_limbs, inv->norm_shift);
        APY_ASSERT(carry == 0);
        (void)carry; // Avoid unused-warning
    }
}
