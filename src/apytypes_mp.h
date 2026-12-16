/* ********************************************************************************** *
 * *               APyTypes limb types and multi-precision operations               * *
 * ********************************************************************************** */

#ifndef __APYTYPES_MP_H__
#define __APYTYPES_MP_H__

#include <cstddef>  // std::size_t
#include <cstdint>  // std::int64_t, std::uint64_t, std::int32_t, std::uint32_t
#include <iterator> // std::distance
#include <vector>   // std::vector

#include "apytypes_fwd.h"
#include "apytypes_intrinsics.h"

// TODO: document the functions

// Addition

//! Add two limb vectors in place: dest += src, where len(dest) >= len(src)
template <class RANDOM_ACCESS_ITERATOR_INOUT, class RANDOM_ACCESS_ITERATOR_IN>
[[maybe_unused]] static APY_INLINE apy_limb_t apy_inplace_addition(
    RANDOM_ACCESS_ITERATOR_INOUT dest_begin,
    RANDOM_ACCESS_ITERATOR_INOUT dest_end,
    RANDOM_ACCESS_ITERATOR_IN src_begin,
    RANDOM_ACCESS_ITERATOR_IN src_end
)
{
    APY_ASSERT(dest_begin < dest_end);
    APY_ASSERT(src_begin < src_end);
    APY_ASSERT(
        std::distance(dest_begin, dest_end) >= std::distance(src_begin, src_end)
    );

    apy_limb_t carry = 0;

    auto dest_it = dest_begin;
    auto src_it = src_begin;

    for (; src_it != src_end; ++dest_it, ++src_it) {
        add_single_limbs_with_carry(*src_it, *dest_it, &*dest_it, carry, &carry);
    }
    if (carry) {
        for (; dest_it != dest_end && carry; ++dest_it) {
            *dest_it += carry;
            carry = (*dest_it < carry);
        }
    }
    return carry;
}

//! Add two limb vectors: dest = src0 + src1, where len(dest) == len(src0) ==
//! len(src1)
[[maybe_unused]] static APY_INLINE apy_limb_t apy_addition_same_length(
    apy_limb_t* dest,
    const apy_limb_t* src0,
    const apy_limb_t* src1,
    const std::size_t limbs
)
{
    APY_ASSERT(limbs > 0);

    // Specialized first iteration
    apy_limb_t src1_0 = src1[0];
    dest[0] = src0[0] + src1_0;
    apy_limb_t carry = (dest[0] < src1_0);

    for (std::size_t i = 1; i < limbs; i++) {
        add_single_limbs_with_carry(src0[i], src1[i], &dest[i], carry, &carry);
    }
    return carry;
}

//! Add two limb vectors: dest = src0 + src1, where len(dest) == len(src0) ==
//! len(src1)
template <
    class RANDOM_ACCESS_ITERATOR_OUT,
    class RANDOM_ACCESS_ITERATOR_IN1,
    class RANDOM_ACCESS_ITERATOR_IN2>
[[maybe_unused]] static APY_INLINE apy_limb_t apy_addition_iterator_same_length(
    RANDOM_ACCESS_ITERATOR_OUT dest_begin,
    RANDOM_ACCESS_ITERATOR_OUT dest_end,
    RANDOM_ACCESS_ITERATOR_IN1 src0,
    RANDOM_ACCESS_ITERATOR_IN2 src1
)
{
    APY_ASSERT(dest_begin < dest_end);

    // Specialized first iteration
    apy_limb_t src1_0 = *src1;
    *dest_begin = *src0 + src1_0;
    apy_limb_t carry = (*dest_begin < src1_0);

    auto dest_it = dest_begin + 1;
    auto src0_it = src0 + 1;
    auto src1_it = src1 + 1;

    for (; dest_it != dest_end; ++dest_it, ++src0_it, ++src1_it) {
        add_single_limbs_with_carry(*src0_it, *src1_it, &*dest_it, carry, &carry);
    }
    return carry;
}

//! Add two limb vectors of length two: dest = src0 + src1, where len(dest) == len(src0)
//! == len(src1) == 2
[[maybe_unused]] static APY_INLINE apy_limb_t apy_addition_length_two(
    apy_limb_t* dest, const apy_limb_t* src0, const apy_limb_t* src1
)
{
#if COMPILER_LIMB_SIZE == 64
#if defined(__SIZEOF_INT128__)
    const unsigned __int128 src0_128
        = (static_cast<unsigned __int128>(src0[1]) << 64) | src0[0];
    const unsigned __int128 src1_128
        = (static_cast<unsigned __int128>(src1[1]) << 64) | src1[0];
    const unsigned __int128 dest_128 = src0_128 + src1_128;
    dest[0] = apy_limb_t(dest_128);
    dest[1] = apy_limb_t(dest_128 >> 64);
    return (dest_128 < src1_128) ? 1 : 0;
#else
    apy_limb_t src1_0 = src1[0];
    dest[0] = src0[0] + src1_0;
    apy_limb_t carry = (dest[0] < src1_0);

    add_single_limbs_with_carry(src0[1], src1[1], &dest[1], carry, &carry);
    return carry;
#endif
#elif COMPILER_LIMB_SIZE == 32
    // Specialized implementation using 64-bit addition with carry
    const uint64_t src0_64 = (uint64_t(src0[1]) << 32) | src0[0];
    const uint64_t src1_64 = (uint64_t(src1[1]) << 32) | src1[0];
    const uint64_t dest_64 = src0_64 + src1_64;
    dest[0] = apy_limb_t(dest_64);
    dest[1] = apy_limb_t(dest_64 >> 32);
    return (dest_64 < src1_64) ? 1 : 0;
#endif
}

//! Add a single limb to a limb vector in place: dest += src. Returns carry.
template <class RANDOM_ACCESS_ITERATOR_INOUT>
[[maybe_unused]] static APY_INLINE apy_limb_t apy_inplace_addition_single_limb(
    RANDOM_ACCESS_ITERATOR_INOUT begin_it,
    RANDOM_ACCESS_ITERATOR_INOUT end_it,
    const apy_limb_t src
)
{
    APY_ASSERT(begin_it < end_it);

    /* src is initial "carry" */
    apy_limb_t carry = src;
    for (auto it = begin_it; it != end_it && carry; ++it) {
        *it += carry;
        carry = (*it < carry);
    }

    return carry;
}

//! Add a single one to a limb vector in place: dest++. Returns carry.
template <class RANDOM_ACCESS_ITERATOR_INOUT>
[[maybe_unused]] static APY_INLINE apy_limb_t apy_inplace_add_one_lsb(
    RANDOM_ACCESS_ITERATOR_INOUT begin_it, RANDOM_ACCESS_ITERATOR_INOUT end_it
)
{
    APY_ASSERT(begin_it < end_it);

    apy_limb_t carry = 1;
    for (auto it = begin_it; it != end_it && carry; ++it) {
        *it += carry;
        carry = (*it < carry);
    }

    return carry;
}

//! Add two limb vectors of the same length in place: dest += src, where
//! len(dest) == len(src). Returns carry.
template <class RANDOM_ACCESS_ITERATOR_INOUT, class RANDOM_ACCESS_ITERATOR_IN>
[[maybe_unused]] static APY_INLINE apy_limb_t apy_inplace_iterator_addition_same_length(
    RANDOM_ACCESS_ITERATOR_INOUT dest_begin,
    RANDOM_ACCESS_ITERATOR_INOUT dest_end,
    RANDOM_ACCESS_ITERATOR_IN src_begin
)
{
    APY_ASSERT(dest_begin < dest_end);

    apy_limb_t carry = 0;

    auto dest_it = dest_begin;
    auto src_it = src_begin;

    for (; dest_it != dest_end; ++dest_it, ++src_it) {
        add_single_limbs_with_carry(*src_it, *dest_it, &*dest_it, carry, &carry);
    }
    return carry;
}

static APY_INLINE apy_limb_t apy_mul_add_with_carry(
    apy_limb_t lhs, apy_limb_t rhs, apy_limb_t addend, apy_limb_t* low_result
)
{
    auto [prod_high, prod_low] = long_unsigned_mult(lhs, rhs);
    prod_low += addend;
    *low_result = prod_low;
    return prod_high + (prod_low < addend);
}

static APY_INLINE apy_limb_t apy_mul_add_accumulate(
    apy_limb_t* accumulator, apy_limb_t lhs, apy_limb_t rhs, apy_limb_t carry
)
{
    apy_limb_t low_result;
    carry = apy_mul_add_with_carry(lhs, rhs, carry, &low_result);
    low_result += *accumulator;
    carry += (low_result < *accumulator);
    *accumulator = low_result;
    return carry;
}

//! Add two limb vectors of the same length in place: dest += src, where len(dest)
//! == len(src)
[[maybe_unused]] static APY_INLINE apy_limb_t apy_inplace_addition_same_length(
    apy_limb_t* dest, const apy_limb_t* src, const std::size_t limbs
)
{
    APY_ASSERT(limbs > 0);

    // Specialized first iteration
    dest[0] += src[0];
    apy_limb_t carry = (dest[0] < src[0]);

    for (std::size_t i = 1; i < limbs; i++) {
        add_single_limbs_with_carry(src[i], dest[i], &dest[i], carry, &carry);
    }
    return carry;
}

//! Add two limb vectors of length two in place: dest += src, where len(dest)
//! == len(src) == 2
[[maybe_unused]] static APY_INLINE apy_limb_t
apy_inplace_addition_length_two(apy_limb_t* dest, const apy_limb_t* src)
{
    dest[0] += src[0];
    apy_limb_t carry = (dest[0] < src[0]);

    add_single_limbs_with_carry(src[1], dest[1], &dest[1], carry, &carry);
    return carry;
}

// Subtraction

//! Negate a limb vector in place: dest = -dest
template <class RANDOM_ACCESS_ITERATOR_INOUT>
[[maybe_unused]] static APY_INLINE apy_limb_t apy_inplace_negate(
    RANDOM_ACCESS_ITERATOR_INOUT begin_it, RANDOM_ACCESS_ITERATOR_INOUT end_it
)
{
    APY_ASSERT(begin_it < end_it);

    // Carry phase: negate limbs until carry is consumed
    auto it = begin_it;
    bool carry_remains = true;
    for (; it != end_it; ++it) {
        *it = ~(*it) + 1;
        if (*it != 0) {
            ++it;
            carry_remains = false;
            break;
        }
    }
    // Complement-only phase: carry is 0, just bitwise-NOT remaining limbs
    for (; it != end_it; ++it) {
        *it = ~(*it);
    }

    return carry_remains ? 1 : 0;
}
//! Negate a limb vector: dest = -src
template <class RANDOM_ACCESS_ITERATOR_IN, class RANDOM_ACCESS_ITERATOR_OUT>
[[maybe_unused]] static APY_INLINE apy_limb_t apy_negate(
    RANDOM_ACCESS_ITERATOR_IN src_begin,
    RANDOM_ACCESS_ITERATOR_IN src_end,
    RANDOM_ACCESS_ITERATOR_OUT dest_begin
)
{
    APY_ASSERT(src_begin < src_end);

    auto dest_it = dest_begin;
    auto src_it = src_begin;

    // Carry phase: negate limbs until carry is consumed
    bool carry_remains = true;
    for (; src_it != src_end; ++dest_it, ++src_it) {
        *dest_it = ~(*src_it) + 1;
        if (*dest_it != 0) {
            ++dest_it;
            ++src_it;
            carry_remains = false;
            break;
        }
    }
    // Complement-only phase: carry is 0, just bitwise-NOT remaining limbs
    for (; src_it != src_end; ++dest_it, ++src_it) {
        *dest_it = ~(*src_it);
    }

    return carry_remains ? 1 : 0;
}

//! Subtract a single limb from a limb vectors in place: dest -= src
template <class RANDOM_ACCESS_ITERATOR_INOUT>
[[maybe_unused]] static APY_INLINE apy_limb_t apy_inplace_subtraction_single_limb(
    RANDOM_ACCESS_ITERATOR_INOUT begin_it,
    RANDOM_ACCESS_ITERATOR_INOUT end_it,
    const apy_limb_t src
)
{
    APY_ASSERT(begin_it < end_it);

    /* src is initial "carry" */
    apy_limb_t carry = src;

    for (auto it = begin_it; it != end_it && carry; ++it) {
        /* Determine carry to next limb */
        apy_limb_t carry_tmp = *it < carry;
        *it -= carry;
        carry = carry_tmp;
    }

    return carry;
}

//! Subtract two limb vectors in place: dest -= src, where len(dest) == len(src)
template <class RANDOM_ACCESS_ITERATOR_INOUT, class RANDOM_ACCESS_ITERATOR_IN>
[[maybe_unused]] static APY_INLINE apy_limb_t apy_inplace_subtraction_same_length(
    RANDOM_ACCESS_ITERATOR_INOUT dest_begin,
    RANDOM_ACCESS_ITERATOR_INOUT dest_end,
    RANDOM_ACCESS_ITERATOR_IN src_begin
)
{
    APY_ASSERT(dest_begin < dest_end);

    apy_limb_t carry = 0;
    auto dest_it = dest_begin;
    auto src_it = src_begin;

    for (; dest_it != dest_end; ++dest_it, ++src_it) {
        sub_single_limbs_with_carry(*dest_it, *src_it, &*dest_it, carry, &carry);
    }
    return carry;
}

//! Subtract two limb vectors in place: dest = src - dest, where len(dest) ==
//! len(src)
template <class RANDOM_ACCESS_ITERATOR_INOUT, class RANDOM_ACCESS_ITERATOR_IN>
[[maybe_unused]] static APY_INLINE apy_limb_t
apy_inplace_reversed_subtraction_same_length(
    RANDOM_ACCESS_ITERATOR_INOUT dest_begin,
    RANDOM_ACCESS_ITERATOR_INOUT dest_end,
    RANDOM_ACCESS_ITERATOR_IN src_begin
)
{
    APY_ASSERT(dest_begin < dest_end);

    // Specialized first iteration
    apy_limb_t carry = 0;
    auto dest_it = dest_begin;
    auto src_it = src_begin;

    for (; dest_it != dest_end; ++dest_it, ++src_it) {
        sub_single_limbs_with_carry(*src_it, *dest_it, &*dest_it, carry, &carry);
    }
    return carry;
}

//! Subtract two limb vectors: dest = src0 - src1, where len(dest) == len(src0) ==
//! len(src1)
[[maybe_unused]] static APY_INLINE apy_limb_t apy_subtraction_same_length(
    apy_limb_t* dest,
    const apy_limb_t* src0,
    const apy_limb_t* src1,
    const std::size_t limbs
)
{
    APY_ASSERT(limbs > 0);

    // Specialized first iteration
    apy_limb_t carry = (src0[0] < src1[0]);
    dest[0] = src0[0] - src1[0];

    for (std::size_t i = 1; i < limbs; i++) {
        sub_single_limbs_with_carry(src0[i], src1[i], &dest[i], carry, &carry);
    }
    return carry;
}

//! Subtract two limb vectors of length two: dest = src0 - src1, where len(dest) ==
//! len(src0) == len(src1) == 2
[[maybe_unused]] static APY_INLINE apy_limb_t apy_subtraction_length_two(
    apy_limb_t* dest, const apy_limb_t* src0, const apy_limb_t* src1
)
{
#if COMPILER_LIMB_SIZE == 64
#if defined(__SIZEOF_INT128__)
    const unsigned __int128 src0_128
        = (static_cast<unsigned __int128>(src0[1]) << 64) | src0[0];
    const unsigned __int128 src1_128
        = (static_cast<unsigned __int128>(src1[1]) << 64) | src1[0];
    const unsigned __int128 dest_128 = src0_128 - src1_128;
    dest[0] = apy_limb_t(dest_128);
    dest[1] = apy_limb_t(dest_128 >> 64);
    return (src0_128 < src1_128) ? 1 : 0;
#else
    apy_limb_t carry = (src0[0] < src1[0]);
    dest[0] = src0[0] - src1[0];

    sub_single_limbs_with_carry(src0[1], src1[1], &dest[1], carry, &carry);
    return carry;
#endif
#elif COMPILER_LIMB_SIZE == 32
    // Specialized implementation using 64-bit subtraction with borrow
    const uint64_t src0_64 = (uint64_t(src0[1]) << 32) | src0[0];
    const uint64_t src1_64 = (uint64_t(src1[1]) << 32) | src1[0];
    const uint64_t dest_64 = src0_64 - src1_64;
    dest[0] = apy_limb_t(dest_64);
    dest[1] = apy_limb_t(dest_64 >> 32);
    return (src0_64 < src1_64) ? 1 : 0;
#endif
}

// Shift

//! Left-shift limb vector in place
apy_limb_t apy_inplace_left_shift(apy_limb_t*, const std::size_t, unsigned int);
//! Left-shift limb vector in place
template <class RANDOM_ACCESS_ITERATOR_INOUT>
[[maybe_unused]] static APY_INLINE apy_limb_t apy_inplace_left_shift(
    RANDOM_ACCESS_ITERATOR_INOUT begin_it,
    RANDOM_ACCESS_ITERATOR_INOUT end_it,
    const unsigned int shift_amount
)
{
    APY_ASSERT(begin_it < end_it);
    APY_ASSERT(shift_amount > 0);
    APY_ASSERT(shift_amount < APY_LIMB_SIZE_BITS);

    const unsigned int overlap = APY_LIMB_SIZE_BITS - shift_amount;
    auto it = end_it;
    --it;
    apy_limb_t high_limb = *it;
    const apy_limb_t retval = high_limb >> overlap;
    apy_limb_t low_limb = (high_limb << shift_amount);
    for (; it != begin_it; --it) {
        high_limb = *(it - 1);
        *it = low_limb | (high_limb >> overlap);
        low_limb = (high_limb << shift_amount);
    }
    *begin_it = low_limb;

    return retval;
}
//! Left-shift limb vector: dest == src << shift_amount
apy_limb_t apy_left_shift(
    apy_limb_t* dest,
    const apy_limb_t* src,
    const std::size_t limbs,
    const unsigned shift_amount
);

//! Right-shift limb vector in place
apy_limb_t apy_inplace_right_shift(apy_limb_t*, const std::size_t, unsigned int);

//! Right-shift limb vector in place
template <class RANDOM_ACCESS_ITERATOR_INOUT>
apy_limb_t apy_inplace_right_shift(
    RANDOM_ACCESS_ITERATOR_INOUT begin_it,
    RANDOM_ACCESS_ITERATOR_INOUT end_it,
    unsigned int shift_amount
)
{
    APY_ASSERT(begin_it < end_it);
    APY_ASSERT(shift_amount > 0);
    APY_ASSERT(shift_amount < APY_LIMB_SIZE_BITS);

    const unsigned int overlap = APY_LIMB_SIZE_BITS - shift_amount;
    apy_limb_t low_limb = *begin_it;
    const apy_limb_t retval = (low_limb << overlap);
    apy_limb_t high_limb = low_limb >> shift_amount;
    for (auto it = begin_it + 1; it != end_it; ++it) {
        low_limb = *it;
        *(it - 1) = high_limb | (low_limb << overlap);
        high_limb = low_limb >> shift_amount;
    }
    *(end_it - 1) = high_limb;

    return retval;
}

/* apy_limb_t
apy_rshift(apy_limb_t*, const apy_limb_t*, const std::size_t, const unsigned int); */

// Multiplication

//! Multiply two signed inputs into a distinct destination.
//! m >= n > 0; dst_limbs is m+n or m+n-1 (the two full fixed-point result sizes).
void apy_signed_multiplication(
    apy_limb_t* dst,
    std::size_t dst_limbs,
    const apy_limb_t* lhs,
    std::size_t m,
    const apy_limb_t* rhs,
    std::size_t n
);

//! Low two limbs of a wide operand times a signed single limb (high, low).
static APY_INLINE std::tuple<apy_limb_t, apy_limb_t>
apy_mixed_product_low_two(const apy_limb_t* wide, apy_limb_t narrow)
{
    const auto [high, low]
        = long_signed_unsigned_mult(apy_limb_signed_t(narrow), wide[0]);
    return { high + narrow * wide[1], low };
}

static APY_INLINE apy_limb_t apy_submul_single_limb(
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
        const apy_wide_limb_t product = apy_wide_limb_t(src0[i]) * src1 + ~dest[i];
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
    apy_wide_limb_t carry = 0;
    const apy_wide_limb_t first_rhs = src1[0];
    for (std::size_t j = 0; j < src0_limbs; j++) {
        const apy_wide_limb_t acc = src0[j] * first_rhs + carry;
        dest[j] = apy_limb_t(acc);
        carry = acc >> COMPILER_LIMB_SIZE;
    }
    if (store_high || src1_limbs > 1) {
        dest[src0_limbs] = apy_limb_t(carry);
    }

    for (std::size_t i = 1; i < src1_limbs; i++) {
        carry = 0;
        const apy_wide_limb_t rhs = src1[i];
        for (std::size_t j = 0; j < src0_limbs; j++) {
            const apy_wide_limb_t acc = src0[j] * rhs + dest[i + j] + carry;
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
                const apy_wide_limb_t sum
                    = apy_wide_limb_t(lhs[j]) * digit + row[j] + carry;
                row[j] = apy_limb_t(sum);
                carry = apy_limb_t(sum >> COMPILER_LIMB_SIZE);
#elif defined(__SIZEOF_INT128__)
                // Keep the 128-bit product independent of the incoming carry.
                const apy_wide_limb_t product
                    = apy_wide_limb_t(lhs[j]) * digit + row[j];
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

//! Accumulate a signed product modulo the accumulator width. All lengths are
//! positive; the accumulator must not overlap either two's-complement operand.
void apy_signed_multiply_add(
    apy_limb_t* acc,
    std::size_t limbs,
    const apy_limb_t* lhs,
    std::size_t m,
    const apy_limb_t* rhs,
    std::size_t n
);
//! Subtract a signed product using the same width and aliasing rules.
void apy_signed_multiply_subtract(
    apy_limb_t* acc,
    std::size_t limbs,
    const apy_limb_t* lhs,
    std::size_t m,
    const apy_limb_t* rhs,
    std::size_t n
);

//! Square n > 0 two's-complement limbs into 2*n disjoint limbs.
void apy_signed_square(apy_limb_t* dst, const apy_limb_t* src, std::size_t n);

// Division

//! Class representing the inverse/reciprocal of the denominator
class APyDivInverse {
public:
    //! Normalization shift count.
    unsigned norm_shift;
    //! Normalized denominator, most significant limb
    apy_limb_t norm_denominator_1;
    //! Second most significant normalized denominator limb, or zero for one limb.
    apy_limb_t norm_denominator_0;
    //! Inverse, for 2/1 or 3/2.
    apy_limb_t inverse;
    //! Constructor from limb vector.
    explicit APyDivInverse(const apy_limb_t*, std::size_t);

    //! Prepare writable divisor scratch for preinverted division. Pass only
    //! significant limbs. One- and two-limb divisors are left untouched because
    //! the inverse already holds their normalized digits.
    static APyDivInverse prepare_inplace(apy_limb_t* denominator, std::size_t limbs)
    {
        APyDivInverse inv(denominator, limbs);
        if (limbs > 2 && inv.norm_shift != 0) {
            apy_inplace_left_shift(denominator, limbs, inv.norm_shift);
        }
        return inv;
    }

private:
    //! Compute the 3/2 (or 2/1) inverse.
    void compute_3by2_inverse();
};

// The numerator is workspace in both modes. Store writes the remainder for the
// original divisor to its low limbs; Discard makes no promise about their contents.
enum class DivisionRemainder { Store, Discard };

//! Divide two unsigned limb vectors without modifying the denominator.
template <class RANDOM_ACCESS_ITERATOR_OUT, class RANDOM_ACCESS_ITERATOR_IN>
void apy_unsigned_division(
    RANDOM_ACCESS_ITERATOR_OUT quotient,
    RANDOM_ACCESS_ITERATOR_IN numerator_begin,
    RANDOM_ACCESS_ITERATOR_IN numerator_end,
    RANDOM_ACCESS_ITERATOR_IN denominator_begin,
    RANDOM_ACCESS_ITERATOR_IN denominator_end,
    DivisionRemainder remainder = DivisionRemainder::Store
)
{
    auto denominator_limbs = std::distance(denominator_begin, denominator_end);
    auto numerator_limbs = std::distance(numerator_begin, numerator_end);
    APY_ASSERT(denominator_begin < denominator_end);
    APY_ASSERT(numerator_begin < numerator_end);
    APY_ASSERT(numerator_limbs >= denominator_limbs);

    auto inv = APyDivInverse(denominator_begin.data(), denominator_limbs);
    if (denominator_limbs > 2 && inv.norm_shift > 0) {
        auto norm_denominator = std::vector<apy_limb_t>(denominator_limbs);
        apy_limb_t carry = apy_left_shift(
            norm_denominator.data(),
            denominator_begin.data(),
            denominator_limbs,
            inv.norm_shift
        );
        APY_ASSERT(carry == 0);
        (void)carry; // Avoid unused-warning
        apy_division_multiple_limbs_preinverted(
            &*quotient,
            numerator_begin.data(),
            numerator_limbs,
            norm_denominator.data(),
            denominator_limbs,
            &inv,
            remainder
        );
    } else {
        apy_unsigned_division_preinverted(
            quotient,
            numerator_begin,
            numerator_end,
            denominator_begin,
            denominator_end,
            &inv,
            remainder
        );
    }
}

//! Divide using a precomputed inverse. Divisors longer than two limbs must
//! already be shifted left by inv->norm_shift; shorter ones live in the inverse.
template <class RANDOM_ACCESS_ITERATOR_OUT, class RANDOM_ACCESS_ITERATOR_IN>
void apy_unsigned_division_preinverted(
    RANDOM_ACCESS_ITERATOR_OUT quotient,
    RANDOM_ACCESS_ITERATOR_IN numerator_begin,
    RANDOM_ACCESS_ITERATOR_IN numerator_end,
    RANDOM_ACCESS_ITERATOR_IN denominator_begin,
    RANDOM_ACCESS_ITERATOR_IN denominator_end,
    const APyDivInverse* inv,
    DivisionRemainder remainder = DivisionRemainder::Store
)
{
    auto denominator_limbs = std::distance(denominator_begin, denominator_end);
    auto numerator_limbs = std::distance(numerator_begin, numerator_end);
    APY_ASSERT(numerator_begin < numerator_end);
    APY_ASSERT(denominator_begin < denominator_end);
    APY_ASSERT(denominator_limbs > 0);
    APY_ASSERT(numerator_limbs >= denominator_limbs);

    switch (denominator_limbs) {
    case 1: {
        const auto rem = apy_division_single_limb_preinverted(
            &*quotient, numerator_begin.data(), numerator_limbs, inv
        );
        if (remainder == DivisionRemainder::Store) {
            *numerator_begin = rem;
        }
        break;
    }
    case 2:
        apy_division_double_limbs_preinverted(
            quotient, numerator_begin, numerator_end, inv, remainder
        );
        break;
    default:
        apy_division_multiple_limbs_preinverted(
            &*quotient,
            numerator_begin.data(),
            numerator_limbs,
            denominator_begin.data(),
            denominator_limbs,
            inv,
            remainder
        );
    }
}

void apy_division_multiple_limbs_preinverted(
    apy_limb_t* quotient,
    apy_limb_t* numerator,
    const std::size_t numerator_limbs,
    const apy_limb_t* denominator,
    const std::size_t denominator_limbs,
    const APyDivInverse* inv,
    DivisionRemainder remainder = DivisionRemainder::Store
);

template <class RANDOM_ACCESS_ITERATOR_OUT, class RANDOM_ACCESS_ITERATOR_INOUT>
void apy_division_double_limbs_preinverted(
    RANDOM_ACCESS_ITERATOR_OUT quotient,
    RANDOM_ACCESS_ITERATOR_INOUT numerator_begin,
    RANDOM_ACCESS_ITERATOR_INOUT numerator_end,
    const APyDivInverse* inv,
    DivisionRemainder remainder = DivisionRemainder::Store
)
{
    APY_ASSERT(std::distance(numerator_begin, numerator_end) >= 2);

    const bool needs_norm = inv->norm_shift > 0;

    // Normalize numerator
    apy_limb_t numerator_1
        = (needs_norm
               ? apy_inplace_left_shift(numerator_begin, numerator_end, inv->norm_shift)
               : 0);
    apy_limb_t numerator_0 = *(numerator_end - 1);

    auto num_it = numerator_end - 2;
    auto quot_it = quotient + std::distance(numerator_begin, numerator_end) - 2;

    for (;;) {
        *quot_it = apy_division_3by2(&numerator_1, &numerator_0, *num_it, inv);
        if (num_it == numerator_begin) {
            break;
        }
        --num_it;
        --quot_it;
    }

    if (remainder == DivisionRemainder::Discard) {
        return;
    }
    // Return the two-limb remainder at the original scale.
    if (needs_norm) {
        APY_ASSERT(
            (numerator_0 & (APY_NUMBER_MASK >> (APY_LIMB_SIZE_BITS - inv->norm_shift)))
            == 0
        );
        numerator_0 = (numerator_0 >> inv->norm_shift)
            | (numerator_1 << (APY_LIMB_SIZE_BITS - inv->norm_shift));
        numerator_1 >>= inv->norm_shift;
    }

    *(numerator_begin + 1) = numerator_1;
    *(numerator_begin) = numerator_0;
}

//! Write the quotient (possibly over the numerator) and return the scalar remainder.
apy_limb_t apy_division_single_limb_preinverted(
    apy_limb_t* quotient,
    const apy_limb_t* numerator,
    const std::size_t numerator_limbs,
    const APyDivInverse* inv
);

//! Append a numerator digit to the two-limb remainder, which must be less than
//! the normalized two-limb divisor. Return the quotient digit and update the remainder.
apy_limb_t apy_division_3by2(
    apy_limb_t* remainder_1,
    apy_limb_t* remainder_0,
    const apy_limb_t numerator_tmp,
    const APyDivInverse* inv
);
#endif
