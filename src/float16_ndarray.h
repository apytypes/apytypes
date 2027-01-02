#ifndef _FLOAT16_NDARRAY_H
#define _FLOAT16_NDARRAY_H

#include "apytypes_intrinsics.h"
#include "ieee754.h"

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
namespace nb = nanobind;

// Check the dtype's scalar class so arrays aren't coerced to Python floats.
inline bool is_float16_scalar(nb::handle value)
{
    if (!PyObject_CheckBuffer(value.ptr())) {
        return false;
    }
    const auto dtype = nb::getattr(value, "dtype", nb::none());
    if (!value.type().is(nb::getattr(dtype, "type", nb::none()))) {
        return false;
    }
    const auto name = nb::getattr(dtype, "name", nb::none());
    return name.equal(nb::str("float16")) || name.equal(nb::str("bfloat16"));
}

// Prefer DLPack or the buffer protocol. Only materialize a NumPy copy if
// the original 16-bit array cannot be imported directly.
inline bool try_float_ndarray(nb::handle value, nb::ndarray<nb::c_contig>& array)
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

// Read binary16 or bfloat16 without assuming alignment or native half support.
template <int MAN_BITS> struct Float16Source {
    static constexpr int exp_bits = 15 - MAN_BITS;
    static constexpr exp_t max_exp = (1u << exp_bits) - 1;
    static constexpr exp_t bias = max_exp >> 1;
    static constexpr man_t mask = (1u << MAN_BITS) - 1;
    static constexpr APyFloatSpec format { exp_bits, MAN_BITS, bias };

    const unsigned char* bytes;

    APyFloatData fields(std::size_t i) const
    {
        std::uint16_t bits;
        std::memcpy(&bits, bytes + i * sizeof(bits), sizeof(bits));
        return { bool(bits >> 15), (bits >> MAN_BITS) & max_exp, bits & mask };
    }

    APyFloatData widened_fields(std::size_t i) const
    {
        auto [sign, exp, man] = fields(i);
        // Preserve binary16 NaN payloads, including the signaling bit.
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
        return { sign, exp, man << (52 - MAN_BITS) };
    }

    double operator[](std::size_t i) const
    {
        const auto [sign, exp, man] = widened_fields(i);
        return type_pun_uint64_t_to_double(
            (std::uint64_t(sign) << 63) | (std::uint64_t(exp) << 52) | man
        );
    }
};

template <typename Write>
static bool try_read_float16(const nb::ndarray<nb::c_contig>& array, Write write)
{
    using Code = nb::dlpack::dtype_code;
    const auto dtype = array.dtype();
    const auto* bytes = static_cast<const unsigned char*>(array.data());
    if (dtype == nb::dlpack::dtype { std::uint8_t(Code::Float), 16, 1 }) {
        write(Float16Source<10> { bytes });
    } else if (dtype == nb::dlpack::dtype { std::uint8_t(Code::Bfloat), 16, 1 }) {
        write(Float16Source<7> { bytes });
    } else {
        return false;
    }
    return true;
}

#endif // _FLOAT16_NDARRAY_H
