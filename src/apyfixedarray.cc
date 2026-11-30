// Python details. These should be included before standard header files:
// https://docs.python.org/3/c-api/intro.html#include-files
#include <Python.h> // PYLONG_BITS_IN_DIGIT, PyLongObject

#include "apybuffer.h"
#include "apycfixed_util.h"
#include "apycfixedarray.h"
#include "apyfixed.h"
#include "apyfixed_util.h"
#include "apyfixedarray.h"
#include "apytypes_common.h"
#include "apytypes_fwd.h"
#include "apytypes_intrinsics.h"
#include "apytypes_mp.h"
#include "apytypes_simd.h"
#include "apytypes_thread_pool.h"
#include "apytypes_util.h"
#include "array_utils.h"
#include "python_util.h"
#include "simd_hints.h"

// Python object access through Nanobind
#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/variant.h> // std::variant (with nanobind support)
namespace nb = nanobind;

// Standard header includes
#include <algorithm> // std::copy, std::max, std::transform, etc...
#include <cstddef>   // std::size_t
#include <cstdint>   // std::int16, std::int32, std::int64, etc...
#include <iterator>  // std::iterator
#include <optional>  // std::optional
#include <set>       // std::set
#include <stdexcept> // std::length_error
#include <string>    // std::string
#include <utility>   // std::move, std::in_place_type
#include <variant>   // std::variant
#include <vector>    // std::vector, std::swap

#include <fmt/format.h>

/* ********************************************************************************** *
 * *                            Python constructors                                 * *
 * ********************************************************************************** */

APyFixedArray::APyFixedArray(
    const nb::typed<nb::iterable, nb::any>& bit_pattern_sequence,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
    : APyFixedArray(
          python_iterable_extract_shape(bit_pattern_sequence, "APyFixedArray.__init__"),
          int_bits,
          frac_bits,
          bits
      )
{
    // Specialized initialization for NDArray
    if (nb::isinstance<nb::ndarray<>>(bit_pattern_sequence)) {
        auto ndarray = nb::cast<nb::ndarray<nb::c_contig>>(bit_pattern_sequence);
        _set_bits_from_ndarray(ndarray);
        return; // initialization completed
    }

    // 1D vector of Python int object (`nb::int_` objects)
    auto python_ints = python_iterable_walk<nb::int_>(
        bit_pattern_sequence, "APyFixedArray.__init__"
    );

    for (std::size_t i = 0; i < _data.size() / _itemsize; i++) {
        nb::int_ python_int = nb::cast<nb::int_>(python_ints[i]);
        auto limb_vec = python_long_to_limb_vec(python_int, _itemsize);
        _overflow_twos_complement(
            std::begin(limb_vec), std::end(limb_vec), _bits, _int_bits
        );
        std::copy_n(std::begin(limb_vec), _itemsize, std::begin(_data) + i * _itemsize);
    }
}

/* ********************************************************************************** *
 * *                       More C++ accessible constructors                         * *
 * ********************************************************************************** */

APyFixedArray::APyFixedArray(
    const std::vector<std::size_t>& shape, int bits, int int_bits
)
    : APyArray(shape, bits_to_limbs(bits))
    , _bits { bits }
    , _int_bits { int_bits }
{
}

APyFixedArray::APyFixedArray(
    const std::vector<std::size_t>& shape, int bits, int int_bits, vector_type&& v
)
    : APyArray(shape, bits_to_limbs(bits), std::move(v))
    , _bits { bits }
    , _int_bits { int_bits }
{
}

APyFixedArray::APyFixedArray(
    const std::vector<std::size_t>& shape,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
    : APyArray(shape, bits_to_limbs(bits_from_optional(bits, int_bits, frac_bits)))
    , _bits { bits.has_value() ? *bits : *int_bits + *frac_bits }
    , _int_bits { int_bits.has_value() ? *int_bits : *bits - *frac_bits }
{
}

/* ********************************************************************************** *
 * *                          Binary arithmetic operators                           * *
 * ********************************************************************************** */

template <class ripple_carry_op, class two_limb_op, class simd_op, class simd_shift_op>
inline APyFixedArray
APyFixedArray::_apyfixedarray_base_add_sub(const APyFixedArray& rhs) const
{
    // Increase word length of result by one
    const int res_int_bits = std::max(rhs.int_bits(), int_bits()) + 1;
    const int res_frac_bits = std::max(rhs.frac_bits(), frac_bits());
    const int res_bits = res_int_bits + res_frac_bits;

    // Resulting vector
    APyFixedArray result(_shape, res_bits, res_int_bits);

    // Special case #1: Operands and result fit in single limb
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        if (frac_bits() == rhs.frac_bits()) {
            // Operands have equally many fractional bits.
            simd_op {}(
                _data.begin(),
                rhs._data.begin(),
                result._data.begin(),
                result._data.size()
            );
        } else {
            auto rhs_shift_amount = unsigned(res_frac_bits - rhs.frac_bits());
            auto lhs_shift_amount = unsigned(res_frac_bits - frac_bits());
            simd_shift_op {}(
                _data.begin(),
                rhs._data.begin(),
                result._data.begin(),
                lhs_shift_amount,
                rhs_shift_amount,
                result._data.size()
            );
        }
        return result; // early exit
    }

    // Special case #2: Operands and result have equally many limbs
    if (result._itemsize == _itemsize && result._itemsize == rhs._itemsize) {
        const apy_limb_t* src1_ptr;
        const apy_limb_t* src2_ptr;
        if (frac_bits() == rhs.frac_bits()) {
            // Right-hand side and left-hand side have equally many fractional bits
            src1_ptr = _data.data();
            src2_ptr = rhs._data.data();
        } else if (frac_bits() <= rhs.frac_bits()) {
            // Right-hand side has more fractional bits. Upsize `*this`
            _cast_no_quantize_no_overflow(
                std::begin(_data),               // src
                std::begin(result._data),        // dst
                _itemsize,                       // src_limbs
                result._itemsize,                // dst_limbs
                _nitems,                         // n_items
                result.frac_bits() - frac_bits() // left_shift_amount
            );
            src1_ptr = result._data.data();
            src2_ptr = rhs._data.data();
        } else {
            // Left-hand side has more fractional bits. Upsize `rhs`
            _cast_no_quantize_no_overflow(
                std::begin(rhs._data),               // src
                std::begin(result._data),            // dst
                rhs._itemsize,                       // src_limbs
                result._itemsize,                    // dst_limbs
                rhs._nitems,                         // n_items
                result.frac_bits() - rhs.frac_bits() // left_shift_amount
            );
            src1_ptr = _data.data();
            src2_ptr = result._data.data();
        }
        // Two-limb specialization
        if (result._itemsize == 2) {
            for (std::size_t i = 0; i < result._data.size(); i += 2) {
                two_limb_op {}(
                    result._data.data() + i, // dst
                    src1_ptr + i,            // src1
                    src2_ptr + i             // src2
                );
            }
        } else {
            for (std::size_t i = 0; i < result._data.size(); i += result._itemsize) {
                ripple_carry_op {}(
                    result._data.data() + i, // dst
                    src1_ptr + i,            // src1
                    src2_ptr + i,            // src2
                    result._itemsize         // limb vector length
                );
            }
        }
        return result; // early exit
    }

    // Most general case: Works in any situation, but is slowest
    APyFixedArray imm(_shape, res_bits, res_int_bits);
    _cast_no_quantize_no_overflow(
        std::begin(_data),               // src
        std::begin(result._data),        // dst
        _itemsize,                       // src_limbs
        result._itemsize,                // dst_limbs
        _nitems,                         // n_items
        result.frac_bits() - frac_bits() // left_shift_amount
    );
    _cast_no_quantize_no_overflow(
        std::begin(rhs._data),            // src
        std::begin(imm._data),            // dst
        rhs._itemsize,                    // src_limbs
        imm._itemsize,                    // dst_limbs
        rhs._nitems,                      // n_items
        imm.frac_bits() - rhs.frac_bits() // left_shift_amount
    );

    // Perform ripple-carry operation for each element
    for (std::size_t i = 0; i < result._data.size(); i += result._itemsize) {
        ripple_carry_op {}(
            result._data.data() + i, // dst
            result._data.data() + i, // src1
            imm._data.data() + i,    // src2
            result._itemsize         // limb vector length
        );
    }
    return result;
}

template <
    class ripple_carry_op,
    class two_limb_op,
    class simd_op_const,
    class simd_shift_op_const>
inline APyFixedArray APyFixedArray::_apyfixed_base_add_sub(const APyFixed& rhs) const
{
    // Increase word length of result by one
    const int res_int_bits = std::max(rhs.int_bits(), int_bits()) + 1;
    const int res_frac_bits = std::max(rhs.frac_bits(), frac_bits());
    const int res_bits = res_int_bits + res_frac_bits;

    // Resulting vector
    APyFixedArray result(_shape, res_bits, res_int_bits);

    // Special case #1: Operands and result fit in single limb
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        if (frac_bits() == rhs.frac_bits()) {
            // Operands have equally many fractional bits.
            simd_op_const {}(
                _data.begin(), rhs._data[0], result._data.begin(), result._data.size()
            );
        } else {
            auto rhs_shift_amount = unsigned(res_frac_bits - rhs.frac_bits());
            auto lhs_shift_amount = unsigned(res_frac_bits - frac_bits());
            simd_shift_op_const {}(
                std::begin(_data),                // src1
                rhs._data[0] << rhs_shift_amount, // constant
                std::begin(result._data),         // dst
                lhs_shift_amount,                 // src1 shift amount
                result._data.size()
            );
        }
        return result; // early exit
    }

    // Special case #2: Result and operands have two limbs and same number of fractional
    // bits.
    if (result._itemsize == 2 && result._itemsize == _itemsize
        && unsigned(rhs.bits()) > APY_LIMB_SIZE_BITS
        && frac_bits() == rhs.frac_bits()) {
        VECTORIZE_LOOP
        for (std::size_t i = 0; i < _nitems; i++) {
            two_limb_op {}(
                result._data.data() + i * 2, // dst
                _data.data() + i * 2,        // src1
                rhs._data.data()             // src2 (pointer to constant)
            );
        }
        return result; // early exit
    }

    // Most general case: Works in any situation, but is slowest
    APyFixed imm(res_bits, res_int_bits);
    auto rhs_shift_amount = unsigned(res_frac_bits - rhs.frac_bits());
    auto lhs_shift_amount = unsigned(res_frac_bits - frac_bits());
    _cast_no_quantize_no_overflow(
        std::begin(_data),        // src
        std::begin(result._data), // dst
        _itemsize,                // src_limbs
        result._itemsize,         // dst_limbs
        _nitems,                  // n_items
        lhs_shift_amount          // left_shift_amount
    );
    _cast_no_quantize_no_overflow(
        std::begin(rhs._data),
        std::end(rhs._data),
        std::begin(imm._data),
        std::end(imm._data),
        rhs_shift_amount
    );

    for (std::size_t i = 0; i < result._data.size(); i += result._itemsize) {
        // Perform ripple-carry operation
        ripple_carry_op {}(
            result._data.data() + i, // dst
            result._data.data() + i, // src1
            imm._data.data(),        // src2
            result._itemsize         // limb vector length
        );
    }

    return result;
}

APyFixedArray APyFixedArray::operator+(const APyFixedArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::plus<>>(rhs, "__add__");
    }

    return _apyfixedarray_base_add_sub<
        apy_add_n_functor<>,
        apy_add_2_functor<>,
        simd::add_functor<>,
        simd::shift_add_functor<>>(rhs);
}

APyFixedArray APyFixedArray::operator+(const APyFixed& rhs) const
{
    return _apyfixed_base_add_sub<
        apy_add_n_functor<>,
        apy_add_2_functor<>,
        simd::add_const_functor<>,
        simd::shift_add_const_functor<>>(rhs);
}

APyCFixedArray APyFixedArray::operator+(const APyCFixedArray& rhs) const
{
    return APyCFixedArray(*this) + rhs;
}

APyCFixedArray APyFixedArray::operator+(const APyCFixed& rhs) const
{
    return APyCFixedArray(*this) + rhs;
}

APyFixedArray APyFixedArray::operator-(const APyFixedArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::minus<>>(rhs, "__sub__");
    }

    return _apyfixedarray_base_add_sub<
        apy_sub_n_functor<>,
        apy_sub_2_functor<>,
        simd::sub_functor<>,
        simd::shift_sub_functor<>>(rhs);
}

APyFixedArray APyFixedArray::operator-(const APyFixed& rhs) const
{
    return _apyfixed_base_add_sub<
        apy_sub_n_functor<>,
        apy_sub_2_functor<>,
        simd::sub_const_functor<>,
        simd::shift_sub_const_functor<>>(rhs);
}

APyCFixedArray APyFixedArray::operator-(const APyCFixedArray& rhs) const
{
    return APyCFixedArray(*this) - rhs;
}

APyCFixedArray APyFixedArray::operator-(const APyCFixed& rhs) const
{
    return APyCFixedArray(*this) - rhs;
}

// Scalar - Array
APyFixedArray APyFixedArray::rsub(const APyFixed& lhs) const
{
    // Increase word length of result by one
    const int res_int_bits = std::max(lhs.int_bits(), int_bits()) + 1;
    const int res_frac_bits = std::max(lhs.frac_bits(), frac_bits());
    const int res_bits = res_int_bits + res_frac_bits;

    // Adjust binary point
    APyFixedArray result(_shape, res_bits, res_int_bits);
    _cast_no_quantize_no_overflow(
        std::begin(_data),          // src
        std::begin(result._data),   // dst
        _itemsize,                  // src_limbs
        result._itemsize,           // dst_limbs
        _nitems,                    // n_items
        res_frac_bits - frac_bits() // left_shift_amount
    );
    auto lhs_shift_amount = unsigned(res_frac_bits - lhs.frac_bits());
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        apy_limb_t operand = lhs._data[0] << lhs_shift_amount;
        simd::vector_rsub_const(
            result._data.begin(), operand, result._data.begin(), result._data.size()
        );
    } else {
        APyFixed imm(res_bits, res_int_bits);
        _cast_no_quantize_no_overflow(
            std::begin(lhs._data), // src_begin
            std::end(lhs._data),   // src_end
            std::begin(imm._data), // dst_begin
            std::end(imm._data),   // dst_end
            lhs_shift_amount
        );

        // Perform subtraction
        auto result_it = result._data.begin();
        for (; result_it != result._data.end(); result_it += result._itemsize) {
            apy_inplace_reversed_subtraction_same_length(
                result_it,                    // dst/src2
                result_it + result._itemsize, // dst/src2
                std::begin(imm._data)         // src1
            );
        }
    }

    // Return result
    return result;
}

APyCFixedArray APyFixedArray::rsubc(const APyCFixed& lhs) const
{
    return APyCFixedArray(*this).rsub(lhs);
}

APyFixedArray APyFixedArray::operator*(const APyFixedArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::multiplies<>>(rhs, "__mul__");
    }

    const int res_int_bits = int_bits() + rhs.int_bits();
    const int res_bits = bits() + rhs.bits();

    // Resulting `APyFixedArray` fixed-point tensor
    APyFixedArray result(_shape, res_bits, res_int_bits);

    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        // Special case #1: The resulting number of bits fit in a single limb
        simd::vector_mul(
            std::begin(_data),        // src1
            std::begin(rhs._data),    // src2
            std::begin(result._data), // dst
            result._data.size()       // elements
        );
    } else if (
        unsigned(bits()) <= APY_LIMB_SIZE_BITS
        && unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS
    ) {
        // Special case #2: Both arguments are single limb, result two limbs
        VECTORIZE_LOOP
        for (std::size_t i = 0; i < _nitems; i++) {
            auto [high, low] = long_signed_mult(_data[i], rhs._data[i]);
            result._data[i * 2 + 1] = high;
            result._data[i * 2 + 0] = low;
        }
    } else if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        // Special case #3: The resulting number of bits fit in two limbs.
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            // Left-hand side is single limb, right-hand side is two limbs
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                auto [high, low]
                    = long_signed_unsigned_mult(_data[i], rhs._data[i * 2]);
                auto high2 = (apy_limb_signed_t)_data[i]
                    * (apy_limb_signed_t)rhs._data[i * 2 + 1];
                result._data[i * 2 + 0] = low;
                result._data[i * 2 + 1] = high + high2;
            }
        } else {
            APY_ASSERT(unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS);
            // Left-hand side is two limbs, right-hand side is single limb
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                auto [high, low]
                    = long_signed_unsigned_mult(rhs._data[i], _data[i * 2]);
                auto high2 = (apy_limb_signed_t)_data[i * 2 + 1]
                    * (apy_limb_signed_t)rhs._data[i];
                result._data[i * 2 + 0] = low;
                result._data[i * 2 + 1] = high + high2;
            }
        }
    } else {
        // General case: This always works but is slower than the special cases.
        fixed_point_hadamard_product(
            std::begin(_data),        // src1
            std::begin(rhs._data),    // src2
            std::begin(result._data), // dst
            _itemsize,                // src1_limbs
            rhs._itemsize,            // src2_limbs
            result._itemsize,         // dst_limbs
            _nitems                   // n_items
        );
    }

    return result;
}

APyFixedArray APyFixedArray::operator*(const APyFixed& rhs) const
{
    const int res_int_bits = int_bits() + rhs.int_bits();
    const int res_bits = bits() + rhs.bits();

    // Resulting `APyFixedArray` fixed-point tensor
    APyFixedArray result(_shape, res_bits, res_int_bits);

    // Special case #1: The resulting number of bits fit in a single limb
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_mul_const(
            std::begin(_data),        // src1
            rhs._data[0],             // src2
            std::begin(result._data), // dst
            result._data.size()       // elements
        );
        return result; // early exit
    }

    // Special case #2: Both arguments are single limb, result two limbs
    if (unsigned(bits()) <= APY_LIMB_SIZE_BITS
        && unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
        VECTORIZE_LOOP
        for (std::size_t i = 0; i < _nitems; i++) {
            auto [high, low] = long_signed_mult(_data[i], rhs._data[0]);
            result._data[i * 2 + 1] = high;
            result._data[i * 2 + 0] = low;
        }
        return result;
    }

    // General case: This always works but is slower than the special cases.
    auto op2_begin = rhs._data.begin();
    auto op2_end = rhs._data.begin() + rhs.vector_size();
    std::vector<apy_limb_t> op2_abs(rhs.vector_size());
    // Compute the absolute value of operand, as required by multiplication algorithm
    bool sign2 = limb_vector_abs(op2_begin, op2_end, op2_abs.begin());

    // Perform multiplication for each element in the tensor.
    // `apy_unsigned_multiplication` requires: "The destination has to have space for
    // `s1n` + `s2n` limbs, even if the product’s most significant limbs are zero."
    std::vector<apy_limb_t> res_tmp_vec(_itemsize + rhs.vector_size(), 0);
    std::vector<apy_limb_t> op1_abs(_itemsize);
    auto op1_begin = _data.begin();
    for (std::size_t i = 0; i < _nitems; i++) {
        // Current working operands
        auto op1_end = op1_begin + _itemsize;

        // Compute the absolute value of operand, as required by multiplication
        // algorithm
        bool sign1 = limb_vector_abs(op1_begin, op1_end, op1_abs.begin());

        // Evaluate resulting sign
        bool result_sign = sign1 ^ sign2;

        // Perform the multiplication
        if (op1_abs.size() < op2_abs.size()) {
            apy_unsigned_multiplication(
                res_tmp_vec.data(), // dst
                op2_abs.data(),     // src1
                op2_abs.size(),     // src1 limb vector length
                op1_abs.data(),     // src2
                op1_abs.size()      // src2 limb vector length
            );
        } else {
            apy_unsigned_multiplication(
                res_tmp_vec.data(), // dst
                op1_abs.data(),     // src1
                op1_abs.size(),     // src1 limb vector length
                op2_abs.data(),     // src2
                op2_abs.size()      // src2 limb vector length
            );
        }

        // Handle sign
        if (result_sign) {
            limb_vector_negate(
                res_tmp_vec.begin(),
                res_tmp_vec.begin() + result._itemsize,
                result._data.begin() + (i + 0) * result._itemsize
            );
        } else {
            // Copy into resulting vector
            std::copy_n(
                res_tmp_vec.begin(),
                result._itemsize,
                result._data.begin() + (i + 0) * result._itemsize
            );
        }
        op1_begin = op1_end;
    }
    return result;
}

APyCFixedArray APyFixedArray::operator*(const APyCFixedArray& rhs) const
{
    return rhs * *this;
}

APyCFixedArray APyFixedArray::operator*(const APyCFixed& rhs) const
{
    const int res_int_bits = int_bits() + rhs.int_bits();
    const int res_bits = bits() + rhs.bits();

    // Resulting `APyCFixedArray` fixed-point tensor
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // Special case #1: The resulting number of bits fit in a single limb
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        VECTORIZE_LOOP
        for (std::size_t i = 0; i < _nitems; i++) {
            result._data[2 * i + 0]
                = (apy_limb_signed_t)_data[i] * (apy_limb_signed_t)rhs.real_begin()[0];
            result._data[2 * i + 1]
                = (apy_limb_signed_t)_data[i] * (apy_limb_signed_t)rhs.imag_begin()[0];
        }
        return result; // early exit
    }

    // Special case #2: Both arguments are single limb, result two limbs
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {

        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            if (unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < _nitems; i++) {
                    complex_real_multiplication_1_1_2(
                        result._data.data() + i * 4, // dst
                        &rhs.real_begin()[0], // src2 (pointer to complex constant)
                        _data.data() + i      // src1 (pointer to real part of constant)
                    );
                }
                return result;
            } else {
                // Left-hand side is single limb, right-hand side (complex) is two limbs
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < _nitems; i++) {
                    complex_real_multiplication_2_1_2(
                        result._data.data() + i * 4, // dst
                        &rhs.real_begin()[0], // src2 (pointer to complex constant)
                        _data.data() + i      // src1 (pointer to real part of constant)
                    );
                }
                return result;
            }
        } else {
            APY_ASSERT(unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS);
            // Left-hand side is two limbs, right-hand side is single limb
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                complex_real_multiplication_1_2_2(
                    result._data.data() + i * 4, // dst
                    &rhs.real_begin()[0],        // src2 (pointer to complex constant)
                    _data.data() + i * 2 // src1 (pointer to real part of constant)
                );
            }
            return result;
        }
    }

    // General case: This always works but is slower than the special cases.
    auto op2_real_begin = rhs.real_begin();
    auto op2_real_end = rhs.real_end();
    auto op2_size = std::distance(op2_real_begin, op2_real_end);
    std::vector<apy_limb_t> op2_real_abs(op2_size);
    // Compute the absolute value of operand, as required by multiplication algorithm
    bool sign2_real
        = limb_vector_abs(op2_real_begin, op2_real_end, op2_real_abs.begin());

    auto op2_imag_begin = rhs.imag_begin();
    auto op2_imag_end = rhs.imag_end();
    std::vector<apy_limb_t> op2_imag_abs(op2_size);
    // Compute the absolute value of operand, as required by multiplication algorithm
    bool sign2_imag
        = limb_vector_abs(op2_imag_begin, op2_imag_end, op2_imag_abs.begin());

    // Perform multiplication for each element in the tensor.
    // `apy_unsigned_multiplication` requires: "The destination has to have space for
    // `s1n` + `s2n` limbs, even if the product’s most significant limbs are zero."
    std::vector<apy_limb_t> res_tmp_vec(_itemsize + op2_size, 0);
    std::vector<apy_limb_t> op1_abs(_itemsize);
    auto op1_begin = _data.begin();
    for (std::size_t i = 0; i < _nitems; i++) {
        // Current working operands
        auto op1_end = op1_begin + _itemsize;

        // Compute the absolute value of operand, as required by multiplication
        // algorithm
        bool sign1 = limb_vector_abs(op1_begin, op1_end, op1_abs.begin());

        // Evaluate resulting sign
        bool real_result_sign = sign1 ^ sign2_real;

        // Perform the multiplication
        if (op1_abs.size() < op2_real_abs.size()) {
            apy_unsigned_multiplication(
                res_tmp_vec.data(),  // dst
                op2_real_abs.data(), // src1
                op2_real_abs.size(), // src1 limb vector length
                op1_abs.data(),      // src2
                op1_abs.size()       // src2 limb vector length
            );
        } else {
            apy_unsigned_multiplication(
                res_tmp_vec.data(),  // dst
                op1_abs.data(),      // src1
                op1_abs.size(),      // src1 limb vector length
                op2_real_abs.data(), // src2
                op2_real_abs.size()  // src2 limb vector length
            );
        }

        // Handle sign
        if (real_result_sign) {
            limb_vector_negate(
                res_tmp_vec.begin(),
                res_tmp_vec.begin() + result._itemsize / 2,
                result._data.begin() + (2 * i + 0) * result._itemsize / 2
            );
        } else {
            // Copy into resulting vector
            std::copy_n(
                res_tmp_vec.begin(),
                result._itemsize / 2,
                result._data.begin() + (2 * i + 0) * result._itemsize / 2
            );
        }

        // Evaluate resulting sign
        bool imag_result_sign = sign1 ^ sign2_imag;

        // Perform the multiplication
        if (op1_abs.size() < op2_imag_abs.size()) {
            apy_unsigned_multiplication(
                res_tmp_vec.data(),  // dst
                op2_imag_abs.data(), // src1
                op2_imag_abs.size(), // src1 limb vector length
                op1_abs.data(),      // src2
                op1_abs.size()       // src2 limb vector length
            );
        } else {
            apy_unsigned_multiplication(
                res_tmp_vec.data(),  // dst
                op1_abs.data(),      // src1
                op1_abs.size(),      // src1 limb vector length
                op2_imag_abs.data(), // src2
                op2_imag_abs.size()  // src2 limb vector length
            );
        }

        // Handle sign
        if (imag_result_sign) {
            limb_vector_negate(
                res_tmp_vec.begin(),
                res_tmp_vec.begin() + result._itemsize / 2,
                result._data.begin() + (2 * i + 1) * result._itemsize / 2
            );
        } else {
            // Copy into resulting vector
            std::copy_n(
                res_tmp_vec.begin(),
                result._itemsize / 2,
                result._data.begin() + (2 * i + 1) * result._itemsize / 2
            );
        }

        op1_begin = op1_end;
    }
    return result;
}

APyFixedArray APyFixedArray::operator/(const APyFixedArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::divides<>>(rhs, "__truediv__");
    }

    if (std::size_t(rhs.bits()) <= APY_LIMB_SIZE_BITS
        && simd::vector_any_zero(rhs._data.begin(), rhs._data.size())) {
        PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
        throw nb::python_error();
    }

    const int res_int_bits = int_bits() + rhs.frac_bits() + 1;
    const int res_frac_bits = frac_bits() + rhs.int_bits();
    const int res_bits = res_int_bits + res_frac_bits;
    APyFixedArray result(_shape, res_bits, res_int_bits);

    // Special case #1: The resulting number of bits fit in a single limb
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_shift_div_signed(
            std::begin(_data),        // src1 (numerator)
            std::begin(rhs._data),    // src2 (denominator)
            std::begin(result._data), // dst
            rhs.bits(),               // numerator shift amount
            _data.size()              // vector elements
        );
        return result; // early exit
    }

    // Special case #2: Result fits in two limbs. Plus correct
    // compiler/limb size
#if (COMPILER_LIMB_SIZE == 64)
#if defined(__SIZEOF_INT128__)
    // Specialization when __int128 is available
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        __int128 denominator;
        if (unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
            if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < _nitems; i++) {
                    denominator = (__int128)(apy_limb_signed_t)rhs._data[i];
                    // No need to check if denominator is zero, as this is already
                    // checked by SIMD specialization above
                    __int128 numerator = (__int128)(apy_limb_signed_t)_data[i];
                    numerator <<= rhs.bits();
                    auto tmp_res = numerator / denominator;
                    result._data[2 * i + 0] = apy_limb_t(tmp_res);
                    result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
                }
            } else {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < _nitems; i++) {
                    denominator = (__int128)(apy_limb_signed_t)rhs._data[i];
                    // No need to check if denominator is zero, as this is already
                    // checked by SIMD specialization above
                    __int128 numerator = (__int128)_data[2 * i];
                    numerator |= ((__int128)(apy_limb_signed_t)_data[2 * i + 1])
                        << APY_LIMB_SIZE_BITS;
                    numerator <<= rhs.bits();
                    auto tmp_res = numerator / denominator;
                    result._data[2 * i + 0] = apy_limb_t(tmp_res);
                    result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            APY_ASSERT(unsigned(bits()) <= APY_LIMB_SIZE_BITS);
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                denominator = (__int128)rhs._data[2 * i];
                denominator |= (__int128)(apy_limb_signed_t)rhs._data[2 * i + 1]
                    << APY_LIMB_SIZE_BITS;
                if (denominator == 0) {
                    PyErr_SetString(
                        PyExc_ZeroDivisionError, "fixed-point division by zero"
                    );
                    throw nb::python_error();
                }
                __int128 numerator = (__int128)(apy_limb_signed_t)_data[i];
                numerator <<= rhs.bits();
                auto tmp_res = numerator / denominator;
                result._data[2 * i + 0] = apy_limb_t(tmp_res);
                result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
            }
        }
        return result;
    }
#endif
#endif
#if (COMPILER_LIMB_SIZE == 32)
    // Specialization using 64-bit division
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        std::int64_t denominator;
        if (unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
            if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < _nitems; i++) {
                    denominator = (std::int64_t)(apy_limb_signed_t)rhs._data[i];
                    // No need to check if denominator is zero, as this is already
                    // checked by SIMD specialization above
                    std::int64_t numerator = (std::int64_t)(apy_limb_signed_t)_data[i];
                    numerator <<= rhs.bits();
                    auto tmp_res = numerator / denominator;
                    result._data[2 * i + 0] = apy_limb_t(tmp_res);
                    result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
                }
            } else {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < _nitems; i++) {
                    denominator = (std::int64_t)(apy_limb_signed_t)rhs._data[i];
                    // No need to check if denominator is zero, as this is already
                    // checked by SIMD specialization above
                    std::int64_t numerator = (std::int64_t)_data[2 * i];
                    numerator |= ((std::int64_t)(apy_limb_signed_t)_data[2 * i + 1])
                        << APY_LIMB_SIZE_BITS;
                    numerator <<= rhs.bits();
                    auto tmp_res = numerator / denominator;
                    result._data[2 * i + 0] = apy_limb_t(tmp_res);
                    result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            APY_ASSERT(unsigned(bits()) <= APY_LIMB_SIZE_BITS);
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {

                denominator = (std::int64_t)rhs._data[2 * i];
                denominator |= (std::int64_t)(apy_limb_signed_t)rhs._data[2 * i + 1]
                    << APY_LIMB_SIZE_BITS;
                if (denominator == 0) {
                    PyErr_SetString(
                        PyExc_ZeroDivisionError, "fixed-point division by zero"
                    );
                    throw nb::python_error();
                }
                std::int64_t numerator = (std::int64_t)(apy_limb_signed_t)_data[i];
                numerator <<= rhs.bits();
                auto tmp_res = numerator / denominator;
                result._data[2 * i + 0] = apy_limb_t(tmp_res);
                result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
            }
        }
        return result;
    }
#endif

    // General case: This always works but is slower than the special cases.
    ScratchVector<apy_limb_t, 16> scratch(result._itemsize + rhs._itemsize);

    for (std::size_t i = 0; i < _nitems; i++) {
        if (limb_vector_is_zero(
                std::begin(rhs._data) + (i + 0) * rhs._itemsize,
                std::begin(rhs._data) + (i + 1) * rhs._itemsize
            )) {
            PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
            throw nb::python_error();
        }
        fixed_point_division_generic(
            std::begin(result._data) + i * result._itemsize,
            std::begin(_data) + (i + 0) * _itemsize,
            std::begin(_data) + (i + 1) * _itemsize,
            std::begin(rhs._data) + (i + 0) * rhs._itemsize,
            std::begin(rhs._data) + (i + 1) * rhs._itemsize,
            rhs.bits(),
            result._itemsize,
            scratch
        );
    }
    return result;
}

APyFixedArray APyFixedArray::operator/(const APyFixed& rhs) const
{
    if (rhs.is_zero()) {
        PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
        throw nb::python_error();
    }

    const int res_int_bits = int_bits() + rhs.frac_bits() + 1;
    const int res_frac_bits = frac_bits() + rhs.int_bits();
    const int res_bits = res_int_bits + res_frac_bits;
    APyFixedArray result(_shape, res_bits, res_int_bits);

    // Special case #1: The resulting number of bits fit in a single limb
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_shift_div_const_signed(
            std::begin(_data),        // src1 (numerator)
            rhs._data[0],             // src2 (constant denominator)
            std::begin(result._data), // dst
            rhs.bits(),               // numerator shift amount
            _data.size()              // vector elements
        );
        return result; // early exit
    }

    // Special case #2: Result fits in two limbs. Plus correct
    // compiler/limb size
#if (COMPILER_LIMB_SIZE == 64)
#if defined(__SIZEOF_INT128__)
    // Specialization when __int128 is available
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        __int128 denominator;
        if (unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
            denominator = (__int128)(apy_limb_signed_t)rhs._data[0];
        } else {
            denominator = (__int128)rhs._data[0];
            denominator |= (__int128)(apy_limb_signed_t)rhs._data[1]
                << APY_LIMB_SIZE_BITS;
        }
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                __int128 numerator = (__int128)(apy_limb_signed_t)_data[i];
                numerator <<= rhs.bits();
                auto tmp_res = numerator / denominator;
                result._data[2 * i + 0] = apy_limb_t(tmp_res);
                result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
            }
        } else {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                __int128 numerator = (__int128)_data[2 * i];
                numerator |= ((__int128)(apy_limb_signed_t)_data[2 * i + 1])
                    << APY_LIMB_SIZE_BITS;
                numerator <<= rhs.bits();
                auto tmp_res = numerator / denominator;
                result._data[2 * i + 0] = apy_limb_t(tmp_res);
                result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
            }
        }
        return result;
    }
#endif
#endif
#if (COMPILER_LIMB_SIZE == 32)
    // Specialization using 64-bit division
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        std::int64_t denominator;
        if (unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
            denominator = (std::int64_t)(apy_limb_signed_t)rhs._data[0];
        } else {
            denominator = (std::int64_t)rhs._data[0];
            denominator |= (std::int64_t)(apy_limb_signed_t)rhs._data[1]
                << APY_LIMB_SIZE_BITS;
        }
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                std::int64_t numerator = (std::int64_t)(apy_limb_signed_t)(_data[i]);
                numerator <<= rhs.bits();
                auto tmp_res = numerator / denominator;
                result._data[2 * i + 0] = apy_limb_t(tmp_res);
                result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
            }
        } else {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                std::int64_t numerator = std::int64_t(_data[2 * i]);
                numerator |= (std::int64_t)(apy_limb_signed_t)_data[2 * i + 1]
                    << APY_LIMB_SIZE_BITS;
                numerator <<= rhs.bits();
                auto tmp_res = numerator / denominator;
                result._data[2 * i + 0] = apy_limb_t(tmp_res);
                result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
            }
        }
        return result;
    }
#endif

    // General case: This always works but is slower than the special cases.

    // Absolute value denominator. `apy_unsigned_division` requires the number of
    // *significant* limbs in denominator
    ScratchVector<apy_limb_t> abs_den(rhs.vector_size());
    bool den_sign = limb_vector_abs(
        std::begin(rhs._data), std::end(rhs._data), std::begin(abs_den)
    );
    std::size_t den_significant_limbs
        = significant_limbs(std::begin(abs_den), std::end(abs_den));

    APY_ASSERT(den_significant_limbs > 0);
    APY_ASSERT(result._itemsize >= den_significant_limbs);

    // Absolute value left-shifted numerator
    ScratchVector<apy_limb_t> abs_num(result._itemsize);

    // Compute inverse
    auto inv = APyDivInverse(abs_den.data(), den_significant_limbs);

    // Normalize denominator
    if (inv.norm_shift) {
        apy_limb_t carry = apy_inplace_left_shift(
            abs_den.begin(), abs_den.begin() + den_significant_limbs, inv.norm_shift
        );
        APY_ASSERT(carry == 0);
        (void)carry; // Avoid unused-warning
    }
    for (std::size_t i = 0; i < _nitems; i++) {
        std::fill(std::begin(abs_num), std::end(abs_num), 0);
        bool num_sign = limb_vector_abs(
            std::begin(_data) + (i + 0) * _itemsize,
            std::begin(_data) + (i + 1) * _itemsize,
            std::begin(abs_num)
        );
        limb_vector_lsl(abs_num.begin(), abs_num.end(), rhs.bits());
        auto quotient = result._data.begin() + i * result._itemsize;

        apy_unsigned_division_preinverted(
            quotient,                                // Quotient
            abs_num.begin(),                         // Numerator
            abs_num.begin() + result._itemsize,      // Numerator end
            abs_den.begin(),                         // Denominator
            abs_den.begin() + den_significant_limbs, // Denominator end
            &inv                                     // Inverse
        );

        // Negate result if negative
        if (num_sign ^ den_sign) {
            limb_vector_negate_inplace(
                result._data.begin() + i * result._itemsize,
                result._data.begin() + (i + 1) * result._itemsize
            );
        }
    }
    return result;
}

APyCFixedArray APyFixedArray::operator/(const APyCFixedArray& rhs) const
{
    return APyCFixedArray(*this) / rhs;
}

APyCFixedArray APyFixedArray::operator/(const APyCFixed& rhs) const
{
    return APyCFixedArray(*this) / rhs;
}

APyFixedArray APyFixedArray::rdiv(const APyFixed& lhs) const
{
    if (std::size_t(bits()) <= APY_LIMB_SIZE_BITS
        && simd::vector_any_zero(_data.begin(), _data.size())) {
        PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
        throw nb::python_error();
    }

    const int res_int_bits = lhs.int_bits() + frac_bits() + 1;
    const int res_frac_bits = lhs.frac_bits() + int_bits();
    const int res_bits = res_int_bits + res_frac_bits;
    APyFixedArray result(_shape, res_bits, res_int_bits);

    // Special case #1: The resulting number of bits fit in a single limb
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_rdiv_const_signed(
            std::begin(_data),        // src2 (denominator)
            lhs._data[0] << bits(),   // src1 (constant numerator)
            std::begin(result._data), // dst
            _data.size()              // vector elements
        );
        return result;
    }

    // Special case #2: Result fits in two limbs. Plus correct
    // compiler/limb size
#if (COMPILER_LIMB_SIZE == 64)
#if defined(__SIZEOF_INT128__)
    // Specialization when __int128 is available
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        __int128 numerator;
        if (unsigned(lhs.bits()) <= APY_LIMB_SIZE_BITS) {
            numerator = (__int128)(apy_limb_signed_t)lhs._data[0];
        } else {
            numerator = (__int128)lhs._data[0];
            numerator |= (__int128)(apy_limb_signed_t)lhs._data[1]
                << APY_LIMB_SIZE_BITS;
        }
        numerator <<= bits();
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                __int128 denominator = (__int128)(apy_limb_signed_t)_data[i];
                // No need to check if denominator is zero, as this is already checked
                // by SIMD specialization above
                auto tmp_res = numerator / denominator;
                result._data[2 * i + 0] = apy_limb_t(tmp_res);
                result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
            }
        } else {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                __int128 denominator = (__int128)_data[2 * i];
                denominator |= ((__int128)(apy_limb_signed_t)_data[2 * i + 1])
                    << APY_LIMB_SIZE_BITS;
                if (denominator == 0) {
                    PyErr_SetString(
                        PyExc_ZeroDivisionError, "fixed-point division by zero"
                    );
                    throw nb::python_error();
                }
                auto tmp_res = numerator / denominator;
                result._data[2 * i + 0] = apy_limb_t(tmp_res);
                result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
            }
        }
        return result;
    }
#endif
#endif
#if (COMPILER_LIMB_SIZE == 32)
    // Specialization using 64-bit division
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        std::int64_t numerator;
        if (unsigned(lhs.bits()) <= APY_LIMB_SIZE_BITS) {
            numerator = (std::int64_t)(apy_limb_signed_t)lhs._data[0];
        } else {
            numerator = (std::int64_t)lhs._data[0];
            numerator |= (std::int64_t)(apy_limb_signed_t)lhs._data[1]
                << APY_LIMB_SIZE_BITS;
        }
        numerator <<= bits();
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                std::int64_t denominator = (std::int64_t)(apy_limb_signed_t)(_data[i]);
                // No need to check if denominator is zero, as this is already checked
                // by SIMD specialization above
                auto tmp_res = numerator / denominator;
                result._data[2 * i + 0] = apy_limb_t(tmp_res);
                result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
            }
        } else {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < _nitems; i++) {
                std::int64_t denominator = std::int64_t(_data[2 * i]);
                denominator |= (std::int64_t)(apy_limb_signed_t)_data[2 * i + 1]
                    << APY_LIMB_SIZE_BITS;
                if (denominator == 0) {
                    PyErr_SetString(
                        PyExc_ZeroDivisionError, "fixed-point division by zero"
                    );
                    throw nb::python_error();
                }

                auto tmp_res = numerator / denominator;
                result._data[2 * i + 0] = apy_limb_t(tmp_res);
                result._data[2 * i + 1] = apy_limb_t(tmp_res >> APY_LIMB_SIZE_BITS);
            }
        }
        return result;
    }
#endif

    // General case: This always works but is slower than the special cases.

    // Absolute value denominator
    ScratchVector<apy_limb_t> abs_den(_itemsize);

    // Absolute value left-shifted numerator. As `apy_unsigned_division` alters the
    // numerator on call, we allocate twice its size. The first half [ `0`,
    // `result._itemsize` ) is passed to `apy_unsigned_division` and [
    // `result._item_size`, `2*result._itemsize` ) is used to cache the left-shifted
    // absolute numerator.
    ScratchVector<apy_limb_t> abs_num(2 * result._itemsize);
    bool num_sign = limb_vector_abs(
        std::begin(lhs._data),
        std::end(lhs._data),
        std::begin(abs_num) + result._itemsize
    );
    limb_vector_lsl(std::begin(abs_num) + result._itemsize, std::end(abs_num), bits());

    for (std::size_t i = 0; i < _nitems; i++) {
        bool den_sign = limb_vector_abs(
            std::begin(_data) + (i + 0) * _itemsize,
            std::begin(_data) + (i + 1) * _itemsize,
            std::begin(abs_den)
        );
        std::copy_n(
            std::begin(abs_num) + result._itemsize,
            result._itemsize,
            std::begin(abs_num)
        );

        if (limb_vector_is_zero(std::begin(abs_den), std::end(abs_den))) {
            PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
            throw nb::python_error();
        }
        // `apy_unsigned_division` requires the number of *significant* limbs in
        // denominator
        std::size_t den_significant_limbs
            = significant_limbs(std::begin(abs_den), std::end(abs_den));
        apy_unsigned_division(
            result._data.begin() + i * result._itemsize, // Quotient
            abs_num.begin(),                             // Numerator
            abs_num.begin() + result._itemsize,          // Numerator end
            abs_den.begin(),                             // Denominator
            abs_den.begin() + den_significant_limbs      // Denominator end
        );

        // Negate result if negative
        if (num_sign ^ den_sign) {
            limb_vector_negate_inplace(
                result._data.begin() + i * result._itemsize,
                result._data.begin() + (i + 1) * result._itemsize
            );
        }
    }
    return result;
}

APyCFixedArray APyFixedArray::rdivc(const APyCFixed& lhs) const
{
    return APyCFixedArray(*this).rdiv(lhs);
}

APyFixedArray APyFixedArray::operator<<(const int shift_val) const
{
    // Left and right shift of data only affects the binary point in the data
    APyFixedArray result = *this;
    result._int_bits += shift_val;
    return result;
}

APyFixedArray APyFixedArray::operator>>(const int shift_val) const
{
    // Left and right shift of data only affects the binary point in the data
    APyFixedArray result = *this;
    result._int_bits -= shift_val;
    return result;
}

APyFixedArray& APyFixedArray::operator<<=(const int shift_val)
{
    // Left shift in place
    _int_bits += shift_val;
    return *this;
}

APyFixedArray& APyFixedArray::operator>>=(const int shift_val)
{
    // Right shift in place
    _int_bits -= shift_val;
    return *this;
}

template <typename T>
ThirdPartyArray<bool> APyFixedArray::operator==(const T& rhs) const
{
    auto is_zero = [](auto begin, auto end) { return limb_vector_is_zero(begin, end); };
    return make_third_party_ndarray(
        (*this - rhs).template to_ndarray<bool>(is_zero, "__eq__"), get_array_library()
    );
}

template <typename T>
ThirdPartyArray<bool> APyFixedArray::operator!=(const T& rhs) const
{
    auto is_non_zero
        = [](auto begin, auto end) { return !limb_vector_is_zero(begin, end); };
    return make_third_party_ndarray(
        (*this - rhs).template to_ndarray<bool>(is_non_zero, "__ne__"),
        get_array_library()
    );
}

template <typename T> ThirdPartyArray<bool> APyFixedArray::operator<(const T& rhs) const
{
    auto is_negative
        = [](auto begin, auto end) { return limb_vector_is_negative(begin, end); };
    return make_third_party_ndarray(
        (*this - rhs).template to_ndarray<bool>(is_negative, "__lt__"),
        get_array_library()
    );
}

template <typename T>
ThirdPartyArray<bool> APyFixedArray::operator<=(const T& rhs) const
{
    auto is_negative_or_zero = [](auto begin, auto end) {
        return limb_vector_is_negative(begin, end) || limb_vector_is_zero(begin, end);
    };
    return make_third_party_ndarray(
        (*this - rhs).template to_ndarray<bool>(is_negative_or_zero, "__le__"),
        get_array_library()
    );
}

template <typename T> ThirdPartyArray<bool> APyFixedArray::operator>(const T& rhs) const
{
    auto is_strict_positive = [](auto begin, auto end) {
        return !limb_vector_is_negative(begin, end) && !limb_vector_is_zero(begin, end);
    };
    return make_third_party_ndarray(
        (*this - rhs).template to_ndarray<bool>(is_strict_positive, "__gt__"),
        get_array_library()
    );
}

template <typename T>
ThirdPartyArray<bool> APyFixedArray::operator>=(const T& rhs) const
{
    auto is_non_negative
        = [](auto begin, auto end) { return !limb_vector_is_negative(begin, end); };
    return make_third_party_ndarray(
        (*this - rhs).template to_ndarray<bool>(is_non_negative, "__ge__"),
        get_array_library()
    );
}

using ComparissonArray = ThirdPartyArray<bool>;

// Explicit instantiation of needed comparison functions
template ComparissonArray APyFixedArray::operator==(const APyFixedArray& rhs) const;
template ComparissonArray APyFixedArray::operator==(const APyFixed& rhs) const;
template ComparissonArray APyFixedArray::operator!=(const APyFixedArray& rhs) const;
template ComparissonArray APyFixedArray::operator!=(const APyFixed& rhs) const;
template ComparissonArray APyFixedArray::operator<(const APyFixedArray& rhs) const;
template ComparissonArray APyFixedArray::operator<(const APyFixed& rhs) const;
template ComparissonArray APyFixedArray::operator<=(const APyFixedArray& rhs) const;
template ComparissonArray APyFixedArray::operator<=(const APyFixed& rhs) const;
template ComparissonArray APyFixedArray::operator>(const APyFixedArray& rhs) const;
template ComparissonArray APyFixedArray::operator>(const APyFixed& rhs) const;
template ComparissonArray APyFixedArray::operator>=(const APyFixedArray& rhs) const;
template ComparissonArray APyFixedArray::operator>=(const APyFixed& rhs) const;

ThirdPartyArray<std::size_t> APyFixedArray::trailing_zeros() const
{
    std::size_t bits = std::size_t(_bits);
    auto t_zeros = [bits](auto begin, auto end) {
        return std::min(bits, limb_vector_trailing_zeros(begin, end));
    };
    return make_third_party_ndarray(
        (*this).template to_ndarray<std::size_t>(t_zeros, ""), get_array_library()
    );
}

ThirdPartyArray<std::size_t> APyFixedArray::leading_zeros() const
{
    std::size_t utilized_bits_last_limb = ((bits() - 1) % APY_LIMB_SIZE_BITS) + 1;
    auto l_zeros = [utilized_bits_last_limb](auto begin, auto end) {
        std::size_t leading_zeros = limb_vector_leading_zeros(begin, end);
        return (leading_zeros == 0)
            ? 0
            : (leading_zeros - (APY_LIMB_SIZE_BITS - utilized_bits_last_limb));
    };
    return make_third_party_ndarray(
        (*this).template to_ndarray<std::size_t>(l_zeros, ""), get_array_library()
    );
}

ThirdPartyArray<std::size_t> APyFixedArray::leading_ones() const
{
    std::size_t utilized_bits_last_limb = ((bits() - 1) % APY_LIMB_SIZE_BITS) + 1;
    auto l_ones = [utilized_bits_last_limb](auto begin, auto end) {
        std::size_t leading_ones = limb_vector_leading_ones(begin, end);
        return (leading_ones == 0)
            ? 0
            : (leading_ones - (APY_LIMB_SIZE_BITS - utilized_bits_last_limb));
    };
    return make_third_party_ndarray(
        (*this).template to_ndarray<std::size_t>(l_ones, ""), get_array_library()
    );
}

ThirdPartyArray<std::size_t> APyFixedArray::leading_signs() const
{
    std::size_t utilized_bits_last_limb = ((bits() - 1) % APY_LIMB_SIZE_BITS) + 1;
    auto l_signs = [utilized_bits_last_limb](auto begin, auto end) {
        std::size_t leading_signs = std::max(
            limb_vector_leading_zeros(begin, end), limb_vector_leading_ones(begin, end)
        );
        return (leading_signs == 0)
            ? 0
            : (leading_signs - (APY_LIMB_SIZE_BITS - utilized_bits_last_limb));
    };
    return make_third_party_ndarray(
        (*this).template to_ndarray<std::size_t>(l_signs, ""), get_array_library()
    );
}

ThirdPartyArray<bool> APyFixedArray::is_zero() const
{
    auto is_z = [](auto begin, auto end) { return limb_vector_is_zero(begin, end); };
    return make_third_party_ndarray(
        (*this).template to_ndarray<bool>(is_z, ""), get_array_library()
    );
}

std::variant<APyFixedArray, APyFixed>
APyFixedArray::matmul(const APyFixedArray& rhs) const
{
    APY_ASSERT(ndim() >= 1);
    APY_ASSERT(rhs.ndim() >= 1);

    using RESULT_TYPE = std::variant<APyFixedArray, APyFixed>;
    if (ndim() == 1 && rhs.ndim() == 1) {
        if (_shape[0] == rhs._shape[0]) {
            // Dimensionality for a standard scalar inner product checks out. Perform
            // the checked inner product.
            return RESULT_TYPE(
                std::in_place_type<APyFixed>,
                _checked_inner_product(rhs, get_accumulator_mode_fixed())
            );
        }
    } else if (ndim() == 2 && (rhs.ndim() == 1 || rhs.ndim() == 2)) {
        if (_shape[1] == rhs._shape[0]) {
            // Dimensionality for a standard 2D matrix multiplication checks out.
            // Perform the checked 2D matrix
            return RESULT_TYPE(
                std::in_place_type<APyFixedArray>,
                _checked_2d_matmul(rhs, get_accumulator_mode_fixed())
            );
        }
    } else if (ndim() == 1 && rhs.ndim() == 2) {
        if (_shape[0] == rhs._shape[0]) {
            // Dimensionality for a vector-matrix multiplication checks out. Perform the
            // checked 2D matrix
            return RESULT_TYPE(
                std::in_place_type<APyFixedArray>,
                _checked_2d_matmul(rhs, get_accumulator_mode_fixed())
            );
        }
    }

    // Unsupported `__matmul__` dimensionality, raise exception
    throw std::length_error(
        fmt::format(
            "APyFixedArray.__matmul__: input shape mismatch, lhs: {}, rhs: {}",
            tuple_string_from_vec(_shape),
            tuple_string_from_vec(rhs._shape)
        )
    );
}

APyFixedArray APyFixedArray::outer_product(const APyFixedArray& rhs) const
{
    if (_ndim != 1 || rhs._ndim != 1) {
        std::string err_msg = fmt::format(
            "{}.outer: both `self` and `rhs` must be 1-D but "
            "`self.ndim`: {}, `rhs.ndim`: {}",
            ARRAY_NAME,
            _ndim,
            rhs._ndim
        );
        throw nb::value_error(err_msg.c_str());
    }

    const int res_bits = bits() + rhs.bits();
    const int res_int_bits = int_bits() + rhs.int_bits();
    APyFixedArray res({ _shape[0], rhs._shape[0] }, res_bits, res_int_bits);

    // Special case #1: single-limb product
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        VECTORIZE_LOOP
        for (std::size_t y = 0; y < _shape[0]; y++) {
            const auto offset = y * rhs._shape[0];
            simd::vector_mul_const(
                std::begin(rhs._data),
                _data[y],
                std::begin(res._data) + offset,
                rhs._shape[0]
            );
        }
        return res; // early exit
    }

    // Special case #2: both operands are single limb and product has two limbs
    if (unsigned(bits()) <= APY_LIMB_SIZE_BITS
        && unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
        VECTORIZE_LOOP
        for (std::size_t y = 0; y < _shape[0]; y++) {
            const auto offset = y * rhs._shape[0];
            VECTORIZE_LOOP
            for (std::size_t x = 0; x < rhs._shape[0]; x++) {
                auto [high, low] = long_signed_mult(_data[y], rhs._data[x]);
                res._data[2 * (offset + x) + 0] = low;
                res._data[2 * (offset + x) + 1] = high;
            }
        }
        return res; // early exit
    }

    // General case, always works but is the slowest
    ScratchVector<apy_limb_t, 8> op1_abs(_itemsize);
    ScratchVector<apy_limb_t, 8> op2_abs(rhs._itemsize);
    ScratchVector<apy_limb_t, 16> prod_abs(_itemsize + rhs._itemsize);
    const auto size = rhs._shape[0] * res._itemsize;
    if (_itemsize >= rhs._itemsize) {
        for (std::size_t y = 0; y < _shape[0]; y++) {
            const apy_limb_t* a = _data.data() + _itemsize * y;
            const auto dst_tmp = y * size + res._data.data();
            for (std::size_t x = 0; x < rhs._shape[0]; x++) {
                const apy_limb_t* b = rhs._data.data() + rhs._itemsize * x;
                auto* dst = dst_tmp + res._itemsize * x;
                fixed_point_product<true>(
                    a,                   // src1
                    b,                   // src2
                    dst,                 // dst
                    _itemsize,           // src1_limbs
                    rhs._itemsize,       // src2_limbs
                    res._itemsize,       // dst_limbs
                    std::begin(op1_abs), // op1_abs
                    std::begin(op2_abs), // op2_abs
                    std::begin(prod_abs) // prod_abs
                );
            }
        }
    } else {
        for (std::size_t y = 0; y < _shape[0]; y++) {
            const apy_limb_t* a = _data.data() + _itemsize * y;
            const auto dst_tmp = y * size + res._data.data();
            for (std::size_t x = 0; x < rhs._shape[0]; x++) {
                const apy_limb_t* b = rhs._data.data() + rhs._itemsize * x;
                auto* dst = dst_tmp + res._itemsize * x;
                fixed_point_product<false>(
                    a,                   // src1
                    b,                   // src2
                    dst,                 // dst
                    _itemsize,           // src1_limbs
                    rhs._itemsize,       // src2_limbs
                    res._itemsize,       // dst_limbs
                    std::begin(op1_abs), // op1_abs
                    std::begin(op2_abs), // op2_abs
                    std::begin(prod_abs) // prod_abs
                );
            }
        }
    }

    return res;
}

/* ********************************************************************************** *
 * *                               Other methods                                    * *
 * ********************************************************************************** */

std::variant<APyFixedArray, APyFixed>
APyFixedArray::sum(const std::optional<PyShapeParam_t>& py_axis) const
{
    // Extract axes to sum over
    std::vector<std::size_t> axes = cpp_axes_from_python(py_axis, _ndim);

    // Return how many elements will be summed together
    std::size_t n_elems = array_fold_get_elements(axes);

    // Compute the result word length
    int pad_bits = n_elems ? bit_width(n_elems - 1) : 0;
    int bits = _bits + pad_bits;
    int int_bits = _int_bits + pad_bits;
    std::size_t res_limbs = bits_to_limbs(bits);

    // Accumulation function
    auto fold = fold_accumulate<vector_type>(_itemsize, res_limbs);

    return array_fold(axes, fold, std::nullopt /* no init */, bits, int_bits);
}

APyFixedArray APyFixedArray::cumsum(std::optional<nb::int_> py_axis) const
{
    std::optional<std::size_t> axis = py_axis.has_value()
        ? std::optional<std::size_t>(nb::cast<std::size_t>(*py_axis))
        : std::nullopt;

    if (axis.has_value() && axis >= _ndim) {
        std::string msg = fmt::format(
            "APyFixedArray.cumsum: axis {} out of range (ndim = {})", *axis, _ndim
        );
        throw nb::index_error(msg.c_str());
    }

    // Return how many elements will be summed together
    std::size_t n_elems = axis.has_value() ? _shape[*axis] : _nitems;

    // Compute the result word length
    int pad_bits = n_elems ? bit_width(n_elems - 1) : 0;
    int bits = _bits + pad_bits;
    int int_bits = _int_bits + pad_bits;
    std::size_t res_limbs = bits_to_limbs(bits);

    // Accumulation function
    auto fold = fold_accumulate<vector_type>(_itemsize, res_limbs);

    auto post_proc = [](auto, auto) { /* no post processing */ };
    return array_fold_cumulative(axis, fold, post_proc, std::nullopt, bits, int_bits);
}

std::variant<APyFixedArray, APyFixed>
APyFixedArray::prod(const std::optional<PyShapeParam_t>& py_axis) const
{
    // Extract axes to sum over
    std::vector<std::size_t> axes = cpp_axes_from_python(py_axis, _ndim);

    // Return how many elements will be summed together
    std::size_t n_elems = array_fold_get_elements(axes);

    // Compute the result word length
    if (n_elems == 0) {
        // Empty array, return scalar one (NumPy semantics)
        using RESULT_TYPE = std::variant<APyFixedArray, APyFixed>;
        return RESULT_TYPE(
            std::in_place_type<APyFixed>, APyFixed::one(_bits, _int_bits)
        );
    } else {
        // Non-empty array
        int int_bits = n_elems * (_int_bits - 1) + 2;
        int frac_bits = n_elems * (_bits - _int_bits);
        int bits = int_bits + frac_bits;
        std::size_t res_limbs = bits_to_limbs(bits);

        // Multiplicative fold function function
        ScratchVector<apy_limb_t, 32> scratch(2 * res_limbs + 2 * _itemsize);
        auto fold_func = fold_multiply<vector_type>(_itemsize, res_limbs, scratch);

        APyFixed init_one(_bits, _int_bits, { apy_limb_t(1) });
        return array_fold(axes, fold_func, init_one, bits, int_bits);
    }
}

APyFixedArray APyFixedArray::cumprod(std::optional<nb::int_> py_axis) const
{
    std::optional<std::size_t> axis = py_axis.has_value()
        ? std::optional<std::size_t>(nb::cast<std::size_t>(*py_axis))
        : std::nullopt;

    if (axis.has_value() && axis >= _ndim) {
        std::string msg = fmt::format(
            "APyFixedArray.cumprod: axis {} out of range (ndim = {})", *axis, _ndim
        );
        throw nb::index_error(msg.c_str());
    }

    // Return how many elements will be folded together
    std::size_t n_elems = axis.has_value() ? _shape[*axis] : _nitems;

    // Compute the result word length
    int int_bits = std::max(int(n_elems * (_int_bits - 1) + 2), _int_bits);
    int frac_bits = std::max(int((_bits - _int_bits) * n_elems), _bits - _int_bits);
    int bits = int_bits + frac_bits;
    std::size_t res_limbs = bits_to_limbs(bits);

    // Multiplicative fold function
    ScratchVector<apy_limb_t, 32> scratch(2 * res_limbs + 2 * _itemsize);
    auto fold_func = fold_multiply<vector_type>(_itemsize, res_limbs, scratch);

    // Post processing: adjust the binary point of each partial product
    auto post_proc = [&](auto dst_it, std::size_t n) {
        int frac_bits = _bits - _int_bits;
        int shift_amnt = frac_bits < 0 ? -frac_bits * n : frac_bits * (n_elems - 1 - n);
        limb_vector_lsl(dst_it, dst_it + res_limbs, shift_amnt);
    };

    APyFixed init_one(_bits, _int_bits, { apy_limb_t(1) });
    return array_fold_cumulative(axis, fold_func, post_proc, init_one, bits, int_bits);
}

APyFixedArray APyFixedArray::convolve(
    const APyFixedArray& other, const ConvolutionMode conv_mode
) const
{
    if (ndim() != 1 || other.ndim() != 1) {
        auto msg = fmt::format(
            "can only convolve 1D arrays (lhs.ndim = {}, rhs.ndim = {})",
            ndim(),
            other.ndim()
        );
        throw nanobind::value_error(msg.c_str());
    }

    // Find the shorter array of `*this` and `other` based on length.
    bool swap = _shape[0] < other._shape[0];

    // Make a reverse copy of the shorter array
    APyFixedArray b_cpy = swap ? *this : other;
    multi_limb_reverse(std::begin(b_cpy._data), std::end(b_cpy._data), b_cpy._itemsize);

    // Let `a` be a pointer to the longer array, and let `b` be a pointer to the reverse
    // copy of the shorter array.
    const APyFixedArray* a = swap ? &other : this;
    const APyFixedArray* b = &b_cpy;

    // Get convolution properties from the convolution mode
    auto [len, n_left, n_right] = get_conv_lengths(conv_mode, a, b);

    int pad_bits = b->_shape[0] ? bit_width(b->_shape[0] - 1) : 0;
    int res_bits = a->bits() + b->bits() + pad_bits;
    int res_int_bits = a->int_bits() + b->int_bits() + pad_bits;
    std::optional<APyFixedAccumulatorOption> acc = get_accumulator_mode_fixed();
    if (acc.has_value()) {
        res_bits = acc->bits;
        res_int_bits = acc->int_bits;
    }

    APyFixedArray res({ len }, res_bits, res_int_bits);

    auto inner_product = FixedPointInnerProduct(a->spec(), b->spec(), res.spec(), acc);

    // Loop working variables
    std::size_t n = b->_shape[0] - n_left;
    auto dst = std::begin(res._data);
    auto src1 = std::cbegin(a->_data);
    auto src2 = std::cbegin(b->_data) + n_left * b->_itemsize;

    // `b` limits length of the inner product length
    for (std::size_t i = 0; i < n_left; i++) {
        inner_product(src1, src2, dst, n);
        src2 -= b->_itemsize;
        dst += res._itemsize;
        n++;
    }

    // full inner product length
    for (std::size_t i = 0; i < a->_shape[0] - b->_shape[0] + 1; i++) {
        inner_product(src1, src2, dst, n);
        src1 += a->_itemsize;
        dst += res._itemsize;
    }

    // `a` limits length of the inner product length
    for (std::size_t i = 0; i < n_right; i++) {
        n--;
        inner_product(src1, src2, dst, n);
        src1 += a->_itemsize;
        dst += res._itemsize;
    }

    return res;
}

std::variant<APyFixedArray, APyFixed>
APyFixedArray::max(const std::optional<PyShapeParam_t>& py_axis) const
{
    // Extract axes to sum over
    std::vector<std::size_t> axes = cpp_axes_from_python(py_axis, _ndim);

    // Min function
    std::function<void(vector_type::iterator, vector_type::const_iterator)> max_fold;
    if (unsigned(_bits) <= APY_LIMB_SIZE_BITS) {
        max_fold = [](auto dst_it, auto src_it) {
            *dst_it = apy_limb_signed_t(*src_it) < apy_limb_signed_t(*dst_it) ? *dst_it
                                                                              : *src_it;
        };
    } else {
        max_fold = [&](auto dst_it, auto src_it) {
            if (limb_vector_signed_less_than(dst_it, src_it, _itemsize)) {
                std::copy_n(src_it, _itemsize, dst_it);
            }
        };
    }

    auto init_min = APyFixed::get_min(_bits, _int_bits);
    return array_fold(axes, max_fold, init_min, _bits, _int_bits);
}

std::variant<APyFixedArray, APyFixed>
APyFixedArray::min(const std::optional<PyShapeParam_t>& py_axis) const
{
    // Extract axes to sum over
    std::vector<std::size_t> axes = cpp_axes_from_python(py_axis, _ndim);

    // Min function
    std::function<void(vector_type::iterator, vector_type::const_iterator)> min_fold;
    if (unsigned(_bits) <= APY_LIMB_SIZE_BITS) {
        min_fold = [](auto dst_it, auto src_it) {
            *dst_it = apy_limb_signed_t(*src_it) < apy_limb_signed_t(*dst_it) ? *src_it
                                                                              : *dst_it;
        };
    } else {
        min_fold = [&](auto dst_it, auto src_it) {
            if (limb_vector_signed_less_than(src_it, dst_it, _itemsize)) {
                std::copy_n(src_it, _itemsize, dst_it);
            }
        };
    }

    auto init_max = APyFixed::get_max(_bits, _int_bits);
    return array_fold(axes, min_fold, init_max, _bits, _int_bits);
}

std::string APyFixedArray::repr() const
{
    const auto formatter = [bits = _bits](auto cbegin_it, auto cend_it) -> std::string {
        std::vector<apy_limb_t> data(std::distance(cbegin_it, cend_it));
        std::copy(cbegin_it, cend_it, std::begin(data));

        // Zero sign bits outside of bit-range
        if (bits % APY_LIMB_SIZE_BITS) {
            apy_limb_t and_mask = (apy_limb_t(1) << (bits % APY_LIMB_SIZE_BITS)) - 1;
            data.back() &= and_mask;
        }
        return bcds_to_string(double_dabble(data));
    };
    return array_repr(
        { formatter },
        { fmt::format("int_bits={}", int_bits()),
          fmt::format("frac_bits={}", frac_bits()) }
    );
}

std::string APyFixedArray::to_string_dec() const
{
    FixedPointToDouble<vector_const_iterator> converter(spec());
    const auto formatter = [&](auto cbegin_it, auto cend_it) -> std::string {
        double fixed_as_double = converter(cbegin_it, cend_it);
        return fmt::format("{}", fixed_as_double);
    };

    return array_format(formatter, 88, false);
}

std::string APyFixedArray::to_string(int base) const
{
    switch (base) {
    case 10:
        return to_string_dec();
    default:
        auto msg = fmt::format("APyFixedArray.__str__: base={} is not supported", base);
        throw nb::value_error(msg.c_str());
    }
}

APyFixedArray APyFixedArray::abs() const
{
    // Increase word length of result by one
    const int res_int_bits = _int_bits + 1;
    const int res_bits = _bits + 1;

    // Resulting `APyFixedArray` fixed-point tensor
    APyFixedArray result(_shape, res_bits, res_int_bits);
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_abs(result._data.begin(), _data.begin(), _data.size());
        return result;
    }
    auto it_begin = _data.begin();
    for (std::size_t i = 0; i < _nitems; i++) {
        auto it_end = it_begin + _itemsize;
        limb_vector_abs(it_begin, it_end, result._data.begin() + i * result._itemsize);
        it_begin = it_end;
    }
    return result;
}

APyFixedArray APyFixedArray::next_up() const
{
    APyFixedArray result = *this;
    const APyFixed max_val = APyFixed::get_max(_bits, _int_bits);
    auto it_begin = result._data.begin();
    for (std::size_t i = 0; i < result._nitems; i++) {
        auto it_end = it_begin + result._itemsize;
        // Do not overflow past the maximum positive value
        if (!std::equal(it_begin, it_end, max_val.read_data().begin())) {
            limb_vector_add_one_lsb_inplace(it_begin, it_end);
        }
        it_begin = it_end;
    }
    return result;
}

APyFixedArray APyFixedArray::next_down() const
{
    APyFixedArray result = *this;
    const APyFixed min_val = APyFixed::get_min(_bits, _int_bits);
    auto it_begin = result._data.begin();
    for (std::size_t i = 0; i < result._nitems; i++) {
        auto it_end = it_begin + result._itemsize;
        // Do not underflow past the maximum negative value
        if (!std::equal(it_begin, it_end, min_val.read_data().begin())) {
            apy_inplace_subtraction_single_limb(it_begin, it_end, 1);
        }
        it_begin = it_end;
    }
    return result;
}

APyFixedArray APyFixedArray::operator-() const
{
    // Increase word length of result by one
    const int res_int_bits = _int_bits + 1;
    const int res_bits = _bits + 1;

    // Resulting `APyFixedArray` fixed-point tensor
    APyFixedArray result(_shape, res_bits, res_int_bits);
    /*
     * Specialization #1: Single limb `src` and `dst`
     */
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_neg(result._data.begin(), _data.begin(), _data.size());
        return result;
    }
    /*
     * Specialization #2: `src` and `dst` have equally many limbs
     */
    if (_itemsize == result._itemsize) {

        // Copy inverted data into the result
        simd::vector_not(result._data.begin(), _data.begin(), _itemsize * _nitems);
        auto it_begin = result._data.begin();
        for (std::size_t i = 0; i < _nitems; i++) {
            auto it_end = it_begin + result._itemsize;
            // Add one LSB to get negated results
            limb_vector_add_one_lsb_inplace(it_begin, it_end);
            it_begin = it_end;
        }
        return result; // early return specialization #2
    }

    /*
     * General case: `dst_limbs = src_limbs + 1`
     * Sign-extend as an additional limb is required
     */
    auto src_begin = _data.begin();
    auto dst_begin = result._data.begin();
    for (std::size_t i = 0; i < _nitems; i++) {
        auto src_end = src_begin + _itemsize;
        auto dst_end = dst_begin + result._itemsize;
        // Copy inverted data into the result
        std::transform(src_begin, src_end, dst_begin, std::bit_not {});
        std::fill(
            dst_begin + _itemsize,
            dst_end,
            // Add inverted sign-extension
            limb_vector_is_negative(src_begin, src_end) ? 0 : -1
        );
        // Add one LSB to get negated results
        limb_vector_add_one_lsb_inplace(dst_begin, dst_end);
        src_begin = src_end;
        dst_begin = dst_end;
    }
    return result;
}

APyFixedArray APyFixedArray::operator~() const
{
    // Resulting `APyFixedArray` fixed-point tensor
    APyFixedArray result(_shape, _bits, _int_bits);
    simd::vector_not(result._data.begin(), _data.begin(), _itemsize * _nitems);
    return result;
}

std::variant<
    nb::list,
    nb::ndarray<nb::numpy, std::uint64_t>,
    nb::ndarray<nb::numpy, std::uint32_t>,
    nb::ndarray<nb::numpy, std::uint16_t>,
    nb::ndarray<nb::numpy, std::uint8_t>>
APyFixedArray::to_bits(bool numpy) const
{
    using RESULT_TYPE = std::variant<
        nb::list,
        nb::ndarray<nb::numpy, std::uint64_t>,
        nb::ndarray<nb::numpy, std::uint32_t>,
        nb::ndarray<nb::numpy, std::uint16_t>,
        nb::ndarray<nb::numpy, std::uint8_t>>;

    if (numpy) {
        if (bits() <= 8) {
            return RESULT_TYPE(
                std::in_place_type<nb::ndarray<nb::numpy, std::uint8_t>>,
                to_bits_ndarray<nb::numpy, std::uint8_t>()
            );
        } else if (bits() <= 16) {
            return RESULT_TYPE(
                std::in_place_type<nb::ndarray<nb::numpy, std::uint16_t>>,
                to_bits_ndarray<nb::numpy, std::uint16_t>()
            );
        } else if (bits() <= 32) {
            return RESULT_TYPE(
                std::in_place_type<nb::ndarray<nb::numpy, std::uint32_t>>,
                to_bits_ndarray<nb::numpy, std::uint32_t>()
            );
        } else {
            return RESULT_TYPE(
                std::in_place_type<nb::ndarray<nb::numpy, std::uint64_t>>,
                to_bits_ndarray<nb::numpy, std::uint64_t>()
            );
        }
    } else {
        auto it = std::cbegin(_data);
        return RESULT_TYPE(
            std::in_place_type<nb::list>, to_bits_python_recursive_descent(0, it)
        );
    }
}

nb::list APyFixedArray::to_bits_python_recursive_descent(
    std::size_t dim,
    APyBuffer<apy_limb_t>::vector_type::const_iterator& it,
    bool vec_is_signed
) const
{
    nb::list result;
    if (dim == _ndim - 1) {
        // Most inner dimension: append data
        for (std::size_t i = 0; i < _shape[dim]; i++) {
            result.append(python_limb_vec_to_long(
                it,                         // start
                it + _itemsize,             // stop
                vec_is_signed,              // vec_is_signed
                bits() % APY_LIMB_SIZE_BITS // bits_last_limb
            ));
            it += _itemsize;
        }
    } else {
        // We need to go deeper...
        for (std::size_t i = 0; i < _shape[dim]; i++) {
            result.append(to_bits_python_recursive_descent(dim + 1, it));
        }
    }
    return result;
}

template <typename NB_ARRAY_TYPE, typename INT_TYPE>
nb::ndarray<NB_ARRAY_TYPE, INT_TYPE> APyFixedArray::to_bits_ndarray() const
{
    constexpr std::size_t INT_TYPE_SIZE_BITS = 8 * sizeof(INT_TYPE);
    if (bits() > int(INT_TYPE_SIZE_BITS)) {
        throw nb::value_error(
            fmt::format(
                "APyFixedArray::to_bits_ndarray(): only supports <= {}-bit elements",
                INT_TYPE_SIZE_BITS
            )
                .c_str()
        );
    }

    INT_TYPE* result_data = new INT_TYPE[_nitems];
    const INT_TYPE MASK = (INT_TYPE(1) << (_bits % INT_TYPE_SIZE_BITS)) - 1;
    if (_itemsize == 1) {
        if (_bits % (INT_TYPE_SIZE_BITS)) {
            for (std::size_t i = 0; i < _nitems; i++) {
                result_data[i] = INT_TYPE(_data[i]) & MASK;
            }
        } else {
            for (std::size_t i = 0; i < _nitems; i++) {
                result_data[i] = INT_TYPE(_data[i]);
            }
        }
    } else {
        if (_bits % (INT_TYPE_SIZE_BITS)) {
            for (std::size_t i = 0; i < _nitems; i++) {
                INT_TYPE value {};

                // Endian-safe copy
                for (std::size_t j = 0; j < _itemsize; j++) {
                    const std::size_t shift = j * APY_LIMB_SIZE_BITS;
                    value |= INT_TYPE(_data[i * _itemsize + j]) << shift;
                }

                result_data[i] = value & MASK;
            }
        } else {
            for (std::size_t i = 0; i < _nitems; i++) {
                INT_TYPE value {};
                // Endian-safe copy
                for (std::size_t j = 0; j < _itemsize; j++) {
                    const std::size_t shift = j * APY_LIMB_SIZE_BITS;
                    value |= INT_TYPE(_data[i * _itemsize + j]) << shift;
                }
                result_data[i] = value;
            }
        }
    }

    // Delete `result_data` when the `owner` capsule expires
    nb::capsule owner(result_data, [](void* p) noexcept { delete[] (INT_TYPE*)p; });

    return nb::ndarray<NB_ARRAY_TYPE, INT_TYPE>(
        result_data, _ndim, _shape.data(), owner
    );
}

nb::list APyFixedArray::to_signed_bits() const
{
    auto it = std::cbegin(_data);
    return to_bits_python_recursive_descent(0, it, true);
}

nb::ndarray<nb::numpy, double>
APyFixedArray::to_numpy(std::optional<nb::object> dtype, std::optional<bool> copy) const
{
    (void)dtype;

    FixedPointToDouble<vector_const_iterator> converter(spec());
    return nb::ndarray<nb::numpy, double>(
        to_ndarray<double>(converter, "to_numpy", copy)
    );
}

APyFixedArray APyFixedArray::cast(
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<QuantizationMode> quantization,
    std::optional<OverflowMode> overflow,
    std::optional<int> bits
) const
{
    // Sanitize the input (bit-specifier validity tested in `bits_from_optional()`)
    const auto [new_bits, new_int_bits]
        = bits_from_optional_cast(bits, int_bits, frac_bits, _bits, _int_bits);

    const APyFixedCastOption cast_option = get_fixed_cast_mode();
    const auto quantization_mode = quantization.value_or(cast_option.quantization);
    const auto overflow_mode = overflow.value_or(cast_option.overflow);

    // The new result array (`bit_specifier_sanitize()` called in constructor)
    std::size_t result_limbs = bits_to_limbs(new_bits);
    std::size_t pad_limbs
        = bits_to_limbs(fixed_point_cast_bits(_bits, _int_bits, new_bits, new_int_bits))
        - result_limbs;
    APyFixedArray::vector_type result_data(
        checked_size_mul(_nitems, result_limbs) + pad_limbs
    );

    // Do the casting: `fixed_point_cast_unsafe` is safe to use because of `pad_limbs`
    for (std::size_t i = 0; i < _nitems; i++) {
        fixed_point_cast_unsafe(
            std::begin(_data) + (i + 0) * _itemsize,
            std::begin(_data) + (i + 1) * _itemsize,
            std::begin(result_data) + (i + 0) * result_limbs,
            std::begin(result_data) + (i + 1) * result_limbs + pad_limbs,
            _bits,
            _int_bits,
            new_bits,
            new_int_bits,
            quantization_mode,
            overflow_mode
        );
    }

    result_data.resize(checked_size_mul(_nitems, result_limbs));
    return APyFixedArray(_shape, new_bits, new_int_bits, std::move(result_data));
}

std::tuple<int, int, std::vector<std::size_t>, std::vector<std::uint64_t>>
APyFixedArray::python_pickle() const
{
    // While pickling, we convert the limb vector to a 64-bit vector, so that the
    // serialized data becomes consistent between 32-bit and 64-bit systems
    auto&& u64_vec = limb_vector_to_u64_vec(std::begin(_data), std::end(_data));
    return std::make_tuple(_bits, _int_bits, _shape, u64_vec);
}

//! Python un-pickling
void APyFixedArray::python_unpickle(
    APyFixedArray* apyfixedarray,
    const std::tuple<int, int, std::vector<std::size_t>, std::vector<std::uint64_t>>&
        state
)
{
    auto&& [bits, int_bits, shape, u64_vec] = state;
    APyFixedArray new_fx(shape, bits, int_bits);
    new_fx._data = limb_vector_from_u64_vec<APyFixedArray::vector_type>(u64_vec);
    new_fx._data.resize(bits_to_limbs(bits) * fold_shape(shape));
    new (apyfixedarray) APyFixedArray(new_fx);
}

/* ********************************************************************************** *
 * *                      Static conversion from other types                          *
 * ********************************************************************************** */

APyFixedArray APyFixedArray::from_numbers(
    const nb::typed<nb::iterable, nb::any>& number_seq,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    if (nb::isinstance<nb::ndarray<>>(number_seq)) {
        // Sequence is NDArray. Initialize using `from_array`
        auto ndarray = nb::cast<nb::ndarray<nb::c_contig>>(number_seq);
        return from_array(ndarray, int_bits, frac_bits, bits);
    }

    APyFixedArray result(
        python_iterable_extract_shape<false, nb::float_, nb::int_, APyFixed, APyFloat>(
            number_seq, "APyFixedArray.from_float"
        ),
        int_bits,
        frac_bits,
        bits
    );

    // Extract all Python doubles and integers
    auto py_objs = python_iterable_walk<nb::float_, nb::int_, APyFixed, APyFloat>(
        number_seq, "APyFixedArray.from_float"
    );

    // Function used to set from a floating-point
    unsigned float_shift {};
    std::function<void(APyFixedArray&, std::size_t, double, unsigned)> from_fp;
    if (result._itemsize == 1) {
        float_shift = (APY_LIMB_SIZE_BITS - result.bits()) & (APY_LIMB_SIZE_BITS - 1);
        from_fp = [](APyFixedArray& res, std::size_t i, double val, unsigned shift) {
            res._data[i]
                = fixed_point_from_double_single_limb(val, res.frac_bits(), shift);
        };
    } else { /* result._itemsize > 1 */
        APY_ASSERT(result._itemsize > 1);
        from_fp = [](APyFixedArray& res, std::size_t i, double val, unsigned) {
            fixed_point_from_double(
                val,
                std::begin(res._data) + (i + 0) * res._itemsize,
                std::begin(res._data) + (i + 1) * res._itemsize,
                res._bits,
                res._int_bits
            );
        };
    }

    // Function used to set from a fixed-point
    auto from_fx = [](APyFixedArray& res, std::size_t i, const APyFixed& fx) {
        fixed_point_cast(
            std::begin(fx._data),
            std::end(fx._data),
            std::begin(res._data) + (i + 0) * res._itemsize,
            std::begin(res._data) + (i + 1) * res._itemsize,
            fx._bits,
            fx._int_bits,
            res._bits,
            res._int_bits,
            QuantizationMode::RND_INF,
            OverflowMode::WRAP
        );
    };

    // Iterate over objects and set in fixed-point array
    for (std::size_t i = 0; i < result._nitems; i++) {
        if (nb::isinstance<nb::float_>(py_objs[i])) {
            // Python double object
            double value = static_cast<double>(nb::cast<nb::float_>(py_objs[i]));
            from_fp(result, i, value, float_shift);
        } else if (nb::isinstance<nb::int_>(py_objs[i])) {
            // Python integer object
            fixed_point_from_py_integer(
                nb::cast<nb::int_>(py_objs[i]),
                std::begin(result._data) + (i + 0) * result._itemsize,
                std::begin(result._data) + (i + 1) * result._itemsize,
                result._bits,
                result._int_bits
            );
        } else if (nb::isinstance<APyFixed>(py_objs[i])) {
            const APyFixed& fx = nb::cast<const APyFixed&>(py_objs[i]);
            from_fx(result, i, fx);
        } else if (nb::isinstance<APyFloat>(py_objs[i])) {
            const APyFixed& fx = nb::cast<const APyFloat&>(py_objs[i]).to_fixed();
            from_fx(result, i, fx);
        }
    }

    return result;
}

APyFixedArray APyFixedArray::from_array(
    const nb::ndarray<nb::c_contig>& ndarray,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    std::size_t ndim = ndarray.ndim();
    if (ndim == 0) {
        throw nb::value_error(
            "APyFixedArray.from_array: zero-dimensional arrays not supported"
        );
    }
    std::vector<std::size_t> shape(ndim, 0);
    for (std::size_t i = 0; i < ndim; i++) {
        shape[i] = ndarray.shape(i);
    }

    APyFixedArray result(shape, int_bits, frac_bits, bits);
    result._set_values_from_ndarray(ndarray);
    return result;
}

/* ****************************************************************************** *
 *                    Static methods for creating arrays                          *
 * ****************************************************************************** */

APyFixedArray APyFixedArray::zeros(
    const PyShapeParam_t& shape,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    std::vector<std::size_t> new_shape = cpp_shape_from_python_shape_like(shape);
    APyFixedArray result(new_shape, int_bits, frac_bits, bits);
    return result;
}

APyFixedArray APyFixedArray::ones(
    const PyShapeParam_t& shape,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    const int res_bits = bits_from_optional(bits, int_bits, frac_bits);
    const int res_int_bits = int_bits.has_value() ? *int_bits : *bits - *frac_bits;
    return full(shape, APyFixed::one(res_bits, res_int_bits));
}

APyFixedArray APyFixedArray::eye(
    const nb::int_& N,
    std::optional<nb::int_> M,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    const int res_bits = bits_from_optional(bits, int_bits, frac_bits);
    const int res_int_bits = int_bits.has_value() ? *int_bits : *bits - *frac_bits;

    // Use N for both dimensions if M is not provided
    PyShapeTuple_t shape = PyShapeTuple_t(nb::make_tuple(N, M.value_or(N)));
    return diagonal(shape, APyFixed::one(res_bits, res_int_bits));
}

APyFixedArray APyFixedArray::identity(
    const nb::int_& N,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    return eye(N, std::nullopt, int_bits, frac_bits, bits);
}

APyFixedArray APyFixedArray::arange(
    const nb::object& start,
    const nb::object& stop,
    const nb::object& step,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    const int res_bits = bits_from_optional(bits, int_bits, frac_bits);
    const int res_int_bits = int_bits.has_value() ? *int_bits : res_bits - *frac_bits;

    const std::vector<APyFixed> apy_vals = ::arange(start, stop, step);
    APyFixedArray result({ apy_vals.size() }, res_bits, res_int_bits);

    for (std::size_t i = 0; i < apy_vals.size(); i++) {
        fixed_point_cast(
            std::begin(apy_vals[i]._data),
            std::end(apy_vals[i]._data),
            std::begin(result._data) + i * result._itemsize,       // output start
            std::begin(result._data) + (i + 1) * result._itemsize, // output sentinel
            apy_vals[i]._bits,
            apy_vals[i]._int_bits,
            res_bits,
            res_int_bits,
            QuantizationMode::RND_INF,
            OverflowMode::WRAP
        );
    }

    return result;
}

APyFixedArray APyFixedArray::fullrange(
    const nb::object& start,
    const nb::object& stop,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    const int res_bits = bits_from_optional(bits, int_bits, frac_bits);
    const int res_int_bits = int_bits.has_value() ? *int_bits : res_bits - *frac_bits;

    const APyFixed apy_start = APyFixed::from_number(start, int_bits, frac_bits, bits);
    const APyFixed apy_stop = APyFixed::from_number(stop, int_bits, frac_bits, bits);

    std::vector<APyFixed> apy_vals;

    APyFixed curr_val = apy_start;
    while (curr_val < apy_stop) {
        apy_vals.push_back(curr_val);
        curr_val.increment_lsb();
    }

    APyFixedArray result({ apy_vals.size() }, res_bits, res_int_bits);

    for (std::size_t i = 0; i < apy_vals.size(); i++) {
        std::copy_n(
            std::begin(apy_vals[i]._data),
            result._itemsize,
            std::begin(result._data) + i * result._itemsize
        );
    }

    return result;
}

/* ********************************************************************************** *
 * *                            Private member functions                            * *
 * ********************************************************************************** */

APyFixed APyFixedArray::_checked_inner_product(
    const APyFixedArray& rhs,                     // rhs
    std::optional<APyFixedAccumulatorOption> mode // optional accumulation mode
) const
{
    int pad_bits = _shape[0] ? bit_width(_shape[0] - 1) : 0;
    int res_bits = bits() + rhs.bits() + pad_bits;
    int res_int_bits = int_bits() + rhs.int_bits() + pad_bits;
    if (mode.has_value()) {
        res_bits = mode->bits;
        res_int_bits = mode->int_bits;
    }

    APyFixedArray res_arr({ 1 }, res_bits, res_int_bits);

    auto inner_product
        = FixedPointInnerProduct(spec(), rhs.spec(), res_arr.spec(), mode);

    inner_product(
        std::begin(_data),         // src1
        std::begin(rhs._data),     // src2
        std::begin(res_arr._data), // dst
        _nitems
    );

    APyFixed res(res_bits, res_int_bits);
    for (std::size_t i = 0; i < res_arr._data.size(); i++) {
        res._data[i] = res_arr._data[i];
    }
    return res;
}

APyFixedArray APyFixedArray::_checked_2d_matmul(
    const APyFixedArray& rhs, std::optional<APyFixedAccumulatorOption> mode
) const
{
    // Dimensions used in repeated inner products: A @ b, A: [M x N], b: [N x 1]
    const std::size_t M = (_ndim > 1) ? _shape[0] : 1;
    const std::size_t N = (_ndim > 1) ? _shape[1] : _shape[0];
    const std::size_t res_cols = rhs._ndim > 1 ? rhs._shape[1] : 1;

    // Resulting shape
    const std::vector<std::size_t> res_shape = (_ndim > 1 && rhs._ndim > 1)
        ? std::vector<std::size_t> { _shape[0], rhs._shape[1] }               // 2-D
        : std::vector<std::size_t> { _ndim > 1 ? _shape[0] : rhs._shape[1] }; // 1-D

    // Resulting number of bits. `pad_bits` is the extra bits required for accumulating
    // every product in the inner products.
    std::size_t pad_bits = N ? bit_width(N - 1) : 0;
    std::size_t res_bits = bits() + rhs.bits() + pad_bits;
    std::size_t res_int_bits = int_bits() + rhs.int_bits() + pad_bits;
    if (mode.has_value()) {
        res_bits = mode->bits;
        res_int_bits = mode->int_bits;
    }

    // Determine if threadpool should be used or not.
    const bool use_threadpool = is_mac_with_threadpool_justified(M * N * res_cols);
    const std::size_t n_threads = use_threadpool ? thread_pool.get_thread_count() : 1;

    // Resulting tensor
    APyFixedArray res(res_shape, res_bits, res_int_bits);

    // Specialized inner product functor
    FixedPointInnerProduct inner_product(spec(), rhs.spec(), res.spec(), mode);
    FixedPointInnerProduct* inner_product_ptr = &inner_product;

    // RHS column cache
    const std::size_t limbs_per_col = rhs._shape[0] * bits_to_limbs(rhs._bits);
    std::vector<apy_limb_t> cache_col(n_threads * limbs_per_col);

    // The matmul task
    auto matmul_task = [&](std::size_t x) {
        const std::size_t thread_i = ThisThread::get_index().value_or(0);
        const auto current_col = std::begin(cache_col) + thread_i * limbs_per_col;
        auto&& inner_product = inner_product_ptr[thread_i];

        // Copy column from `rhs` and use as the current working column. As reading
        // columns from `rhs` is cache-inefficient, we like to do this only once for
        // each element in the resulting matrix.
        for (std::size_t row = 0; row < rhs._shape[0]; row++) {
            std::copy_n(
                rhs._data.begin() + (x + row * res_cols) * rhs._itemsize,
                rhs._itemsize,
                current_col + row * rhs._itemsize
            );
        }

        // dst = A x b
        inner_product(
            std::begin(_data),                         // src1, A: [M x N]
            current_col,                               // src2, b: [N x 1]
            std::begin(res._data) + res._itemsize * x, // dst
            N,                                         // N
            M,                                         // M
            res_cols                                   // DST_STEP
        );
    };

    if (n_threads > 1) {
        std::vector<FixedPointInnerProduct> cache_inner_prod(n_threads, inner_product);
        inner_product_ptr = cache_inner_prod.data();
        thread_pool.detach_loop(0, res_cols, matmul_task);
        thread_pool.wait();
    } else {
        for (std::size_t i = 0; i < res_cols; i++) {
            matmul_task(i);
        }
    }

    return res;
}

void APyFixedArray::_set_bits_from_ndarray(const nb::ndarray<nb::c_contig>& ndarray)
{
#define CHECK_AND_SET_BITS_FROM_NPTYPE(__TYPE__)                                       \
    do {                                                                               \
        if (ndarray.dtype() == nb::dtype<__TYPE__>()) {                                \
            auto ndarray_view = ndarray.view<__TYPE__, nb::ndim<1>>();                 \
            for (std::size_t i = 0; i < ndarray.size(); i++) {                         \
                apy_limb_t data;                                                       \
                if constexpr (std::is_signed<__TYPE__>::value) {                       \
                    data = static_cast<apy_limb_signed_t>(ndarray_view.data()[i]);     \
                } else {                                                               \
                    data = static_cast<apy_limb_t>(ndarray_view.data()[i]);            \
                }                                                                      \
                _data[i * _itemsize] = data;                                           \
                if (_itemsize >= 2) {                                                  \
                    std::fill_n(                                                       \
                        _data.begin() + i * _itemsize + 1,                             \
                        _itemsize - 1,                                                 \
                        apy_limb_signed_t(data) < 0 ? -1 : 0                           \
                    );                                                                 \
                }                                                                      \
            }                                                                          \
            return; /* Conversion completed, exit `_set_bits_from_ndarray()` */        \
        }                                                                              \
    } while (0)

    // Each `CHECK_AND_SET_BITS_FROM_NPTYPE` checks the dtype of `ndarray` and
    // converts all the data if it matches. If successful,
    // `CHECK_AND_SET_BITS_FROM_NPTYPES` returns. Otherwise, the next attempted
    // conversion will take place
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::int64_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::int32_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::int16_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::int8_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::uint64_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::uint32_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::uint16_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::uint8_t);

#undef CHECK_AND_SET_BITS_FROM_NPTYPE

    // None of the `CHECK_AND_SET_BITS_FROM_NPTYPE` succeeded. Unsupported type,
    // throw an error. If possible, it would be nice to show a string representation
    // of the `dtype`. Seems hard to achieve with nanobind, but please fix this if
    // you find out how this can be achieved.
    throw nb::type_error(
        "APyFixedArray.__init__: unsupported `dtype`, expecting integer"
    );
}

void APyFixedArray::_set_values_from_ndarray(const nb::ndarray<nb::c_contig>& ndarray)
{
#define CHECK_AND_SET_VALUES_FROM_FLOAT_NPTYPE(__TYPE__)                               \
    do {                                                                               \
        if (ndarray.dtype() == nb::dtype<__TYPE__>()) {                                \
            auto view = ndarray.view<__TYPE__, nb::ndim<1>>();                         \
            if (_itemsize == 1) {                                                      \
                unsigned limb_shift_val                                                \
                    = (APY_LIMB_SIZE_BITS - bits()) & (APY_LIMB_SIZE_BITS - 1);        \
                int _frac_bits = frac_bits();                                          \
                for (std::size_t i = 0; i < ndarray.size(); i++) {                     \
                    _data[i] = fixed_point_from_double_single_limb(                    \
                        view.data()[i], _frac_bits, limb_shift_val                     \
                    );                                                                 \
                }                                                                      \
            } else { /* _itemsize > 1 */                                               \
                for (std::size_t i = 0; i < ndarray.size(); i++) {                     \
                    fixed_point_from_double(                                           \
                        static_cast<double>(view.data()[i]),                           \
                        std::begin(_data) + (i + 0) * _itemsize,                       \
                        std::begin(_data) + (i + 1) * _itemsize,                       \
                        _bits,                                                         \
                        _int_bits                                                      \
                    );                                                                 \
                }                                                                      \
            }                                                                          \
            return; /* Conversion completed, exit `_set_values_from_ndarray()` */      \
        }                                                                              \
    } while (0)

#define CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(__TYPE__)                                 \
    do {                                                                               \
        if (ndarray.dtype() == nb::dtype<__TYPE__>()) {                                \
            auto ndarray_view = ndarray.view<__TYPE__, nb::ndim<1>>();                 \
            for (std::size_t i = 0; i < ndarray.size(); i++) {                         \
                fixed_point_from_integer(                                              \
                    static_cast<__TYPE__>(ndarray_view.data()[i]),                     \
                    std::begin(_data) + (i + 0) * _itemsize,                           \
                    std::begin(_data) + (i + 1) * _itemsize,                           \
                    _bits,                                                             \
                    _int_bits                                                          \
                );                                                                     \
            }                                                                          \
            return; /* Conversion completed, exit `_set_values_from_ndarray()` */      \
        }                                                                              \
    } while (0)

    // Each `CHECK_AND_SET_VALUES_FROM_NPTYPE` checks the dtype of `ndarray` and
    // converts all the data if it matches. If successful, the macro returns. Otherwise,
    // the next attempted conversion will take place.
    CHECK_AND_SET_VALUES_FROM_FLOAT_NPTYPE(double);
    CHECK_AND_SET_VALUES_FROM_FLOAT_NPTYPE(float);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::int64_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::int32_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::int16_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::int8_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::uint64_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::uint32_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::uint16_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::uint8_t);

#undef CHECK_AND_SET_VALUES_FROM_FLOAT_NPTYPE
#undef CHECK_AND_SET_VALUES_FROM_INT_NPTYPE

    // None of the `CHECK_AND_SET_VALUES_FROM_*_NPTYPE` succeeded. Unsupported type,
    // throw an error. If possible, it would be nice to show a string representation of
    // the `dtype`. Seems hard to achieve with nanobind, but please fix this if you
    // find out how this can be achieved.
    throw nb::type_error(
        "APyFixedArray.from_array: unsupported `dtype`, expecting float or integer"
    );
}

APyFixedArray APyFixedArray::same_zeros() const
{
    return APyFixedArray(_shape, _bits, _int_bits);
}
