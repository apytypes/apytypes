/* For std::size_t */
#include <cassert>
#include <cstddef>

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

#if COMPILER_LIMB_SIZE == 32
using wide_limb_t = std::uint64_t;
#elif defined(__SIZEOF_INT128__)
using wide_limb_t = unsigned __int128;
#endif

apy_limb_t apy_submul_single_limb(
    apy_limb_t* dest, const apy_limb_t* src0, std::size_t limbs, apy_limb_t src1
)
{
    APY_ASSERT(limbs > 0);

    // The first product has no incoming borrow.
    auto [carry, subtrahend] = long_unsigned_mult(src0[0], src1);
    carry += dest[0] < subtrahend;
    dest[0] -= subtrahend;
#if COMPILER_LIMB_SIZE == 32 || defined(__SIZEOF_INT128__)
    // Complementing the destination turns subtraction into addition. Form the
    // wide product independently of the incoming borrow, then add that borrow
    // to the low limb. Its overflow increments the next borrow.
    for (std::size_t i = 1; i < limbs; ++i) {
        const wide_limb_t product = wide_limb_t(src0[i]) * src1 + ~dest[i];
        const apy_limb_t sum = apy_limb_t(product) + carry;
        carry = apy_limb_t(product >> COMPILER_LIMB_SIZE) + (sum < carry);
        dest[i] = ~sum;
    }
#else
    for (std::size_t i = 1; i < limbs; i++) {
        carry = apy_mul_add_with_carry(src0[i], src1, carry, &subtrahend);
        subtrahend = dest[i] - subtrahend;
        carry += (subtrahend > dest[i]);
        dest[i] = subtrahend;
    }
#endif

    return carry;
}

// A full-precision fixed-point result sometimes needs m+n-1 limbs rather
// than m+n. In that case only the final carry falls outside the destination.
template <bool store_high>
static APY_INLINE void unsigned_product(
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
    // The first row initializes the destination; later rows add to it.
    wide_limb_t carry = 0;
    const wide_limb_t first_rhs = src1[0];
    for (std::size_t j = 0; j < src0_limbs; j++) {
        const wide_limb_t acc = src0[j] * first_rhs + carry;
        dest[j] = apy_limb_t(acc);
        carry = acc >> COMPILER_LIMB_SIZE;
    }
    if (store_high || src1_limbs > 1) {
        dest[src0_limbs] = apy_limb_t(carry);
    }

    for (std::size_t i = 1; i < src1_limbs; i++) {
        carry = 0;
        const wide_limb_t rhs = src1[i];
        for (std::size_t j = 0; j < src0_limbs; j++) {
            const wide_limb_t acc = src0[j] * rhs + dest[i + j] + carry;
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

template <bool subtract>
static APY_INLINE void accumulate_product_rows(
    apy_limb_t* acc,
    std::size_t limbs,
    const apy_limb_t* lhs,
    std::size_t m,
    const apy_limb_t* rhs,
    std::size_t n
)
{
    const auto extent = std::min(limbs, m + n);
    apy_limb_t spill = 0;
    for (std::size_t i = 0; i < std::min(n, limbs); ++i) {
        const auto count = std::min(m, limbs - i);
        const auto digit = rhs[i];
        auto* row = acc + i;
        apy_limb_t carry = 0;
        if constexpr (subtract) {
            carry = apy_submul_single_limb(row, lhs, count, digit);
        } else {
            for (std::size_t j = 0; j < count; ++j) {
#if COMPILER_LIMB_SIZE == 32
                const wide_limb_t sum = wide_limb_t(lhs[j]) * digit + row[j] + carry;
                row[j] = apy_limb_t(sum);
                carry = apy_limb_t(sum >> COMPILER_LIMB_SIZE);
#elif defined(__SIZEOF_INT128__)
                // Keep the 128-bit product independent of the incoming carry.
                const wide_limb_t product = wide_limb_t(lhs[j]) * digit + row[j];
                row[j] = apy_limb_t(product) + carry;
                carry = apy_limb_t(product >> COMPILER_LIMB_SIZE) + (row[j] < carry);
#else
                carry = apy_mul_add_accumulate(row + j, lhs[j], digit, carry);
#endif
            }
        }
        // The next row ends one limb higher: its final addition can consume
        // this overflow instead of rippling it through the accumulator now.
        if (count < limbs - i) {
            if constexpr (subtract) {
                sub_single_limbs_with_carry(
                    row[count], carry, row + count, spill, &spill
                );
            } else {
                add_single_limbs_with_carry(
                    row[count], carry, row + count, spill, &spill
                );
            }
        }
    }

    // (U - sign_l*B^m)(V - sign_r*B^n). Unlike a standalone product,
    // both the correction borrows and the B^(m+n) term can reach guard limbs.
    const auto correct = [&](std::size_t offset, const apy_limb_t* x) {
        auto* dst = acc + offset;
        if constexpr (subtract) {
            return apy_inplace_addition_same_length(dst, x, extent - offset);
        } else {
            return apy_inplace_subtraction_same_length(dst, acc + extent, x);
        }
    };
    const bool neg_l = apy_limb_signed_t(lhs[m - 1]) < 0;
    const bool neg_r = apy_limb_signed_t(rhs[n - 1]) < 0;
    int guard = int(spill);
    if (m < extent && neg_l) {
        guard -= int(correct(m, rhs));
    }
    if (n < extent && neg_r) {
        guard -= int(correct(n, lhs));
    }
    if (extent < limbs) {
        guard += neg_l && neg_r;
        const int adjustment = subtract ? -guard : guard;
        apy_limb_t digit = apy_limb_t(adjustment);
        const apy_limb_t extension = adjustment < 0 ? apy_limb_t(-1) : 0;
        apy_limb_t carry = 0;
        for (std::size_t i = extent; i < limbs; ++i) {
            add_single_limbs_with_carry(acc[i], digit, &acc[i], carry, &carry);
            digit = extension;
        }
    }
}

template <bool subtract>
static APY_INLINE void signed_multiply_accumulate(
    apy_limb_t* acc,
    std::size_t limbs,
    const apy_limb_t* lhs,
    std::size_t m,
    const apy_limb_t* rhs,
    std::size_t n
)
{
    APY_ASSERT(limbs && m && n);
    if (m < n) {
        std::swap(lhs, rhs);
        std::swap(m, n);
    }
    if (limbs == 1) {
        const auto low = lhs[0] * rhs[0];
        acc[0] += subtract ? -low : low;
    } else if (limbs == 2) {
        apy_limb_t hi, lo;
        if (m == 1) {
            std::tie(hi, lo) = long_signed_mult(lhs[0], rhs[0]);
        } else if (n == 1) {
            std::tie(hi, lo) = apy_mixed_product_low_two(lhs, rhs[0]);
        } else {
            std::tie(hi, lo) = long_unsigned_mult(lhs[0], rhs[0]);
            hi += lhs[0] * rhs[1] + lhs[1] * rhs[0];
        }
        if constexpr (subtract) {
            acc[1] -= hi + (acc[0] < lo);
            acc[0] -= lo;
        } else {
            acc[0] += lo;
            acc[1] += hi + (acc[0] < lo);
        }
    } else if (m == 2 && n == 1 && limbs == 3) {
        // Only the low digit of lhs is unsigned. Sign-extend its partial
        // product into the top limb before adding the high partial product.
        const auto [h0, l0]
            = long_signed_unsigned_mult(apy_limb_signed_t(rhs[0]), lhs[0]);
        const auto [h1, l1] = long_signed_mult(rhs[0], lhs[1]);
        const auto mid = h0 + l1;
        const apy_limb_t product[]
            = { l0, mid, h1 - (h0 >> (APY_LIMB_SIZE_BITS - 1)) + (mid < h0) };
        if constexpr (subtract) {
            apy_inplace_subtraction_same_length(acc, acc + 3, product);
        } else {
            apy_inplace_addition_same_length(acc, product, 3);
        }
    } else if (m == 2 && n == 2 && limbs >= 4) {
        accumulate_product_rows<subtract>(acc, limbs, lhs, 2, rhs, 2);
    } else {
        accumulate_product_rows<subtract>(acc, limbs, lhs, m, rhs, n);
    }
}

void apy_signed_multiply_add(
    apy_limb_t* acc,
    std::size_t limbs,
    const apy_limb_t* lhs,
    std::size_t m,
    const apy_limb_t* rhs,
    std::size_t n
)
{
    signed_multiply_accumulate<false>(acc, limbs, lhs, m, rhs, n);
}

void apy_signed_multiply_subtract(
    apy_limb_t* acc,
    std::size_t limbs,
    const apy_limb_t* lhs,
    std::size_t m,
    const apy_limb_t* rhs,
    std::size_t n
)
{
    signed_multiply_accumulate<true>(acc, limbs, lhs, m, rhs, n);
}

// Accumulate the off-diagonal products once, then form 2*cross + diagonal.
// The first row initializes the output. Each subsequent row ends at a fresh
// limb, so its carry is a store, not an addition or a propagation loop.
static APY_INLINE void
square_triangle(apy_limb_t* dst, const apy_limb_t* src, std::size_t n)
{
    dst[0] = 0;
    apy_limb_t carry = 0;
    const apy_limb_t first = src[0];
    for (std::size_t j = 1; j < n; ++j) {
        carry = apy_mul_add_with_carry(first, src[j], carry, &dst[j]);
    }
    dst[n] = carry;
    for (std::size_t i = 1; i < n - 1; ++i) {
        const apy_limb_t factor = src[i];
        std::uint64_t row_carry = 0;
        for (std::size_t j = i + 1; j < n; ++j) {
            if constexpr (APY_LIMB_SIZE_BITS == 32) {
                // Product plus both addends still fits in 64 bits.
                const auto acc
                    = std::uint64_t(factor) * src[j] + dst[i + j] + row_carry;
                dst[i + j] = apy_limb_t(acc);
                row_carry = acc >> 32;
            } else {
                row_carry
                    = apy_mul_add_accumulate(&dst[i + j], factor, src[j], row_carry);
            }
        }
        dst[i + n] = apy_limb_t(row_carry);
    }
    dst[2 * n - 1] = 0;

    // For negative x = U - B^n, x^2 = U^2 - 2*U*B^n (mod B^(2n)).
    // Subtract U from the upper half before doubling the cross terms.
    if (apy_limb_signed_t(src[n - 1]) < 0) {
        apy_inplace_subtraction_same_length(dst + n, dst + 2 * n, src);
    }

    apy_limb_t shift_carry = 0, add_carry = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const auto lo = dst[2 * i];
        const auto hi = dst[2 * i + 1];
        const auto [sq_hi, sq_lo] = long_unsigned_mult(src[i], src[i]);
        add_single_limbs_with_carry(
            (lo << 1) | shift_carry, sq_lo, &dst[2 * i], add_carry, &add_carry
        );
        add_single_limbs_with_carry(
            (hi << 1) | (lo >> (APY_LIMB_SIZE_BITS - 1)),
            sq_hi,
            &dst[2 * i + 1],
            add_carry,
            &add_carry
        );
        shift_carry = hi >> (APY_LIMB_SIZE_BITS - 1);
    }
}

void apy_signed_square(apy_limb_t* dst, const apy_limb_t* src, std::size_t n)
{
    APY_ASSERT(n > 0);
    if (n == 1) {
        const auto [hi, lo] = long_signed_mult(*src, *src);
        dst[0] = lo;
        dst[1] = hi;
        return;
    }
    // Constant lengths let the compiler unroll the triangular rows.
    switch (n) {
    case 2:
        return square_triangle(dst, src, 2);
    case 3:
        return square_triangle(dst, src, 3);
    case 4:
        return square_triangle(dst, src, 4);
    default:
        return square_triangle(dst, src, n);
    }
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
    // Let b be the half-limb radix and B = b*b. Split the normalized high
    // limb u = b*h + l. First invert u alone; the low divisor limb enters later.
    unsigned norm_denominator_1_low = norm_denominator_1 & APY_LOWER_LIMB_MASK;
    unsigned norm_denominator_1_high = norm_denominator_1 >> APY_HALF_LIMB_SIZE_BITS;

    // Estimate the high half of the reciprocal using one divmod: ~u = q*h + r.
    const apy_limb_t dividend = ~norm_denominator_1;
    unsigned quotient_high_approx = dividend / norm_denominator_1_high;
    const apy_limb_t high_remainder = dividend % norm_denominator_1_high;

    // We need floor((b*~u + b-1) / u). After subtracting q*u the remainder
    // is b*r + b-1 - q*l. If negative, decrement q and add back u until it
    // is nonnegative. At most two corrections are needed since q*l < B <= 2*u.

    apy_limb_t remainder
        = (high_remainder << APY_HALF_LIMB_SIZE_BITS) | APY_LOWER_LIMB_MASK;

    apy_limb_t p = (apy_limb_t)quotient_high_approx * norm_denominator_1_low;
    if (remainder < p) {
        // One correction suffices unless the deficit exceeds a whole divisor.
        const bool needs_second_correction = p - remainder > norm_denominator_1;
        quotient_high_approx--;
        remainder += norm_denominator_1;
        if (needs_second_correction) {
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

    // tmp_inverse now inverts the high limb alone. Account for the low limb
    // to obtain the 3/2 inverse; a zero low limb needs no adjustment.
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

    APY_ASSERT(numerator_limbs > 0);
    const apy_limb_t inverse = inv->inverse;
    const apy_limb_t divisor = inv->norm_denominator_1;
    apy_limb_t remainder = 0;
    const auto divide_digit = [&](apy_limb_t digit) {
        auto [quotient_high, quotient_low] = long_unsigned_mult(remainder, inverse);
        // Add [remainder + 1, digit] to the estimated product.
        quotient_low += digit;
        quotient_high += remainder + 1 + (quotient_low < digit);

        remainder = digit - apy_limb_multiplication(quotient_high, divisor);
        const bool overestimated = remainder > quotient_low;
        quotient_high -= overestimated;
        remainder = overestimated ? remainder + divisor : remainder;
        if (remainder >= divisor) {
            remainder -= divisor;
            quotient_high++;
        }

        return quotient_high;
    };

    const unsigned shift = inv->norm_shift;
    if (shift == 0) {
        // A normalized divisor fits at most once in the leading limb.
        const auto top = numerator[numerator_limbs - 1];
        const apy_limb_t top_quotient = top >= divisor;
        quotient[numerator_limbs - 1] = top_quotient;
        remainder = top_quotient ? top - divisor : top;
        for (std::size_t i = numerator_limbs - 1; i-- > 0;) {
            quotient[i] = divide_digit(numerator[i]);
        }
        return remainder;
    }

    // Load the next limb before storing the quotient, including when dividing
    // in place. The low limb has no incoming bits from below.
    const unsigned overlap = APY_LIMB_SIZE_BITS - shift;
    auto current = numerator[numerator_limbs - 1];
    remainder = current >> overlap;
    for (std::size_t i = numerator_limbs - 1; i > 0; --i) {
        const auto next = numerator[i - 1];
        quotient[i] = divide_digit((current << shift) | (next >> overlap));
        current = next;
    }
    quotient[0] = divide_digit(current << shift);
    return remainder >> shift;
}

apy_limb_t apy_division_3by2(
    apy_limb_t* remainder_1,
    apy_limb_t* remainder_0,
    const apy_limb_t numerator_tmp,
    const APyDivInverse* inv
)
{
    apy_limb_t hi = *remainder_1;
    apy_limb_t lo = *remainder_0;
    const apy_limb_t d1 = inv->norm_denominator_1;
    const apy_limb_t d0 = inv->norm_denominator_0;

    // Append numerator_tmp to the previous two-limb remainder. Estimate its
    // quotient digit from hi*inverse + [hi, lo] (limb pairs are high first).
    auto [quotient_high, quotient_low] = long_unsigned_mult(hi, inv->inverse);
    quotient_low += lo;
    quotient_high += hi + (quotient_low < lo);

    // Form the low two limbs of numerator - (quotient_high + 1)*[d1, d0].
    // The high-limb product contributes only to hi; the low-limb product spans both.
    hi = lo - apy_limb_multiplication(d1, quotient_high);
    lo = numerator_tmp - d0;
    hi -= d1 + (numerator_tmp < d0);

    auto [t_high, t_low] = long_unsigned_mult(d0, quotient_high);
    hi -= t_high + (lo < t_low);
    lo -= t_low;
    quotient_high++;

    // The low half of the estimate tells us when to subtract one from the
    // candidate digit and add the divisor back to the wrapped remainder.
    const apy_limb_t mask = -(apy_limb_t)(hi >= quotient_low);
    quotient_high += mask;
    const apy_limb_t add_lo = mask & d0;
    lo += add_lo;
    hi += (mask & d1) + (lo < add_lo);

    // One final subtraction, if needed, leaves [hi, lo] below the divisor.
    if (hi > d1 || (hi == d1 && lo >= d0)) {
        hi -= d1 + (lo < d0);
        lo -= d0;
        quotient_high++;
    }
    *remainder_1 = hi;
    *remainder_0 = lo;
    return quotient_high;
}

void apy_division_multiple_limbs_preinverted(
    apy_limb_t* quotient,
    apy_limb_t* numerator,
    const std::size_t numerator_limbs,
    const apy_limb_t* denominator,
    const std::size_t denominator_limbs,
    const APyDivInverse* inv,
    DivisionRemainder remainder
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
    // Produce quotient limbs from high to low. numerator_1 holds the extra
    // high limb above the current numerator window starting at i.
    apy_limb_t quotient_tmp;
    for (apy_size_t i = numerator_limbs - denominator_limbs; i >= 0; i--) {
        apy_limb_t numerator_0 = numerator[denominator_limbs - 1 + i];

        if (numerator_1 == inv->norm_denominator_1
            && numerator_0 == inv->norm_denominator_0) {
            quotient_tmp = APY_NUMBER_MASK;
            apy_submul_single_limb(
                &numerator[i], denominator, denominator_limbs, quotient_tmp
            );
            numerator_1 = numerator[denominator_limbs - 1 + i];
        } else {
            quotient_tmp = apy_division_3by2(
                &numerator_1, &numerator_0, numerator[denominator_limbs - 2 + i], inv
            );

            // The 3/2 step handled the top two divisor limbs. Subtract the
            // estimated digit times the remaining limbs, then propagate its borrow.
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

    if (remainder == DivisionRemainder::Discard) {
        return;
    }
    numerator[denominator_limbs - 1] = numerator_1;

    // Undo normalization only on the remainder limbs, not the entire workspace.
    if (needs_norm) {
        apy_limb_t carry
            = apy_inplace_right_shift(numerator, denominator_limbs, inv->norm_shift);
        APY_ASSERT(carry == 0);
        (void)carry; // Avoid unused-warning
    }
}
