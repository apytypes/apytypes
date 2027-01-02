/*
 * Utility functions
 */

#ifndef _APYTYPES_UTIL_H
#define _APYTYPES_UTIL_H

#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>

#include <fmt/format.h>

#include <algorithm>        // std::find, std::unique, etc...
#include <cstddef>          // std::size_t, std::ptrdiff_t
#include <cstdint>          // std::int64_t
#include <functional>       // std::bit_not
#include <initializer_list> // std::initializer_list
#include <iterator>         // std::distance
#include <limits>           // std::numeric_limits
#include <numeric>          // std::accumulate, std::multiplies
#include <optional>         // std::optional, std::nullopt
#include <regex>            // std::regex, std::regex_replace
#include <sstream>          // std::stringstream
#include <stdexcept>        // std::runtime_error
#include <string>           // std::string
#include <tuple>            // std::tuple
#include <type_traits>      // std::is_same_v
#include <vector>           // std::vector

#include "apytypes_common.h"
#include "apytypes_fwd.h"
#include "apytypes_mp.h"
#include "simd_hints.h"

/*!
 * Type trait removing const-volatile qualifiers and reference of `T`. Equivalent to the
 * C++20 trait `std::remove_cvref`.
 */
template <typename T> struct remove_cvref {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
};

/*!
 * Type trait removing const-volatile qualifiers and reference of `T`. Equivalent to the
 * C++20 trait `std::remove_cvref_t`.
 */
template <typename T> using remove_cvref_t = typename remove_cvref<T>::type;

//! Align binary points and sign-extend both operands. Only add/sub need a carry bit.
template <class Op>
static APY_INLINE APyFixedSpec aligned_fixed_spec(APyFixedSpec lhs, APyFixedSpec rhs)
{
    constexpr bool carry
        = std::is_same_v<Op, std::plus<>> || std::is_same_v<Op, std::minus<>>;
    const int int_bits = std::max(lhs.int_bits, rhs.int_bits) + carry;
    const int frac_bits = std::max(lhs.bits - lhs.int_bits, rhs.bits - rhs.int_bits);
    return { int_bits + frac_bits, int_bits };
}

/*!
 * Macro for splitting a single `std::uint64_t` into comma-separated limbs
 */
#if COMPILER_LIMB_SIZE == 64
#define UINT64_TO_LIMB(x) apy_limb_t(x)
#else
#define UINT64_TO_LIMB(x)                                                              \
    apy_limb_t(std::uint64_t(x)), apy_limb_t(std::uint64_t(x) >> 32)
#endif

//! Dispatch once on storage width, keeping short ranges visible to the optimizer.
template <typename Apply>
static APY_INLINE void with_limb_width(std::size_t limbs, Apply apply)
{
    APY_ASSERT(limbs > 0);
    if (limbs == 1) {
        apply(std::integral_constant<LimbWidth, LimbWidth::SINGLE_LIMB> {});
    } else if (limbs == 2) {
        apply(std::integral_constant<LimbWidth, LimbWidth::DOUBLE_LIMB> {});
    } else {
        apply(std::integral_constant<LimbWidth, LimbWidth::MULTI_LIMB> {});
    }
}

//! Quickly evaluate how many limbs are required to store a `bits` bit word.
//! Undefined behaviour when `bits` is equal to zero.
[[maybe_unused, nodiscard]] static APY_INLINE std::size_t
bits_to_limbs(std::size_t bits)
{
    static_assert(APY_LIMB_SIZE_BITS == 64 || APY_LIMB_SIZE_BITS == 32);
    APY_ASSERT(bits > 0);

    if constexpr (APY_LIMB_SIZE_BITS == 64) {
        return ((bits - 1) >> 6) + 1;
    } else { /* APY_LIMB_SIZE_BITS == 32 */
        return ((bits - 1) >> 5) + 1;
    }
}

//! Count the number of significant limbs in unsigned limb vector
template <class RANDOM_ACCESS_ITERATOR>
[[maybe_unused, nodiscard]] static APY_INLINE std::size_t
significant_limbs(RANDOM_ACCESS_ITERATOR begin, RANDOM_ACCESS_ITERATOR end)
{
    APY_ASSERT(begin <= end);

    auto is_non_zero = [](auto n) { return n != 0; };
    auto back_non_zero_it = std::find_if(
        std::reverse_iterator(end), std::reverse_iterator(begin), is_non_zero
    );
    return std::distance(begin, back_non_zero_it.base());
}

//! Return the number of leading zeros of a limb vector
template <class RANDOM_ACCESS_ITERATOR>
[[maybe_unused, nodiscard]] static APY_INLINE std::size_t
limb_vector_leading_zeros(RANDOM_ACCESS_ITERATOR begin, RANDOM_ACCESS_ITERATOR end)
{
    APY_ASSERT(begin <= end);

    auto is_non_zero = [](auto n) { return n != 0; };
    auto rev_non_zero_it = std::find_if(
        std::reverse_iterator(end), std::reverse_iterator(begin), is_non_zero
    );
    std::size_t zero_limbs = std::distance(rev_non_zero_it.base(), end);
    if (rev_non_zero_it.base() == begin) {
        // All limbs are zero limbs
        return APY_LIMB_SIZE_BITS * zero_limbs;
    } else {
        // Some of the limbs are non-zero
        return APY_LIMB_SIZE_BITS * zero_limbs + leading_zeros(*rev_non_zero_it);
    }
}

//! Return the number of trailing zeros of a limb vector
template <class RANDOM_ACCESS_ITERATOR>
[[maybe_unused, nodiscard]] static APY_INLINE std::size_t
limb_vector_trailing_zeros(RANDOM_ACCESS_ITERATOR begin, RANDOM_ACCESS_ITERATOR end)
{
    APY_ASSERT(begin <= end);

    auto is_non_zero = [](auto n) { return n != 0; };
    auto non_zero_it = std::find_if(begin, end, is_non_zero);
    std::size_t zero_limbs = std::distance(begin, non_zero_it);
    if (non_zero_it == end) {
        // All limbs are zero limbs
        return APY_LIMB_SIZE_BITS * zero_limbs;
    } else {
        // Some of the limbs are non-zero
        return APY_LIMB_SIZE_BITS * zero_limbs + trailing_zeros_intrinsic(*non_zero_it);
    }
}

//! Return the number of leading signs of a limb vector, minus one.
template <class RANDOM_ACCESS_ITERATOR>
[[maybe_unused, nodiscard]] static APY_INLINE std::size_t
limb_vector_leading_ones(RANDOM_ACCESS_ITERATOR begin, RANDOM_ACCESS_ITERATOR end)
{
    APY_ASSERT(begin <= end);

    auto is_not_all_ones = [](auto n) { return n != apy_limb_t(-1); };
    auto rev_not_all_ones_it = std::find_if(
        std::reverse_iterator(end), std::reverse_iterator(begin), is_not_all_ones
    );
    std::size_t all_ones_limbs = std::distance(rev_not_all_ones_it.base(), end);
    if (rev_not_all_ones_it.base() == begin) {
        // All limbs are ones limbs
        return APY_LIMB_SIZE_BITS * all_ones_limbs;
    } else {
        // Some of the limbs are not all ones
        return APY_LIMB_SIZE_BITS * all_ones_limbs + leading_ones(*rev_not_all_ones_it);
    }
}

//! Quickly count the number of nibbles in an unsigned `apy_limb_t`
template <typename INT_TYPE>
[[maybe_unused, nodiscard]] static APY_INLINE std::size_t nibble_width(INT_TYPE x)
{
    std::size_t bits = bit_width(x);
    if (bits % BITS_PER_NIBBLE == 0) {
        return bits / BITS_PER_NIBBLE;
    } else {
        return bits / BITS_PER_NIBBLE + 1;
    }
}

//! Convert a positive arbitrary size integer array (`std::vector<apy_limb_t>`) to a
//! nibble list. The nibble list contains least significant nibble first. Argument `len`
//! indicates the intended bcd length of the output. When set, no more than
//! `result.rend() - len` zeros will be removed.
[[maybe_unused, nodiscard]] static APY_INLINE std::vector<std::uint8_t>
to_nibble_list(const std::vector<apy_limb_t>& data_array, std::size_t len = 0)
{
    std::vector<std::uint8_t> result {};
    for (apy_limb_t data : data_array) {
        for (unsigned i = 0; i < NIBBLES_PER_LIMB; i++) {
            result.push_back(std::uint8_t((data >> (BITS_PER_NIBBLE * i)) & 0x0F));
        }
    }

    // Remove zero-elements *from the end*, but no more than `keep` elements
    auto is_non_zero = [](auto n) { return n != 0; };
    auto non_zero_it = std::find_if(result.rbegin(), result.rend() - len, is_non_zero);
    result.erase(non_zero_it.base(), result.end());

    // Return result
    return result.size() > 0 ? result : std::vector<std::uint8_t> { 0 };
}

//! Convert a nibble list into a positive integer array
//! (`std::vector<apy_limb_t>`). The nibble list is assumed to have least
//! significant nibble first.
[[maybe_unused, nodiscard]] static APY_INLINE std::vector<apy_limb_t>
from_nibble_list(const std::vector<std::uint8_t>& nibble_list)
{
    // Compute the total number of limbs in the result vector
    std::size_t limbs = nibble_list.size() / NIBBLES_PER_LIMB;
    limbs += nibble_list.size() % NIBBLES_PER_LIMB != 0 ? 1 : 0;

    // Insert one nibble to the limb vector at a time
    std::vector<apy_limb_t> result(limbs, 0);
    for (std::size_t limb_i = 0; limb_i < result.size(); limb_i++) {
        apy_limb_t limb = 0;
        for (std::size_t nbl_i = 0; nbl_i < NIBBLES_PER_LIMB; nbl_i++) {
            auto i = limb_i * NIBBLES_PER_LIMB + nbl_i;
            if (i >= nibble_list.size()) {
                break;
            }
            limb |= (apy_limb_t(nibble_list[i]) & 0xF) << (nbl_i * BITS_PER_NIBBLE);
        }
        result[limb_i] = limb;
    }
    return result;
}

//! Double-Dabble helper class with appropriate methods for performing the
//! double-dabble and reverse double-dabble algorithm.
struct DoubleDabbleList {

    //! Mask with a bit in every position where a nibble starts
    static constexpr apy_limb_t _NIBBLE_MASK = APY_LIMB_SIZE_BITS == 64
        ? apy_limb_t(0x1111111111111111) // 64-bit architecture
        : apy_limb_t(0x11111111);        // 32-bit architecture

    std::vector<apy_limb_t> data { 0 };

    //! Do one iteration of double (double-dabble)
    void do_double(apy_limb_t new_bit)
    {
        // Perform a single bit left shift (double)
        if (apy_inplace_left_shift(data.begin(), data.end(), 1)) {
            data.push_back(1);
        }
        if (new_bit) {
            data[0] |= 0x1;
        }
    }

    //! Do one iteration of dabble (double-dabble)
    void do_dabble()
    {
        for (auto& l : data) {
            // Add 3 to each nibble GEQ 5
            apy_limb_t dabble_mask
                = (((l | l >> 1) & (l >> 2)) | (l >> 3)) & _NIBBLE_MASK;
            l += (dabble_mask << 1) | dabble_mask;
        }
    }

    //! Do one iteration of reverse double (reverse double-dabble)
    void do_reverse_double(apy_limb_t& limb_out)
    {
        limb_out |= apy_inplace_right_shift(data.begin(), data.end(), 1);
    }

    //! Do one iteration of reverse dabble (reverse double-dabble)
    void do_reverse_dabble()
    {
        for (auto& l : data) {
            // Subtract 3 from each nibble GEQ 8
            apy_limb_t dabble_mask = (l >> 3) & _NIBBLE_MASK;
            l -= (dabble_mask << 1) | dabble_mask;
        }
    }
};

//! Double-dabble algorithm for binary->BCD conversion
[[maybe_unused, nodiscard]] static APY_INLINE std::vector<apy_limb_t>
double_dabble(std::vector<apy_limb_t> nibble_data)
{
    if (!nibble_data.size()) {
        return {};
    }

    // Remove zero elements from the back until first non-zero element is found
    // (keep at least one zero at the start)
    auto is_non_zero = [](auto n) { return n != 0; };
    nibble_data.erase(
        std::find_if(nibble_data.rbegin(), nibble_data.rend() - 1, is_non_zero).base(),
        nibble_data.end()
    );

    // Double-dabble algorithm begin
    DoubleDabbleList bcd_list {};
    const auto nibbles_last_limb = nibble_width(nibble_data.back());
    const auto nibbles = nibbles_last_limb
        + APY_LIMB_SIZE_BITS / BITS_PER_NIBBLE * (nibble_data.size() - 1);
    const apy_limb_t new_bit_mask = nibbles_last_limb == 0
        ? apy_limb_t(1) << (APY_LIMB_SIZE_BITS - 1)
        : apy_limb_t(1) << (BITS_PER_NIBBLE * nibbles_last_limb - 1);
    for (std::size_t i = 0; i < BITS_PER_NIBBLE * nibbles; i++) {
        // Shift input data left once
        apy_limb_t new_bit = nibble_data.back() & new_bit_mask;
        apy_inplace_left_shift(nibble_data.begin(), nibble_data.end(), 1);

        // Do the double-dabble (dabble-double)
        bcd_list.do_dabble();
        bcd_list.do_double(new_bit);
    }
    return bcd_list.data;
}

//! Convert a BCD limb vector into a `std::string`.
[[maybe_unused, nodiscard]] static APY_INLINE std::string
bcds_to_string(const std::vector<apy_limb_t>& bcds)
{
    if (bcds.size() == 0) {
        return "";
    }

    // The first limb *should not* be padded with zeros
    std::string result = fmt::format("{:X}", *bcds.crbegin());

    // Any remaining limbs *should* must be zero padded
    for (auto limb_it = bcds.crbegin() + 1; limb_it != bcds.crend(); ++limb_it) {
        result += fmt::format("{:0{}X}", *limb_it, 2 * APY_LIMB_SIZE_BYTES);
    }
    return result;
}

//! Reverse double-dabble algorithm for BCD->binary conversion
[[maybe_unused, nodiscard]] static APY_INLINE std::vector<apy_limb_t>
reverse_double_dabble(const std::vector<std::uint8_t>& bcd_list)
{
    if (bcd_list.size() == 0) {
        return {};
    }

    std::size_t iteration = 0;
    std::vector<apy_limb_t> nibble_data {};
    DoubleDabbleList bcd { from_nibble_list(bcd_list) };
    apy_limb_t new_limb = 0;
    while (
        // As long as there are elements remaining in the BCD list, and we haven't
        // completed a multiple-of-four iterations
        std::any_of(bcd.data.begin(), bcd.data.end(), [](auto n) { return n != 0; })
        || iteration % BITS_PER_NIBBLE != 0) {
        // Right shift the nibble binary data
        if (iteration) {
            new_limb
                = apy_inplace_right_shift(nibble_data.begin(), nibble_data.end(), 1);
        }

        // Insert a new limb to the nibble data vector
        if (iteration % APY_LIMB_SIZE_BITS == 0) {
            nibble_data.insert(nibble_data.begin(), new_limb);
        }

        // Do the (reverse) double-dabble
        bcd.do_reverse_double(nibble_data.back());
        bcd.do_reverse_dabble();

        // Increment iteration counter
        iteration++;
    }

    // Right-adjust the data and return
    auto shft_val
        = (APY_LIMB_SIZE_BITS - (iteration % APY_LIMB_SIZE_BITS)) % APY_LIMB_SIZE_BITS;
    if (iteration && shft_val) {
        apy_inplace_right_shift(nibble_data.begin(), nibble_data.end(), shft_val);
    }

    return nibble_data.size() ? nibble_data : std::vector<apy_limb_t> { 0 };
}

//! Divide the number in a BCD limb vector by two.
[[maybe_unused]] static APY_INLINE void
bcd_limb_vec_div2(std::vector<apy_limb_t>& bcd_list)
{
    if (bcd_list.size() == 0) {
        return;
    }

    // Do a single vector right-shift and possibly prepend the new data
    auto shift_out = apy_inplace_right_shift(bcd_list.begin(), bcd_list.end(), 1);
    if (shift_out) {
        bcd_list.insert(bcd_list.begin(), shift_out);
    }

    // Subtract 3 from each nibble greater than or equal to 8
    for (auto& l : bcd_list) {
        apy_limb_t dabble_mask = (l >> 3) & DoubleDabbleList::_NIBBLE_MASK;
        l -= (dabble_mask << 1) | dabble_mask;
    }
}

//! Multiply the number in a BCD limb vector by two.
[[maybe_unused]] static APY_INLINE void
bcd_limb_vec_mul2(std::vector<apy_limb_t>& bcd_list)
{
    if (bcd_list.size() == 0) {
        return;
    }

    // Add 3 to each nibble greater than or equal to 5
    for (auto& l : bcd_list) {
        apy_limb_t dabble_mask
            = (((l | l >> 1) & (l >> 2)) | (l >> 3)) & DoubleDabbleList::_NIBBLE_MASK;
        l += (dabble_mask << 1) | dabble_mask;
    }

    // Multiply by two
    auto shift_out = apy_inplace_left_shift(bcd_list.begin(), bcd_list.end(), 1);
    if (shift_out) {
        bcd_list.push_back(shift_out);
    }
}

//! Multiply BCD vector (`std::vector<std::uint8_t>`) by two. The first element
//! (`front()`) in the vector is considered LSB.
[[maybe_unused]] static APY_INLINE void bcd_mul2(std::vector<std::uint8_t>& bcd_list)
{
    if (bcd_list.size() == 0) {
        return;
    }

    // Multiply each BCD by two
    bool carry_bit = false;
    for (auto& bcd : bcd_list) {
        if (bcd >= 5) {
            bcd += 3;
        }
        bcd <<= 1;
        bcd += static_cast<std::uint8_t>(carry_bit);
        carry_bit = bcd >= 16;
        bcd &= 0xF;
    }
    if (carry_bit) {
        bcd_list.push_back(1);
    }
}

//! Trim a string from leading whitespace
[[maybe_unused, nodiscard]] static APY_INLINE std::string
string_trim_leading_whitespace(const std::string& str)
{
    static const auto regex = std::regex("^\\s+");
    return std::regex_replace(str, regex, "");
}

//! Trim a string from trailing whitespace
[[maybe_unused, nodiscard]] static APY_INLINE std::string
string_trim_trailing_whitespace(const std::string& str)
{
    static const auto regex = std::regex("\\s+$");
    return std::regex_replace(str, regex, "");
}

//! Trim a string from leading and trailing whitespace
[[maybe_unused, nodiscard]] static APY_INLINE std::string
string_trim_whitespace(const std::string& str)
{
    return string_trim_leading_whitespace(string_trim_trailing_whitespace(str));
}

//! Test if a string is a valid numeric decimal string
[[maybe_unused, nodiscard]] static APY_INLINE bool
is_valid_decimal_numeric_string(const std::string& str)
{
    // Test with validity regex
    const char validity_regex[] = R"((^-?[0-9]+\.?[0-9]*$)|(^-?[0-9]*\.?[0-9]+)$)";
    static const auto regex = std::regex(validity_regex);
    return std::regex_match(str, regex);
}

//! Trim a string from unnecessary leading and trailing zeros, that don't affect
//! numeric value of the string. This function also attaches a zero to the string
//! if it starts with a decimal dot, and it removes the decimal dot if no digit
//! after it affects its value (e.g., 0.00 == 0).
[[maybe_unused, nodiscard]] static APY_INLINE std::string
string_trim_zeros(const std::string& str)
{
    std::string result = str;

    // Remove all leading zeros
    static const auto regex = std::regex("^0*");
    result = std::regex_replace(result, regex, "");

    // Remove all trailing zeros, after a decimal dot
    while (result.find('.') != std::string::npos && result.back() == '0') {
        result.pop_back();
    }

    // Decimal point at the end?
    if (result.size() && result.back() == '.') {
        // Erase it
        result.pop_back();
    }

    // Decimal point in the start?
    if (result.size() && result.front() == '.') {
        // Append a zero
        result.insert(0, "0");
    }

    // Return the result
    return result.size() ? result : "0";
}

//! Perform arithmetic right shift on a limb vector.
template <LimbWidth WIDTH = LimbWidth::MULTI_LIMB, class RANDOM_ACCESS_ITERATOR>
[[maybe_unused]] static APY_INLINE void limb_vector_asr(
    RANDOM_ACCESS_ITERATOR it_begin, RANDOM_ACCESS_ITERATOR it_end, unsigned shift_amnt
)
{
    APY_ASSERT(it_begin < it_end);

    if constexpr (WIDTH == LimbWidth::SINGLE_LIMB) {
        const unsigned shift = std::min<unsigned>(shift_amnt, APY_LIMB_SIZE_BITS - 1);
        *it_begin = apy_limb_signed_t(*it_begin) >> shift;
        return;
    } else if constexpr (WIDTH == LimbWidth::DOUBLE_LIMB) {
        constexpr unsigned W = APY_LIMB_SIZE_BITS;
        const auto hi = apy_limb_signed_t(it_begin[1]);
        if (shift_amnt >= W) {
            it_begin[0] = hi >> std::min(shift_amnt - W, W - 1);
            it_begin[1] = hi >> (W - 1);
        } else if (shift_amnt) {
            it_begin[0]
                = (it_begin[0] >> shift_amnt) | (it_begin[1] << (W - shift_amnt));
            it_begin[1] = hi >> shift_amnt;
        }
        return;
    }

    const std::size_t vec_size = std::distance(it_begin, it_end);
    if (vec_size == 1) {
        return limb_vector_asr<LimbWidth::SINGLE_LIMB>(it_begin, it_end, shift_amnt);
    } else if (vec_size == 2) {
        return limb_vector_asr<LimbWidth::DOUBLE_LIMB>(it_begin, it_end, shift_amnt);
    }
    if (!shift_amnt) {
        return;
    }

    apy_limb_t sign_limb = apy_limb_signed_t(*(it_end - 1)) >> (APY_LIMB_SIZE_BITS - 1);
    unsigned limb_skip = shift_amnt / APY_LIMB_SIZE_BITS;
    if (limb_skip >= vec_size) {
        std::fill(it_begin, it_end, sign_limb);
        return; // early return
    } else if (limb_skip) {
        std::copy(it_begin + limb_skip, it_end, it_begin);
        std::fill(it_end - limb_skip, it_end, sign_limb);
    }

    // Perform the in-limb shifting
    unsigned limb_shift = shift_amnt % APY_LIMB_SIZE_BITS;
    if (limb_shift) {
        apy_inplace_right_shift(
            it_begin,  // dst/src
            it_end,    // limb vector end
            limb_shift // shift amount
        );

        // Sign extend the most significant bits
        if (sign_limb) {
            *(it_end - 1)
                |= ~((apy_limb_t(1) << (APY_LIMB_SIZE_BITS - limb_shift)) - 1);
        }
    }
}

//! Perform logical right shift on a limb vector.
template <class RANDOM_ACCESS_ITERATOR>
[[maybe_unused]] static APY_INLINE void limb_vector_lsr(
    RANDOM_ACCESS_ITERATOR it_begin, RANDOM_ACCESS_ITERATOR it_end, unsigned shift_amnt
)
{
    APY_ASSERT(it_begin < it_end);

    // Return early if no shift or no vector
    if (!shift_amnt) {
        return;
    }

    std::size_t vec_size = std::distance(it_begin, it_end);
    unsigned limb_skip = shift_amnt / APY_LIMB_SIZE_BITS;
    if (limb_skip >= vec_size) {
        std::fill(it_begin, it_end, 0);
        return; // early return
    } else if (limb_skip) {
        std::copy(it_begin + limb_skip, it_end, it_begin);
        std::fill(it_end - limb_skip, it_end, 0);
    }

    unsigned limb_shift = shift_amnt % APY_LIMB_SIZE_BITS;
    // Perform the in-limb shifting
    if (limb_shift) {
        apy_inplace_right_shift(
            it_begin,  // dst/src
            it_end,    // limb vector end
            limb_shift // shift amount
        );
    }
}

//! Perform logical left shift on a limb vector.
template <class RANDOM_ACCESS_ITERATOR>
static APY_INLINE void limb_vector_lsl_inner(
    RANDOM_ACCESS_ITERATOR it_begin,
    RANDOM_ACCESS_ITERATOR it_end,
    unsigned int limb_skip,
    unsigned int limb_shift
)
{
    APY_ASSERT(it_begin < it_end);

    if (limb_skip) {
        std::copy_backward(it_begin, it_end - limb_skip, it_end);
        std::fill(it_begin, it_begin + limb_skip, 0);
    }

    // Perform the in-limb shifting
    if (limb_shift) {
        apy_inplace_left_shift(
            it_begin,  // src/dst
            it_end,    // limb vector size
            limb_shift // shift amount
        );
    }
}

//! Perform logical left shift on a limb vector.
template <LimbWidth WIDTH = LimbWidth::MULTI_LIMB, class RANDOM_ACCESS_ITERATOR>
[[maybe_unused]] static APY_INLINE void limb_vector_lsl(
    RANDOM_ACCESS_ITERATOR it_begin, RANDOM_ACCESS_ITERATOR it_end, unsigned shift_amnt
)
{
    APY_ASSERT(it_begin < it_end);

    if constexpr (WIDTH == LimbWidth::SINGLE_LIMB) {
        *it_begin = shift_amnt < APY_LIMB_SIZE_BITS ? *it_begin << shift_amnt : 0;
        return;
    } else if constexpr (WIDTH == LimbWidth::DOUBLE_LIMB) {
        constexpr unsigned W = APY_LIMB_SIZE_BITS;
        if (shift_amnt >= W) {
            it_begin[1] = shift_amnt < 2 * W ? it_begin[0] << (shift_amnt - W) : 0;
            it_begin[0] = 0;
        } else if (shift_amnt) {
            it_begin[1]
                = (it_begin[1] << shift_amnt) | (it_begin[0] >> (W - shift_amnt));
            it_begin[0] <<= shift_amnt;
        }
        return;
    }

    const auto vec_size = std::distance(it_begin, it_end);
    if (vec_size == 1) {
        return limb_vector_lsl<LimbWidth::SINGLE_LIMB>(it_begin, it_end, shift_amnt);
    } else if (vec_size == 2) {
        return limb_vector_lsl<LimbWidth::DOUBLE_LIMB>(it_begin, it_end, shift_amnt);
    }
    if (!shift_amnt) {
        return;
    }

    unsigned int limb_skip = shift_amnt / APY_LIMB_SIZE_BITS;
    if (std::ptrdiff_t(limb_skip) >= vec_size) {
        std::fill(it_begin, it_end, 0);
        return; // early return
    }
    unsigned limb_shift = shift_amnt % APY_LIMB_SIZE_BITS;
    limb_vector_lsl_inner(it_begin, it_end, limb_skip, limb_shift);
}

//! Test if positive integer value in limb vector is greater than or equal to a
//! non-negative power-of-two (>= 2 ^ `n` for unsigned `n`)
template <class RANDOM_ACCESS_ITERATOR>
[[maybe_unused, nodiscard]] static APY_INLINE bool limb_vector_gte_pow2(
    RANDOM_ACCESS_ITERATOR it_begin, RANDOM_ACCESS_ITERATOR it_end, unsigned n
)
{
    APY_ASSERT(it_begin <= it_end);

    unsigned bit_idx = n % APY_LIMB_SIZE_BITS;
    unsigned limb_idx = n / APY_LIMB_SIZE_BITS;
    std::size_t n_limbs = std::distance(it_begin, it_end);

    if (limb_idx >= n_limbs) {
        // The power-of-two is outside of the limb vector range
        return false;
    }

    // In the first limb, test for `bit_idx` up-to `APY_LIMB_SIZE_BITS - 1`
    apy_limb_t mask = ~((apy_limb_t(1) << bit_idx) - 1);
    if (mask & it_begin[limb_idx]) {
        return true;
    }

    // In the remaining limbs, test if any bit at all is set
    bool found
        = std::any_of(it_begin + limb_idx + 1, it_begin + n_limbs, [](apy_limb_t l) {
              return l != 0;
          });
    return found;
}

//! Test if the two's complement value of `src1` is smaller than that of `src2`
template <class RANDOM_ACCESS_ITERATOR1, class RANDOM_ACCESS_ITERATOR2>
[[maybe_unused, nodiscard]] static APY_INLINE bool limb_vector_signed_less_than(
    RANDOM_ACCESS_ITERATOR1 src1, RANDOM_ACCESS_ITERATOR2 src2, std::size_t limbs
)
{
    static_assert(std::is_same_v<remove_cvref_t<decltype(*src1)>, apy_limb_t>);
    static_assert(std::is_same_v<remove_cvref_t<decltype(*src2)>, apy_limb_t>);
    APY_ASSERT(limbs > 0);

    if (src1[limbs - 1] != src2[limbs - 1]) {
        return apy_limb_signed_t(src1[limbs - 1]) < apy_limb_signed_t(src2[limbs - 1]);
    } else {
        for (std::size_t i = limbs - 1; i--;) {
            if (src1[i] != src2[i]) {
                bool is_negative = apy_limb_signed_t(src1[limbs - 1]) < 0;
                return is_negative
                    ? apy_limb_signed_t(src1[i]) < apy_limb_signed_t(src2[i])
                    : apy_limb_t(src1[i]) < apy_limb_t(src2[i]);
            }
        }
    }
    return false;
}

//! Increment after rounding, discarding any carry beyond the working width.
template <LimbWidth WIDTH, class It>
static APY_INLINE void limb_vector_increment(It begin, [[maybe_unused]] It end)
{
    if constexpr (WIDTH == LimbWidth::SINGLE_LIMB) {
        ++*begin;
    } else if constexpr (WIDTH == LimbWidth::DOUBLE_LIMB) {
        ++begin[0];
        begin[1] += (begin[0] == 0);
    } else {
        apy_inplace_addition_single_limb(begin, end, 1);
    }
}

//! Add a power-of-two (2 ^ `n`) onto a limb vector. Return carry out.
template <class RANDOM_ACCESS_ITERATOR>
[[maybe_unused]] static APY_INLINE apy_limb_t limb_vector_add_pow2(
    RANDOM_ACCESS_ITERATOR it_begin, RANDOM_ACCESS_ITERATOR it_end, unsigned n
)
{
    APY_ASSERT(it_begin < it_end);

    unsigned limb_idx = n / APY_LIMB_SIZE_BITS;
    std::size_t limbs = std::distance(it_begin, it_end);
    if (limb_idx < limbs) {
        apy_limb_t term_limb = apy_limb_t(1) << (n % APY_LIMB_SIZE_BITS);
        return apy_inplace_addition_single_limb(
            it_begin + limb_idx, // dst
            it_end,              // dst end
            term_limb            // src2
        );
    }
    return 0;
}

//! Return the `bits` specifier from user provided optional bit specifiers.
//! Throws `nb::value_error` if the resulting number of bits is less than or equal to
//! zero, or if not exactly two of three bit specifiers are set.
[[maybe_unused, nodiscard]] static APY_INLINE int bits_from_optional(
    std::optional<int> bits, std::optional<int> int_bits, std::optional<int> frac_bits
)
{
    int n_bit_spec = bits.has_value() + int_bits.has_value() + frac_bits.has_value();
    if (n_bit_spec != 2) {
        throw nanobind::value_error(
            "Fixed-point bit specification needs exactly two of three bit specifiers "
            "(`bits`, `int_bits`, `frac_bits`) set"
        );
    }

    int result = bits.has_value() ? *bits : *int_bits + *frac_bits;
    if (result <= 0) {
        throw nanobind::value_error(
            "Fixed-point bit specification needs a positive integer bit-size (>= 1 bit)"
        );
    }

    return result;
}

[[maybe_unused, nodiscard]] static APY_INLINE APyFixedSpec fixed_spec_from_optional(
    std::optional<int> bits, std::optional<int> int_bits, std::optional<int> frac_bits
)
{
    const int width = bits_from_optional(bits, int_bits, frac_bits);
    return { width, int_bits ? *int_bits : width - *frac_bits };
}

//! Return a two-tuple of ints (`bits`, `int_bits`) for a set of optional
//! bit-specifiers used in the casting context. Throws `nanobind::value_error` if
//! parameters do not add up, or if resulting `bits` is smaller than or equal to zero.
[[maybe_unused, nodiscard]] static APY_INLINE std::tuple<int, int>
bits_from_optional_cast(
    std::optional<int> bits,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    int current_bits,
    int current_int_bits
)
{
    std::optional<std::tuple<int, int>> result = std::nullopt;
    int n_bit_spec = bits.has_value() + int_bits.has_value() + frac_bits.has_value();
    if (n_bit_spec == 1 && !bits.has_value()) {
        if (int_bits.has_value()) {
            result = { current_bits - current_int_bits + *int_bits, *int_bits };
        } else { /* frac_bits.has_value() */
            result = { current_int_bits + *frac_bits, current_int_bits };
        }
    } else if (n_bit_spec == 2) {
        if (bits.has_value()) {
            result = { *bits, int_bits.has_value() ? *int_bits : *bits - *frac_bits };
        } else { /* int_bits.has_value() && frac_bits.has_value() */
            result = { *int_bits + *frac_bits, *int_bits };
        }
    }

    if (!result.has_value() || std::get<0>(*result) <= 0) {
        throw nanobind::value_error(
            "Fixed-point casting bit specification needs exactly one of `int_bits` or "
            "`frac_bits` set, or exactly two of three specifiers (`bits`, `int_bits`, "
            "`frac_bits`) set"
        );
    }

    return *result;
}

//! Test if two's complement value in a limb vector is negative
template <class RANDOM_ACCESS_ITERATOR>
[[maybe_unused, nodiscard]] static APY_INLINE bool limb_vector_is_negative(
    RANDOM_ACCESS_ITERATOR cbegin_it, RANDOM_ACCESS_ITERATOR cend_it
)
{
    (void)cbegin_it;
    APY_ASSERT(cbegin_it < cend_it);
    return apy_limb_signed_t(*std::prev(cend_it)) < 0;
}

//! Test if the stored value of a limb vector is zero (all limbs are zero)
template <class RANDOM_ACCESS_ITERATOR>
[[maybe_unused, nodiscard]] static APY_INLINE bool
limb_vector_is_zero(RANDOM_ACCESS_ITERATOR cbegin_it, RANDOM_ACCESS_ITERATOR cend_it)
{
    APY_ASSERT(cbegin_it <= cend_it);
    return std::all_of(cbegin_it, cend_it, [](auto n) { return n == 0; });
}

//! Reduce the first `n` bits in a limb vector over bitwise `or`. Return bool.
//! Unconditionally Return `false` when `n == 0`. Undefined behaviour if `n` is
//! greater than the number of bits in the limb vector.
template <LimbWidth WIDTH = LimbWidth::MULTI_LIMB, class RANDOM_ACCESS_ITERATOR>
[[maybe_unused, nodiscard]] static APY_INLINE bool limb_vector_or_reduce(
    RANDOM_ACCESS_ITERATOR cbegin_it, RANDOM_ACCESS_ITERATOR cend_it, unsigned n
)
{
    (void)cend_it;
    APY_ASSERT(cbegin_it < cend_it);
    APY_ASSERT(
        std::size_t(std::distance(cbegin_it, cend_it)) * APY_LIMB_SIZE_BITS >= n
    );

    if constexpr (WIDTH != LimbWidth::MULTI_LIMB) {
        if constexpr (WIDTH == LimbWidth::DOUBLE_LIMB) {
            if (n > APY_LIMB_SIZE_BITS) {
                return *cbegin_it != 0
                    || limb_vector_or_reduce<LimbWidth::SINGLE_LIMB>(
                        cbegin_it + 1, cend_it, n - APY_LIMB_SIZE_BITS
                    );
            }
        }
        APY_ASSERT(n <= APY_LIMB_SIZE_BITS);
        const apy_limb_t mask
            = n == APY_LIMB_SIZE_BITS ? APY_NUMBER_MASK : (apy_limb_t(1) << n) - 1;
        return (*cbegin_it & mask) != 0;
    }

    // The full limbs can be reduced as full integers
    const unsigned full_limbs = n / APY_LIMB_SIZE_BITS;
    bool found = std::any_of(cbegin_it, cbegin_it + full_limbs, [](apy_limb_t l) {
        return l != 0;
    });
    if (found) {
        return true;
    }

    const unsigned last_limb_bits = n % APY_LIMB_SIZE_BITS;
    // The last limb must be masked
    if (last_limb_bits) {
        apy_limb_t last_limb = *(cbegin_it + full_limbs);
        apy_limb_t limb_mask = (apy_limb_t(1) << last_limb_bits) - 1;
        if (last_limb & limb_mask) {
            return true;
        }
    }

    return false;
}

//! Test if the `n` -th bit (zero indexed) is set in a limb vector. Undefined behaviour
//! if bit `n` is located outside the limb vector.
template <LimbWidth WIDTH = LimbWidth::MULTI_LIMB, class RANDOM_ACCESS_ITERATOR>
[[maybe_unused, nodiscard]] static APY_INLINE bool limb_vector_test_bit(
    RANDOM_ACCESS_ITERATOR cbegin_it, RANDOM_ACCESS_ITERATOR cend_it, unsigned n
)
{
    (void)cend_it;
    APY_ASSERT(cbegin_it < cend_it);
    APY_ASSERT(std::size_t(std::distance(cbegin_it, cend_it)) * APY_LIMB_SIZE_BITS > n);
    if constexpr (WIDTH == LimbWidth::SINGLE_LIMB) {
        return (*cbegin_it >> n) & 1;
    }

    unsigned bit_idx = n % APY_LIMB_SIZE_BITS;
    unsigned limb_idx = WIDTH == LimbWidth::DOUBLE_LIMB
        ? unsigned(n >= APY_LIMB_SIZE_BITS)
        : n / APY_LIMB_SIZE_BITS;
    apy_limb_t mask = apy_limb_t(1) << bit_idx;
    apy_limb_t limb = cbegin_it[limb_idx];
    return mask & limb;
}

//! Compute two's complement negative value and place onto `res_out`
template <class RANDOM_ACCESS_ITERATOR_IN, class RANDOM_ACCESS_ITERATOR_OUT>
[[maybe_unused]] static APY_INLINE apy_limb_t limb_vector_negate(
    RANDOM_ACCESS_ITERATOR_IN cbegin_it,
    RANDOM_ACCESS_ITERATOR_IN cend_it,
    RANDOM_ACCESS_ITERATOR_OUT res_it
)
{
    APY_ASSERT(cbegin_it < cend_it);
    return apy_negate(cbegin_it, cend_it, res_it);
}

//! Take the two's complement negative value of a limb vector inplace
template <class RANDOM_ACCESS_ITERATOR_IN>
[[maybe_unused]] static APY_INLINE apy_limb_t limb_vector_negate_inplace(
    RANDOM_ACCESS_ITERATOR_IN cbegin_it, RANDOM_ACCESS_ITERATOR_IN cend_it
)
{
    APY_ASSERT(cbegin_it < cend_it);
    return apy_inplace_negate(cbegin_it, cend_it);
}

//! Add an LSB to a limb vector inplace
template <class RANDOM_ACCESS_ITERATOR_IN>
[[maybe_unused]] static APY_INLINE apy_limb_t limb_vector_add_one_lsb_inplace(
    RANDOM_ACCESS_ITERATOR_IN cbegin_it, RANDOM_ACCESS_ITERATOR_IN cend_it
)
{
    APY_ASSERT(cbegin_it < cend_it);
    return apy_inplace_add_one_lsb(cbegin_it, cend_it);
}

//! Take the two's complement absolute value of a limb vector and place onto `res_out`.
//! Return `true` if the argument is negative, and `false` otherwise.
template <class RANDOM_ACCESS_ITERATOR_IN, class RANDOM_ACCESS_ITERATOR_OUT>
[[maybe_unused]] static APY_INLINE bool limb_vector_abs(
    RANDOM_ACCESS_ITERATOR_IN cbegin_it,
    RANDOM_ACCESS_ITERATOR_IN cend_it,
    RANDOM_ACCESS_ITERATOR_OUT res_it
)
{
    bool is_negative = apy_limb_signed_t(*std::prev(cend_it)) < 0;
    if (is_negative) {
        limb_vector_negate(cbegin_it, cend_it, res_it);
    } else {
        std::copy(cbegin_it, cend_it, res_it);
    }
    return is_negative;
}

//! Test if the bits in a limb vector are all zeros starting from bit `n` (zero
//! indexed). Bit `n` is assumed to be located in the first limb.
template <class RANDOM_ACCESS_ITERATOR>
[[maybe_unused]] static APY_INLINE bool limb_vector_all_zeros(
    RANDOM_ACCESS_ITERATOR cbegin_it, RANDOM_ACCESS_ITERATOR cend_it, unsigned n = 0
)
{
    apy_limb_t mask = ~((apy_limb_t(1) << n) - 1);
    if (*cbegin_it & mask) {
        // One or more bits in the masked first limb are non-zero
        return false;
    } else {
        return std::all_of(cbegin_it + 1, cend_it, [](auto l) { return l == 0; });
    }
}

//! Test if the bits in a limb vector are all ones starting from bit `n` (zero indexed).
//! Bit `n` is assumed to be located in the first limb.
template <class RANDOM_ACCESS_ITERATOR>
[[maybe_unused]] static APY_INLINE bool limb_vector_all_ones(
    RANDOM_ACCESS_ITERATOR cbegin_it, RANDOM_ACCESS_ITERATOR cend_it, unsigned n = 0
)
{
    apy_limb_t mask = ~((apy_limb_t(1) << n) - 1);
    if (~*cbegin_it & mask) {
        // One or more bits in the masked first limb are non-ones
        return false;
    } else {
        // Test if remaining limbs are all full one limbs
        return std::all_of(cbegin_it + 1, cend_it, [](auto l) {
            return l == apy_limb_t(-1);
        });
    }
}

//! Copy limbs from `src` to `dst` and possibly sign extend the data in `dst`
template <typename RANDOM_ACCESS_ITERATOR_IN, typename RANDOM_ACCESS_ITERATOR_OUT>
[[maybe_unused]] static APY_INLINE void limb_vector_copy_n_sign_extend(
    RANDOM_ACCESS_ITERATOR_IN src_begin,
    std::size_t src_n,
    RANDOM_ACCESS_ITERATOR_OUT dst_begin,
    std::size_t dst_n
)
{
    std::copy_n(src_begin, std::min(src_n, dst_n), dst_begin);
    if (src_n < dst_n) {
        bool is_negative = limb_vector_is_negative(src_begin, src_begin + src_n);
        std::fill_n(dst_begin + src_n, dst_n - src_n, is_negative ? -1 : 0);
    }
}

//! Copy limbs from `src` to `dst` and possibly sign extend the data in `dst`
template <typename RANDOM_ACCESS_ITERATOR_IN, typename RANDOM_ACCESS_ITERATOR_OUT>
[[maybe_unused]] static APY_INLINE void limb_vector_copy_sign_extend(
    RANDOM_ACCESS_ITERATOR_IN src_begin,
    RANDOM_ACCESS_ITERATOR_IN src_end,
    RANDOM_ACCESS_ITERATOR_OUT dst_begin,
    RANDOM_ACCESS_ITERATOR_OUT dst_end
)
{
    APY_ASSERT(src_begin <= src_end);
    APY_ASSERT(dst_begin <= dst_end);
    std::size_t src_n = std::distance(src_begin, src_end);
    std::size_t dst_n = std::distance(dst_begin, dst_end);
    limb_vector_copy_n_sign_extend(src_begin, src_n, dst_begin, dst_n);
}

//! Read an unsigned 64-bit value from a limb vector. If `APY_LIMB_SIZE_BITS == 64`,
//! this results in a normal vector read without bounds checking. If `APY_LIMB_SIZE_BITS
//! == 32`, the second 32-bits limb is bound-checked and the result upper 32-bits are
//! zeroed if out-of-bounds.
template <typename VECTOR_TYPE>
[[maybe_unused, nodiscard]] static APY_INLINE std::uint64_t
limb_vector_to_uint64(const VECTOR_TYPE& limb_vec, std::size_t n)
{
    static_assert(APY_LIMB_SIZE_BITS == 32 || APY_LIMB_SIZE_BITS == 64);
    if constexpr (APY_LIMB_SIZE_BITS == 64) {
        // No bound-checking for 64-bit limbs
        return std::uint64_t(limb_vec[n]);
    } else { /* APY_LIMB_SIZE_BITS == 32 */
        if (n + 1 < limb_vec.size()) {
            return std::uint64_t(limb_vec[n]) | (std::uint64_t(limb_vec[n + 1]) << 32);
        } else {
            return std::uint64_t(limb_vec[n]);
        }
    }
}

//! Convert a limb vector into a 64-bit limb vector. This is useful to get consistent
//! pickling support between 64-bit and 32-bit platforms.
template <typename RANDOM_ACCESS_IT>
[[maybe_unused, nodiscard]] static APY_INLINE std::vector<std::uint64_t>
limb_vector_to_u64_vec(RANDOM_ACCESS_IT begin_it, RANDOM_ACCESS_IT end_it)
{
    static_assert(APY_LIMB_SIZE_BITS == 64 || APY_LIMB_SIZE_BITS == 32);
    APY_ASSERT(begin_it <= end_it);

    if constexpr (APY_LIMB_SIZE_BITS == 64) {
        return std::vector<uint64_t>(begin_it, end_it);
    } else { /* APY_LIMB_SIZE_BITS == 32 */
        std::size_t src_nitems = std::distance(begin_it, end_it);
        std::vector<uint64_t> limb64_vec(src_nitems / 2 + src_nitems % 2);
        VECTORIZE_LOOP
        for (std::size_t i = 0; i < src_nitems / 2; i++) {
            std::uint64_t limb64_hi = std::uint64_t(*(begin_it + 2 * i + 1)) << 32;
            std::uint64_t limb64_lo = std::uint64_t(*(begin_it + 2 * i + 0)) << 0;
            limb64_vec[i] = limb64_hi | limb64_lo;
        }
        if (src_nitems % 2) {
            std::uint64_t limb64 = std::int64_t(apy_limb_signed_t(*(end_it - 1)));
            limb64_vec.back() = limb64;
        }
        return limb64_vec;
    }
}

template <typename VEC_RETURN_TYPE, typename RANDOM_ACCESS_IT>
[[maybe_unused, nodiscard]] static APY_INLINE VEC_RETURN_TYPE
limb_vector_from_u64_vec(RANDOM_ACCESS_IT begin_it, RANDOM_ACCESS_IT end_it)
{
    static_assert(APY_LIMB_SIZE_BITS == 64 || APY_LIMB_SIZE_BITS == 32);
    APY_ASSERT(begin_it <= end_it);

    if constexpr (APY_LIMB_SIZE_BITS == 64) {
        return VEC_RETURN_TYPE(begin_it, end_it);
    } else {
        std::size_t n_limbs = 2 * std::distance(begin_it, end_it);
        VEC_RETURN_TYPE res(n_limbs);
        VECTORIZE_LOOP
        for (std::size_t i = 0; i < n_limbs / 2; i++) {
            res[2 * i + 0] = (*(begin_it + i)) >> 0;
            res[2 * i + 1] = (*(begin_it + i)) >> 32;
        }
        return res;
    }
}

template <typename VEC_RETURN_TYPE, typename VEC_INPUT_TYPE>
[[maybe_unused, nodiscard]] static APY_INLINE VEC_RETURN_TYPE
limb_vector_from_u64_vec(const VEC_INPUT_TYPE& vec)
{
    return limb_vector_from_u64_vec<VEC_RETURN_TYPE>(std::begin(vec), std::end(vec));
}

//! Construct a Python tuple-literal string from a vector of `T`. The type `T` must be
//! convertible to string through both a `std::stringstream` and `fmt::format({})`.
template <typename T> std::string tuple_string_from_vec(const std::vector<T>& vec)
{
    if (vec.size() == 0) {
        return "()";
    } else if (vec.size() == 1) {
        return fmt::format("({},)", vec[0]);
    } else {
        std::stringstream ss;
        ss << "(";
        for (auto& d : vec) {
            ss << d << ", ";
        }
        return ss.str().substr(0, ss.str().length() - 2).append(")");
    }
}

//! Multiply two `std::size_t`, throwing `nanobind::value_error` on overflow.
[[maybe_unused]] static APY_INLINE std::size_t
checked_size_mul(std::size_t a, std::size_t b)
{
    if (a != 0 && b > std::numeric_limits<std::size_t>::max() / a) {
        throw nanobind::value_error("checked_size_mul: size overflow");
    }
    return a * b;
}

//! Fold a shape under multiplication. Throws `nanobind::value_error` on overflow.
[[maybe_unused]] static APY_INLINE std::size_t fold_shape(
    std::vector<std::size_t>::const_iterator cbegin,
    std::vector<std::size_t>::const_iterator cend
)
{
    std::size_t result = 1;
    for (auto it = cbegin; it != cend; ++it) {
        result = checked_size_mul(result, *it);
    }
    return result;
}

//! Fold a shape under multiplication
[[maybe_unused]] static APY_INLINE std::size_t
fold_shape(const std::vector<std::size_t>& shape)
{
    return fold_shape(std::cbegin(shape), std::cend(shape));
}

//! Compute the strides from a shape
[[maybe_unused]] static APY_INLINE std::vector<std::size_t>
strides_from_shape(const std::vector<std::size_t>& shape, std::size_t acc_base = 1)
{
    std::vector<std::size_t> strides(shape.size());
    for (std::size_t i = shape.size(); i-- > 0;) {
        strides[i] = acc_base;
        acc_base *= shape[i];
    }
    return strides;
}

// Advance a storage offset in traversal order. Add axes from innermost to
// outermost; a zero step repeats the same data along a broadcast dimension.
class StridedTraversal {
    struct Axis {
        std::size_t length, step, rewind, index = 0;
    };
    std::vector<Axis> axes;
    std::size_t position = 0;

public:
    explicit StridedTraversal(std::size_t ndim) { axes.reserve(ndim); }

    void add_axis(std::size_t length, std::size_t step)
    {
        if (length > 1) {
            axes.push_back({ length, step, (length - 1) * step });
        }
    }

    // Outer zero-stride axes merely repeat the entire traversal.
    void trim_outer_repeats()
    {
        while (!axes.empty() && !axes.back().step) {
            axes.pop_back();
        }
    }

    std::size_t next()
    {
        const auto current = position;
        for (auto& axis : axes) {
            if (++axis.index < axis.length) {
                position += axis.step;
                break;
            }
            axis.index = 0;
            position -= axis.rewind;
        }
        return current;
    }
};

//! In-place multi-limb swap function
template <typename RANDOM_ACCESS_ITERATOR_INOUT>
[[maybe_unused]] static APY_INLINE void multi_limb_swap(
    RANDOM_ACCESS_ITERATOR_INOUT a_it,
    RANDOM_ACCESS_ITERATOR_INOUT b_it,
    std::size_t itemsize
)
{
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < itemsize; i++) {
        std::swap(*(a_it + i), *(b_it + i));
    }
}

//! In-place multi-limb reverse function
template <typename RANDOM_ACCESS_ITERATOR_INOUT>
[[maybe_unused]] static APY_INLINE void multi_limb_reverse(
    RANDOM_ACCESS_ITERATOR_INOUT begin_it,
    RANDOM_ACCESS_ITERATOR_INOUT end_it,
    std::size_t itemsize
)
{
    APY_ASSERT(begin_it <= end_it);
    auto n_items = std::distance(begin_it, end_it) / itemsize;
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < (n_items + 1) / 2; i++) {
        auto it1 = begin_it + (i * itemsize);
        auto it2 = begin_it + itemsize * (n_items - i - 1);
        multi_limb_swap(it1, it2, itemsize);
    }
}

//! Get the convolutional properties `len`, `n_left`, and `n_right` (in that order) from
//! a string of either "full", "same", or "valid". Throws a `nanobind::value_error` if
//! the string is anything else.
template <typename APY_ARRAY>
[[maybe_unused]] static APY_INLINE std::tuple<std::size_t, std::size_t, std::size_t>
get_conv_lengths(const ConvolutionMode mode, const APY_ARRAY& a, const APY_ARRAY& b)
{
    std::size_t len, n_left, n_right;
    switch (mode) {
    case ConvolutionMode::FULL:
        len = a->shape()[0] + b->shape()[0] - 1;
        n_left = b->shape()[0] - 1;
        n_right = b->shape()[0] - 1;
        break;
    case ConvolutionMode::SAME:
        len = a->shape()[0];
        n_left = b->shape()[0] / 2;
        n_right = b->shape()[0] - n_left - 1;
        break;
    case ConvolutionMode::VALID:
        len = a->shape()[0] - b->shape()[0] + 1;
        n_left = 0;
        n_right = 0;
        break;
    default:
        throw nanobind::value_error("Unknown convolution mode. Did you pass an 'int'?");
    }
    return { len, n_left, n_right };
}

//! Get the convolutional mode from a string of either "full", "same", or "valid".
//! Throws a `nanobind::value_error` if the string is anything else.
[[maybe_unused]] static APY_INLINE ConvolutionMode
get_conv_mode(const std::string& mode)
{
    if (mode == "full") {
        return ConvolutionMode::FULL;
    } else if (mode == "same") {
        return ConvolutionMode::SAME;
    } else if (mode == "valid") {
        return ConvolutionMode::VALID;
    } else {
        auto msg = fmt::format("mode='{}' not in 'full', 'same', or 'valid'", mode);
        throw nanobind::value_error(msg.c_str());
    }
}

//! Macro for creating a void-specialization state-less functor `FUNCTOR_NAME` from a
//! function `FUNC_NAME`. The void-specialization functor allows template argument
//! deduction to be performed once its function is called. Neat!
#define CREATE_FUNCTOR_FROM_FUNC(FUNCTOR_NAME, FUNC_NAME)                              \
    template <typename... T> struct FUNCTOR_NAME { };                                  \
    template <> struct FUNCTOR_NAME<> {                                                \
        template <typename... T> auto operator()(T... t) const                         \
        {                                                                              \
            return FUNC_NAME(t...);                                                    \
        }                                                                              \
    }

CREATE_FUNCTOR_FROM_FUNC(apy_add_n_functor, apy_addition_same_length);
CREATE_FUNCTOR_FROM_FUNC(apy_sub_n_functor, apy_subtraction_same_length);

CREATE_FUNCTOR_FROM_FUNC(apy_add_2_functor, apy_addition_length_two);
CREATE_FUNCTOR_FROM_FUNC(apy_sub_2_functor, apy_subtraction_length_two);

//! Type-dependant `false` value. Can be used as a `false` value in a static assertion
//! as `static_assert(always_false_v)` without triggering ill-formed behaviour.
template <typename> inline constexpr bool always_false_v = false;

//! Test if two types `T` and `U` are equal, ignoring references and const-volatile
//! qualifiers. The expression `is_same_type<T, U>::value` equals `true` if `T` and `V`
//! are equal types and `false` otherwise.
template <typename T, typename U> struct is_same_type {
    static constexpr bool value = std::is_same_v<
        std::remove_cv_t<std::remove_reference_t<T>>,
        std::remove_cv_t<std::remove_reference_t<U>>>;
};

template <typename T, typename U>
constexpr bool is_same_type_v = is_same_type<T, U>::value;

#endif // _APYTYPES_UTIL_H
