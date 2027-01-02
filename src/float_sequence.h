#ifndef _FLOAT_SEQUENCE_H
#define _FLOAT_SEQUENCE_H

#include "apyfloat.h"
#include "apyfloat_util.h"
#include "float16_ndarray.h"
#include "python_util.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <type_traits>

// Packed integer inputs contain either one word per component, or just
// the real components of a zero-initialized complex array (stride 2).
template <std::size_t STRIDE>
static bool try_write_float_bits(
    const nb::ndarray<nb::c_contig>& array, APyFloatData* dst, APyFloatSpec format
)
{
    const auto dtype = array.dtype();
    const auto count = array.size();
    const exp_t exp_mask = (1u << format.exp_bits) - 1;
    const man_t man_mask = (1ULL << format.man_bits) - 1;
    auto convert = [&](auto sample) {
        using T = decltype(sample);
        if (dtype != nb::dtype<T>()) {
            return false;
        }
        APY_ASSERT(!count || 1 + format.exp_bits + format.man_bits <= 64);
        const auto* src = static_cast<const T*>(array.data());
        const auto start = simd::vector_float_convert(
            src,
            dst,
            count,
            { simd::FloatInput::BITS, format, sizeof(T), std::is_signed_v<T> },
            format,
            STRIDE
        );
        for (std::size_t i = start; i < count; ++i) {
            const auto bits = static_cast<std::uint64_t>(src[i]);
            const auto upper = bits >> format.man_bits;
            dst[STRIDE * i] = format.canonical(
                { bool((upper >> format.exp_bits) & 1),
                  exp_t(upper & exp_mask),
                  bits & man_mask }
            );
        }
        return true;
    };
    return convert(std::int64_t {}) || convert(std::int32_t {})
        || convert(std::int16_t {}) || convert(std::int8_t {})
        || convert(std::uint64_t {}) || convert(std::uint32_t {})
        || convert(std::uint16_t {}) || convert(std::uint8_t {});
}

template <std::size_t STRIDE>
static bool try_write_float16(
    const nb::ndarray<nb::c_contig>& array,
    APyFloatData* dst,
    std::size_t count,
    const APyFloatSpec& format
)
{
    return try_read_float16(array, [&](auto src) {
        const auto start = simd::vector_float_convert(
            src.bytes,
            dst,
            count,
            { simd::FloatInput::IEEE, src.format, 2 },
            format,
            STRIDE
        );
        if (format == src.format) {
            for (std::size_t i = start; i < count; ++i) {
                const auto [sign, exp, man] = src.fields(i);
                // A widened NaN payload never fits back into the source format.
                dst[STRIDE * i] = { sign, exp, exp == src.max_exp && man ? 1 : man };
            }
            return;
        }

        const exp_t dst_max_exp = (1u << format.exp_bits) - 1;
        const int dst_shift = format.man_bits - 52;
        for (std::size_t i = start; i < count; ++i) {
            const auto [sign, exp, man] = src.widened_fields(i);
            checked_floating_point_from_fields(
                sign, exp, man, format, dst_max_exp, dst_shift, dst[STRIDE * i]
            );
        }
    });
}

// Stride 2 skips the zero-initialized imaginary parts for real-to-complex input.
template <std::size_t STRIDE, typename T>
static void write_float_components(
    const T* src, APyFloatData* dst, std::size_t count, const APyFloatSpec& format
)
{
    using Input = simd::FloatInput;
    std::size_t start = 0;
    if constexpr (std::is_integral_v<T>) {
        start = simd::vector_float_convert(
            src,
            dst,
            count,
            { Input::INTEGER, {}, sizeof(T), std::is_signed_v<T> },
            format,
            STRIDE
        );
    } else if constexpr (
        std::numeric_limits<T>::is_iec559 && (sizeof(T) == 4 || sizeof(T) == 8)
    ) {
        constexpr auto spec = sizeof(T) == 4 ? APyFloatSpec { 8, 23, 127 }
                                             : APyFloatSpec { 11, 52, 1023 };
        start = simd::vector_float_convert(
            src, dst, count, { Input::IEEE, spec, sizeof(T) }, format, STRIDE
        );
    }
    if (start == count) {
        return;
    }
    src += start;
    dst += STRIDE * start;
    count -= start;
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

    const exp_t max_exp = (1u << format.exp_bits) - 1;
    const int shift = format.man_bits - 52;
    if (format == APyFloatSpec { 11, 52, 1023 }) {
        for (std::size_t i = 0; i < count; ++i) {
            dst[STRIDE * i] = fields_of_double(static_cast<double>(src[i]));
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
                format.bias,
                QuantizationMode::RND_CONV,
                format.subnormals
            );
        }
    } else if (shift < 0) {
        // Only normal-to-normal conversions have a fixed rounding position.
        const std::int64_t delta = std::int64_t(format.bias) - 1023;
        const auto first = std::max<std::int64_t>(1, 1 - delta);
        const auto end = std::min<std::int64_t>(2047, max_exp - delta);
        const int discard = -shift;
        const man_t mask = (1ULL << format.man_bits) - 1;
        const bool hidden_lsb = format.man_bits == 0;
        for (std::size_t i = 0; i < count; ++i) {
            const auto [sign, exp, man] = fields_of_double(static_cast<double>(src[i]));
            auto& out = dst[STRIDE * i];
            if (exp < first || exp >= end) {
                if (exp == 0 && man == 0) {
                    out = { sign, 0, 0 };
                } else {
                    checked_floating_point_from_fields(
                        sign, exp, man, format, max_exp, shift, out
                    );
                }
                continue;
            }
            // A carry out of the mantissa may produce infinity.
            const man_t rounded = round_double_mantissa(man, discard, hidden_lsb);
            out = { sign,
                    exp_t(exp + delta + (rounded >> format.man_bits)),
                    rounded & mask };
        }
    } else {
        for (std::size_t i = 0; i < count; ++i) {
            checked_floating_point_from_double(
                static_cast<double>(src[i]), format, max_exp, shift, dst[STRIDE * i]
            );
        }
    }
}

// Convert a real leaf without routing integers or APyTypes values through binary64.
APY_INLINE bool try_convert_real_leaf(
    nb::handle item,
    const APyFloatSpec& spec,
    exp_t max_exp,
    int shift,
    APyFloatData& value
)
{
    const auto [exp_bits, man_bits, bias, subnormals] = spec;
    if (nb::isinstance<nb::float_>(item)) {
        checked_floating_point_from_double(
            PyFloat_AS_DOUBLE(item.ptr()), spec, max_exp, shift, value
        );
    } else if (auto num = integer_scalar(item)) {
        value = APyFloat::from_integer(*num, exp_bits, man_bits, bias, subnormals)
                    .get_data();
    } else if (nb::isinstance<APyFixed>(item)) {
        const auto& num = nb::cast<const APyFixed&>(item);
        value = APyFloat::from_fixed(num, exp_bits, man_bits, bias, subnormals)
                    .get_data();
    } else if (nb::isinstance<APyFloat>(item)) {
        const auto& num = nb::cast<const APyFloat&>(item);
        value
            = num.cast(exp_bits, man_bits, bias, QuantizationMode::RND_CONV, subnormals)
                  .get_data();
    } else {
        return false;
    }
    return true;
}

#endif // _FLOAT_SEQUENCE_H
