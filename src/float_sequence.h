#ifndef _FLOAT_SEQUENCE_H
#define _FLOAT_SEQUENCE_H

#include "apyfloat.h"
#include "apyfloat_util.h"
#include "python_util.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <type_traits>

// Stride 2 skips the zero-initialized imaginary parts for real-to-complex input.
template <std::size_t STRIDE, typename T>
static void write_float_components(
    const T* src, APyFloatData* dst, std::size_t count, const APyFloatSpec& format
)
{
    if constexpr (
        std::is_same_v<T, float> && std::numeric_limits<float>::is_iec559
        && sizeof(float) == sizeof(std::uint32_t)
    ) {
        if (format == APyFloatSpec { 8, 23, 127 }) {
            for (std::size_t i = 0; i < count; ++i) {
                std::uint32_t bits;
                std::memcpy(&bits, src + i, sizeof(bits));
                const exp_t exp = (bits >> 23) & 0xff;
                const man_t man = bits & 0x7fffff;
                // Widening a binary32 NaN to double places its payload above
                // bit 22, so the usual conversion uses the default payload.
                dst[STRIDE * i]
                    = { bool(bits >> 31), exp, exp == 255 && man ? 1 : man };
            }
            return;
        }
    }

    if (format == APyFloatSpec { 11, 52, 1023 }) {
        for (std::size_t i = 0; i < count; ++i) {
            const double x = static_cast<double>(src[i]);
            dst[STRIDE * i]
                = { sign_of_double(x), exp_t(exp_of_double(x)), man_of_double(x) };
        }
    } else if constexpr (std::is_integral_v<T> && sizeof(T) == 8) {
        // Use a signed 65-bit integer so uint64 retains its high bit. Converting
        // via double would discard low bits before rounding to the destination.
        for (std::size_t i = 0; i < count; ++i) {
            const auto raw = std::uint64_t(src[i]);
            apy_limb_t extension = 0;
            if constexpr (std::is_signed_v<T>) {
                extension = src[i] < 0 ? ~apy_limb_t(0) : 0;
            }
            const apy_limb_t limbs[] = { UINT64_TO_LIMB(raw), extension };
            dst[STRIDE * i] = floating_point_from_fixed_point(
                std::begin(limbs),
                std::end(limbs),
                65,
                65,
                format.exp_bits,
                format.man_bits,
                format.bias
            );
        }
    } else if (format.man_bits < 52) {
        // Only normal-to-normal conversions have a fixed rounding position.
        const std::int64_t delta = std::int64_t(format.bias) - 1023;
        const auto first = std::max<std::int64_t>(1, 1 - delta);
        const auto max_exp = (1LL << format.exp_bits) - 1;
        const auto end = std::min<std::int64_t>(2047, max_exp - delta);
        const int discard = 52 - format.man_bits;
        const man_t mask = (1ULL << format.man_bits) - 1;
        const bool hidden_lsb = format.man_bits == 0;
        for (std::size_t i = 0; i < count; ++i) {
            const double x = static_cast<double>(src[i]);
            const exp_t exp = exp_of_double(x);
            const man_t man = man_of_double(x);
            auto& out = dst[STRIDE * i];
            if (exp < first || exp >= end) {
                if (exp == 0 && man == 0) {
                    out = { sign_of_double(x), 0, 0 };
                } else {
                    floating_point_from_double_fields(
                        sign_of_double(x), exp, man, format, out
                    );
                }
                continue;
            }
            // A carry out of the mantissa may produce infinity.
            const man_t rounded = round_double_mantissa(man, discard, hidden_lsb);
            out = { sign_of_double(x),
                    exp_t(exp + delta + (rounded >> format.man_bits)),
                    rounded & mask };
        }
    } else {
        for (std::size_t i = 0; i < count; ++i) {
            floating_point_from_double(
                static_cast<double>(src[i]), format, dst[STRIDE * i]
            );
        }
    }
}

// Convert a real leaf without routing integers or APyTypes values through binary64.
inline bool
try_convert_real_leaf(nb::handle item, const APyFloatSpec& spec, APyFloatData& value)
{
    const auto [exp_bits, man_bits, bias] = spec;
    if (nb::isinstance<nb::float_>(item)) {
        floating_point_from_double(PyFloat_AS_DOUBLE(item.ptr()), spec, value);
    } else if (auto num = integer_scalar(item)) {
        value = APyFloat::from_integer(*num, exp_bits, man_bits, bias).get_data();
    } else if (nb::isinstance<APyFixed>(item)) {
        const auto& num = nb::cast<const APyFixed&>(item);
        value = APyFloat::from_fixed(num, exp_bits, man_bits, bias).get_data();
    } else if (nb::isinstance<APyFloat>(item)) {
        const auto& num = nb::cast<const APyFloat&>(item);
        value
            = num.cast(exp_bits, man_bits, bias, QuantizationMode::RND_CONV).get_data();
    } else {
        return false;
    }
    return true;
}

#endif // _FLOAT_SEQUENCE_H
