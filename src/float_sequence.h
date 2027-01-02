#ifndef _FLOAT_SEQUENCE_H
#define _FLOAT_SEQUENCE_H

#include "apyfloat.h"
#include "apyfloat_util.h"
#include "python_util.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <type_traits>

// Prefer DLPack or the buffer protocol. Only materialize a NumPy copy if
// the original 16-bit array cannot be imported directly.
APY_INLINE bool try_float_ndarray(nb::handle value, nb::ndarray<nb::c_contig>& array)
{
    if (nb::try_cast(value, array)) {
        return true;
    }
    if (PyObject_CheckBuffer(value.ptr())) {
        const auto dtype = nb::getattr(value, "dtype", nb::none());
        const auto name = nb::getattr(dtype, "name", nb::none());
        if (name.equal(nb::str("float16"))) {
            // Read-only or non-native byte order: request native binary16.
            return nb::try_cast(value.attr("astype")("float16", "C"), array);
        }
        if (name.equal(nb::str("bfloat16"))) {
            // Older ml_dtypes cannot export bfloat16. Float32 is exact here.
            return nb::try_cast(value.attr("astype")("float32", "C"), array);
        }
    }
    return false;
}

template <std::size_t STRIDE, int MAN_BITS>
static void write_float16_components(
    const void* src, APyFloatData* dst, std::size_t count, const APyFloatSpec& format
)
{
    constexpr int exp_bits = 15 - MAN_BITS;
    constexpr exp_t max_exp = (1u << exp_bits) - 1;
    constexpr exp_t bias = max_exp >> 1;
    constexpr man_t mask = (1u << MAN_BITS) - 1;
    const bool same = format == APyFloatSpec { exp_bits, MAN_BITS, bias };
    const exp_t dst_max_exp = (1u << format.exp_bits) - 1;
    const int dst_shift = format.man_bits - 52;
    const auto* bytes = static_cast<const unsigned char*>(src);
    for (std::size_t i = 0; i < count; ++i) {
        std::uint16_t bits;
        std::memcpy(&bits, bytes + i * sizeof(bits), sizeof(bits));
        const bool sign = bits >> 15;
        exp_t exp = (bits >> MAN_BITS) & max_exp;
        man_t man = bits & mask;
        auto& out = dst[STRIDE * i];
        if (same) {
            // A widened NaN payload never fits back into the source format.
            out = { sign, exp, exp == max_exp && man ? 1 : man };
            continue;
        }

        // Widen exactly to binary64 fields, then round once to the destination.
        if (exp == max_exp) {
            exp = 2047;
            // ml_dtypes widens bfloat16 through float32, quieting signaling NaNs.
            if (MAN_BITS == 7 && man) {
                man |= 1u << (MAN_BITS - 1);
            }
        } else if (exp != 0) {
            exp += 1023 - bias;
        } else if (man != 0) {
            const exp_t shift = MAN_BITS - exp_t(count_trailing_bits(man));
            exp = 1024 - bias - shift;
            man = (man << shift) & mask;
        }
        checked_floating_point_from_fields(
            sign, exp, man << (52 - MAN_BITS), format, dst_max_exp, dst_shift, out
        );
    }
}

template <std::size_t STRIDE>
static bool try_write_float16(
    const nb::ndarray<nb::c_contig>& array,
    APyFloatData* dst,
    std::size_t count,
    const APyFloatSpec& format
)
{
    using Code = nb::dlpack::dtype_code;
    const auto dtype = array.dtype();
    if (dtype == nb::dlpack::dtype { std::uint8_t(Code::Float), 16, 1 }) {
        write_float16_components<STRIDE, 10>(array.data(), dst, count, format);
    } else if (dtype == nb::dlpack::dtype { std::uint8_t(Code::Bfloat), 16, 1 }) {
        write_float16_components<STRIDE, 7>(array.data(), dst, count, format);
    } else {
        return false;
    }
    return true;
}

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
                format.bias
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
    const auto [exp_bits, man_bits, bias] = spec;
    if (nb::isinstance<nb::float_>(item)) {
        checked_floating_point_from_double(
            PyFloat_AS_DOUBLE(item.ptr()), spec, max_exp, shift, value
        );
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
