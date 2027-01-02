#ifndef _FIXED_ARRAY_CONVERSION_H
#define _FIXED_ARRAY_CONVERSION_H

#include "apycfixed.h"
#include "apyfixed_util.h"
#include "apyfloat.h"
#include "apytypes_simd.h"
#include "float16_ndarray.h"

#include <limits>

template <typename Array>
static Array fixed_array_from_sequence(
    nb::handle sequence,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits,
    std::string_view name,
    OverflowMode overflow_mode
)
{
    const int width = bits_from_optional(bits, int_bits, frac_bits);
    const int integer = int_bits ? *int_bits : width - *frac_bits;
    const int fractional = width - integer;
    const std::size_t limbs = bits_to_limbs(width);
    const unsigned shift = (APY_LIMB_SIZE_BITS - width) & (APY_LIMB_SIZE_BITS - 1);
    typename Array::vector_type data;
    std::vector<std::size_t> shape;

    auto append_double = [&](double value) {
        // Reserve once for a flat list or tuple, without probing one-shot
        // iterables or allocating space for nested empty sequences.
        if (data.empty()
            && (PyList_CheckExact(sequence.ptr())
                || PyTuple_CheckExact(sequence.ptr()))) {
            constexpr auto components = std::is_same_v<Array, APyCFixedArray> ? 2 : 1;
            data.reserve(nb::len(sequence) * limbs * components);
        }
        if (limbs == 1 && overflow_mode == OverflowMode::WRAP) {
            data.push_back(
                fixed_point_from_double_single_limb(value, fractional, shift)
            );
        } else {
            data.resize(data.size() + limbs);
            fixed_point_from_double(
                value, data.end() - limbs, data.end(), width, integer, overflow_mode
            );
        }
    };
    auto append_fixed = [&](auto first, auto last, APyFixedSpec src) {
        data.resize(data.size() + limbs);
        fixed_point_cast(
            first,
            last,
            data.end() - limbs,
            data.end(),
            src.bits,
            src.int_bits,
            width,
            integer,
            QuantizationMode::RND_INF,
            overflow_mode
        );
    };
    auto append_leaf = [&](nb::handle item) {
        constexpr bool complex = std::is_same_v<Array, APyCFixedArray>;
        if constexpr (complex) {
            if (PyComplex_CheckExact(item.ptr())) {
                const auto z = PyComplex_AsCComplex(item.ptr());
                append_double(z.real);
                append_double(z.imag);
                return true;
            }
        }
        if (nb::isinstance<nb::float_>(item)) {
            append_double(PyFloat_AS_DOUBLE(item.ptr()));
        } else if (nb::isinstance<nb::int_>(item)) {
            data.resize(data.size() + limbs);
            int overflow = 0;
            const long long value
                = limbs == 1 ? PyLong_AsLongLongAndOverflow(item.ptr(), &overflow) : 0;
            if (limbs == 1 && !overflow) {
                fixed_point_from_integer(
                    value, data.end() - 1, data.end(), width, integer, overflow_mode
                );
            } else {
                fixed_point_from_py_integer(
                    nb::borrow<nb::int_>(item),
                    data.end() - limbs,
                    data.end(),
                    width,
                    integer,
                    overflow_mode
                );
            }
        } else if (nb::isinstance<APyFixed>(item)) {
            const auto& x = nb::cast<const APyFixed&>(item);
            append_fixed(x.read_data().begin(), x.read_data().end(), x.spec());
        } else if (nb::isinstance<APyFloat>(item)) {
            const auto x = nb::cast<const APyFloat&>(item).to_fixed();
            append_fixed(x.read_data().begin(), x.read_data().end(), x.spec());
        } else if (is_float16_scalar(item)) {
            append_double(static_cast<double>(nb::float_(item)));
        } else {
            if constexpr (complex) {
                if (nb::isinstance<APyCFixed>(item)) {
                    const auto& x = nb::cast<const APyCFixed&>(item);
                    append_fixed(x.real_begin(), x.real_end(), x.spec());
                    append_fixed(x.imag_begin(), x.imag_end(), x.spec());
                    return true;
                }
            }
            return false;
        }
        if constexpr (complex) {
            data.insert(data.end(), limbs, 0); // A real leaf has no imaginary part.
        }
        return true;
    };
    append_numeric_sequence(sequence, append_leaf, shape, name);
    return Array(shape, width, integer, std::move(data));
}

// Each source component maps to one or more contiguous limbs. A real source
// for a complex array skips the already zero-initialized imaginary components.
template <std::size_t COMPONENT_STRIDE, typename Source, typename It>
static void write_fixed_components(
    Source src,
    It dst,
    std::size_t count,
    std::size_t limbs,
    APyFixedSpec spec,
    OverflowMode overflow_mode
)
{
    using T = std::decay_t<decltype(src[0])>;
    const bool wrap_word = limbs == 1 && overflow_mode == OverflowMode::WRAP;
    if constexpr (std::is_integral_v<T>) {
        // Constant shifts beat the general SIMD kernel for this common case.
        if (wrap_word) {
            const unsigned sign_shift = APY_LIMB_SIZE_BITS - spec.bits;
            const int frac_bits = spec.bits - spec.int_bits;
            if (frac_bits >= spec.bits) {
                // All integer bits wrap out, so no input reads are needed.
                for (std::size_t i = 0; i < count; ++i) {
                    dst[i * COMPONENT_STRIDE] = 0;
                }
                return;
            }
            if (frac_bits >= 0) {
                // Align the binary point and discard overflow in the same unsigned
                // shift. The signed shift extends the retained sign bit.
                const unsigned left_shift = sign_shift + frac_bits;
                for (std::size_t i = 0; i < count; ++i) {
                    const auto aligned = apy_limb_t(src[i]) << left_shift;
                    dst[i * COMPONENT_STRIDE]
                        = apy_limb_signed_t(aligned) >> sign_shift;
                }
                return;
            }
        }
    }

    std::size_t start = 0;
    if (count >= 8 && limbs <= 2) {
        using Input = simd::FloatInput;
        auto convert = [&](const void* data, Input input) {
            return simd::vector_fixed_convert(
                data, &*dst, count, input, spec, COMPONENT_STRIDE, overflow_mode
            );
        };
        if constexpr (std::is_integral_v<T>) {
            start
                = convert(src, { Input::INTEGER, {}, sizeof(T), std::is_signed_v<T> });
        } else if constexpr (!std::is_pointer_v<Source>) {
            start = convert(src.bytes, { Input::IEEE, src.format, 2 });
        } else if constexpr (
            std::numeric_limits<T>::is_iec559 && (sizeof(T) == 4 || sizeof(T) == 8)
        ) {
            constexpr auto format = sizeof(T) == 4 ? APyFloatSpec { 8, 23, 127 }
                                                   : APyFloatSpec { 11, 52, 1023 };
            start = convert(src, { Input::IEEE, format, sizeof(T) });
        }
        if (start == count) {
            return;
        }
    }
    if constexpr (!std::is_integral_v<T>) {
        if (wrap_word) {
            const unsigned sign_shift = APY_LIMB_SIZE_BITS - spec.bits;
            const int frac_bits = spec.bits - spec.int_bits;
            for (std::size_t i = start; i < count; ++i) {
                dst[i * COMPONENT_STRIDE] = fixed_point_from_double_single_limb(
                    src[i], frac_bits, sign_shift
                );
            }
            return;
        }
    }
    for (std::size_t i = start; i < count; ++i) {
        const auto first = dst + i * COMPONENT_STRIDE * limbs;
        if constexpr (std::is_integral_v<T>) {
            fixed_point_from_integer(
                src[i], first, first + limbs, spec.bits, spec.int_bits, overflow_mode
            );
        } else {
            fixed_point_from_double(
                src[i], first, first + limbs, spec.bits, spec.int_bits, overflow_mode
            );
        }
    }
}

template <std::size_t COMPONENTS, typename It>
static bool try_write_fixed_ndarray(
    const nb::ndarray<nb::c_contig>& array,
    It dst,
    std::size_t count,
    APyFixedSpec spec,
    OverflowMode overflow_mode
)
{
    const std::size_t limbs = bits_to_limbs(spec.bits);
    const auto dtype = array.dtype();
    if (try_read_float16(array, [&](auto src) {
            write_fixed_components<COMPONENTS>(
                src, dst, count, limbs, spec, overflow_mode
            );
        })) {
        return true;
    }
    if constexpr (COMPONENTS == 2) {
        if (dtype == nb::dtype<std::complex<double>>()) {
            write_fixed_components<1>(
                static_cast<const double*>(array.data()),
                dst,
                2 * count,
                limbs,
                spec,
                overflow_mode
            );
            return true;
        }
        if (dtype == nb::dtype<std::complex<float>>()) {
            write_fixed_components<1>(
                static_cast<const float*>(array.data()),
                dst,
                2 * count,
                limbs,
                spec,
                overflow_mode
            );
            return true;
        }
    }
    auto convert = [&](auto sample) {
        using T = decltype(sample);
        if (dtype != nb::dtype<T>()) {
            return false;
        }
        write_fixed_components<COMPONENTS>(
            static_cast<const T*>(array.data()), dst, count, limbs, spec, overflow_mode
        );
        return true;
    };
    return convert(double {}) || convert(float {}) || convert(std::int64_t {})
        || convert(std::int32_t {}) || convert(std::int16_t {})
        || convert(std::int8_t {}) || convert(std::uint64_t {})
        || convert(std::uint32_t {}) || convert(std::uint16_t {})
        || convert(std::uint8_t {});
}

#endif // _FIXED_ARRAY_CONVERSION_H
