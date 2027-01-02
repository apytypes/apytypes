/*
 * C++-compatible bit fiddling with IEEE-754 floating-point numbers. Heavily inspired by
 * the GLIBC `ieee754.h`. Portable and relies on C++17.
 *
 * Author: Mikael Henriksson (2024)
 */

#ifndef _CXX_IEEE754_FIDDLE
#define _CXX_IEEE754_FIDDLE

#include "apytypes_fwd.h"
#include <cstdint> // std::uint64_t
#include <cstring> // std::memcpy
#include <limits>  // std::numeric_limits

// Copying the native representation preserves the IEEE-754 bit positions on both
// big- and little-endian systems when double and uint64_t use the same byte order.
static_assert(std::numeric_limits<double>::is_iec559);
static_assert(sizeof(double) == sizeof(std::uint64_t));
#if defined(__FLOAT_WORD_ORDER__) && defined(__BYTE_ORDER__)
static_assert(
    __FLOAT_WORD_ORDER__ == __BYTE_ORDER__,
    "APyTypes requires double and uint64_t to use the same word order"
);
#endif

[[maybe_unused]] static APY_INLINE std::uint64_t type_pun_double_to_uint64_t(double d)
{
    std::uint64_t double_pun;
    std::memcpy(&double_pun, &d, sizeof(double_pun));
    return double_pun;
}

[[maybe_unused]] static APY_INLINE double type_pun_uint64_t_to_double(std::uint64_t num)
{
    double d;
    std::memcpy(&d, &num, sizeof(d));
    return d;
}

//! Extract the sign, biased exponent and fraction (without the hidden bit).
[[maybe_unused]] static APY_INLINE APyFloatData fields_of_double(double d)
{
    const auto bits = type_pun_double_to_uint64_t(d);
    return { bool(bits >> 63), exp_t((bits >> 52) & 0x7ff), bits & 0x000FFFFFFFFFFFFF };
}

[[maybe_unused]] static APY_INLINE bool sign_of_double(double d)
{
    return fields_of_double(d).sign;
}

//! Return the biased exponent of a `double` as an `int`.
//! Return value range: [0, 2048)
[[maybe_unused]] static APY_INLINE int exp_of_double(double d)
{
    return static_cast<int>(fields_of_double(d).exp);
}

//! Return significand/mantissa of a `double` (without the hidden one) as a `uint64_t`.
//! Range of returned value: [0, 4503599627370496)
[[maybe_unused]] static APY_INLINE std::uint64_t man_of_double(double d)
{
    return fields_of_double(d).man;
}

//! [Un]set the sign of a `double` type from a `bool`
[[maybe_unused]] static APY_INLINE void set_sign_of_double(double& d, bool sign)
{
    std::uint64_t double_pun = type_pun_double_to_uint64_t(d);
    double_pun &= 0x7FFFFFFFFFFFFFFF;
    double_pun |= (std::uint64_t(sign) << 63);
    d = type_pun_uint64_t_to_double(double_pun);
}

//! Set the exponent part of a `double` from `int`.
//! Domain of argument `exp`: [0, 2048)
[[maybe_unused]] static APY_INLINE void set_exp_of_double(double& d, int exp)
{
    std::uint64_t double_pun = type_pun_double_to_uint64_t(d);
    double_pun &= 0x800FFFFFFFFFFFFF;
    double_pun |= 0x7FF0000000000000 & (std::uint64_t(exp) << 52);
    d = type_pun_uint64_t_to_double(double_pun);
}

//! Set the mantissa part of a `double` from `uint64_t`.
//! Domain of argument `uint64_t`: [0, 4503599627370496)
[[maybe_unused]] static APY_INLINE void set_man_of_double(double& d, std::uint64_t man)
{
    std::uint64_t double_pun = type_pun_double_to_uint64_t(d);
    double_pun &= 0xFFF0000000000000;
    double_pun |= 0x000FFFFFFFFFFFFF & man;
    d = type_pun_uint64_t_to_double(double_pun);
}

#endif // _CXX_IEEE754_FIDDLE
