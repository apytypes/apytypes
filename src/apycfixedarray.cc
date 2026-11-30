// Python details. These should be included before standard header files:
// https://docs.python.org/3/c-api/intro.html#include-files
#include <Python.h> // PYLONG_BITS_IN_DIGIT, PyLongObject

#include "apybuffer.h"
#include "apycfixed.h"
#include "apycfixed_util.h"
#include "apycfixedarray.h"
#include "apyfixed_util.h"
#include "apyfixedarray.h"
#include "apytypes_common.h"
#include "apytypes_fwd.h"
#include "apytypes_intrinsics.h"
#include "apytypes_mp.h"
#include "apytypes_simd.h"
#include "apytypes_util.h"
#include "array_utils.h"
#include "python_util.h"
#include "simd_hints.h"

// Python object access through Nanobind
#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/complex.h>
#include <nanobind/stl/variant.h> // std::variant (with nanobind support)
namespace nb = nanobind;

// Standard header includes
#include <algorithm>   // std::copy, std::max, std::transform, etc...
#include <cstddef>     // std::size_t
#include <cstdint>     // std::int16, std::int32, std::int64, etc...
#include <optional>    // std::optional
#include <set>         // std::set
#include <stdexcept>   // std::length_error
#include <string>      // std::string
#include <type_traits> // std::remove_cv_t
#include <variant>     // std::variant
#include <vector>      // std::vector, std::swap

#include <fmt/format.h>

/* ********************************************************************************** *
 * *                            Python constructors                                 * *
 * ********************************************************************************** */

APyCFixedArray::APyCFixedArray(
    const nb::typed<nb::iterable, nb::any>& seq,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
    : APyCFixedArray(
          python_iterable_extract_shape</* IS_COMPLEX_COLLAPSE = */ true>(
              seq, "APyCFixedArray.__init__"
          ),
          int_bits,
          frac_bits,
          bits
      )
{
    // Specialized initialization for NDArray
    if (nb::isinstance<nb::ndarray<>>(seq)) {
        auto ndarray = nb::cast<nb::ndarray<nb::c_contig>>(seq);
        _set_bits_from_ndarray(ndarray);
        return; // initialization completed
    }

    // 1D vector of Python int objects (`nb::int_` objects)
    auto python_objs = python_iterable_walk<nb::int_>(seq, "APyCFixedArray.__init__");

    // If the walked sequence of Python integers is
    APY_ASSERT(python_objs.size() == _nitems || python_objs.size() == 2 * _nitems);
    bool is_inner_dim_complex = (python_objs.size() == 2 * _nitems);

    if (is_inner_dim_complex) {
        for (std::size_t i = 0; i < 2 * _nitems; i++) {
            nb::int_ python_int = nb::cast<nb::int_>(python_objs[i]);
            auto limb_vec = python_long_to_limb_vec(python_int, _itemsize / 2);
            _overflow_twos_complement(
                std::begin(limb_vec), std::end(limb_vec), _bits, _int_bits
            );
            std::copy_n(
                std::begin(limb_vec), _itemsize / 2, real_begin() + i * _itemsize / 2
            );
        }
    } else {
        for (std::size_t i = 0; i < _nitems; i++) {
            nb::int_ python_int = nb::cast<nb::int_>(python_objs[i]);
            auto limb_vec = python_long_to_limb_vec(python_int, _itemsize / 2);
            _overflow_twos_complement(
                std::begin(limb_vec), std::end(limb_vec), _bits, _int_bits
            );
            std::copy_n(
                std::begin(limb_vec), _itemsize / 2, real_begin() + i * _itemsize
            );
        }
    }
}

/* ********************************************************************************** *
 * *                       More C++ accessible constructors                         * *
 * ********************************************************************************** */

APyCFixedArray::APyCFixedArray(
    const std::vector<std::size_t>& shape, int bits, int int_bits
)
    : APyArray(shape, 2 * bits_to_limbs(bits))
    , _bits { bits }
    , _int_bits { int_bits }
{
}

APyCFixedArray::APyCFixedArray(
    const std::vector<std::size_t>& shape, int bits, int int_bits, vector_type&& v
)
    : APyArray(shape, 2 * bits_to_limbs(bits), std::move(v))
    , _bits { bits }
    , _int_bits { int_bits }
{
}

APyCFixedArray::APyCFixedArray(
    const std::vector<std::size_t>& shape,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
    : APyArray(shape, 2 * bits_to_limbs(bits_from_optional(bits, int_bits, frac_bits)))
    , _bits { bits.has_value() ? *bits : *int_bits + *frac_bits }
    , _int_bits { int_bits.has_value() ? *int_bits : *bits - *frac_bits }
{
}

//! Constructor: construct from APyFixedArray
APyCFixedArray::APyCFixedArray(const APyFixedArray& rhs)
    : APyArray(rhs._shape, 2 * rhs._itemsize)
    , _bits { rhs.bits() }
    , _int_bits { rhs.int_bits() }
{
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < _nitems; i++) {
        std::copy_n(
            std::begin(rhs._data) + i * rhs._itemsize,
            rhs._itemsize,
            real_begin() + i * _itemsize
        );
    }
}

/* ********************************************************************************** *
 * *                          Arithmetic member functions                           * *
 * ********************************************************************************** */

template <class ripple_carry_op, class simd_op, class simd_shift_op>
inline APyCFixedArray
APyCFixedArray::_apycfixedarray_base_add_sub(const APyCFixedArray& rhs) const
{
    // Increase word length of result by one
    const int res_int_bits = std::max(rhs.int_bits(), int_bits()) + 1;
    const int res_frac_bits = std::max(rhs.frac_bits(), frac_bits());
    const int res_bits = res_int_bits + res_frac_bits;

    // Resulting vector
    APyCFixedArray result(_shape, res_bits, res_int_bits);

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
                std::begin(_data),          // src
                std::begin(result._data),   // dst
                _itemsize / 2,              // src_limbs
                result._itemsize / 2,       // dst_limbs
                2 * _nitems,                // n_items
                res_frac_bits - frac_bits() // left_shift_amount
            );
            src1_ptr = result._data.data();
            src2_ptr = rhs._data.data();
        } else {
            // Left-hand side has more fractional bits. Upsize `rhs`
            _cast_no_quantize_no_overflow(
                std::begin(rhs._data),          // src
                std::begin(result._data),       // dst
                rhs._itemsize / 2,              // src_limbs
                result._itemsize / 2,           // dst_limbs
                2 * rhs._nitems,                // n_items
                res_frac_bits - rhs.frac_bits() // left_shift_amount
            );
            src1_ptr = _data.data();
            src2_ptr = result._data.data();
        }
        for (std::size_t i = 0; i < result._data.size(); i += result._itemsize / 2) {
            ripple_carry_op {}(
                result._data.data() + i, // dst
                src1_ptr + i,            // src1
                src2_ptr + i,            // src2
                result._itemsize / 2     // limb vector length
            );
        }
        return result; // early exit
    }

    // Most general case: Works in any situation, but is slowest
    APyCFixedArray imm(_shape, res_bits, res_int_bits);
    _cast_no_quantize_no_overflow(
        std::begin(_data),          // src
        std::begin(result._data),   // dst
        _itemsize / 2,              // src_limbs
        result._itemsize / 2,       // dst_limbs
        2 * _nitems,                // n_items
        res_frac_bits - frac_bits() // left_shift_amount
    );
    _cast_no_quantize_no_overflow(
        std::begin(rhs._data),          // src
        std::begin(imm._data),          // dst
        rhs._itemsize / 2,              // src_limbs
        imm._itemsize / 2,              // dst_limbs
        2 * rhs._nitems,                // n_items
        res_frac_bits - rhs.frac_bits() // left_shift_amount
    );

    // Perform ripple-carry operation for each element
    for (std::size_t i = 0; i < result._data.size(); i += result._itemsize / 2) {
        ripple_carry_op {}(
            result._data.data() + i, // dst
            result._data.data() + i, // src1
            imm._data.data() + i,    // src2
            result._itemsize / 2     // limb vector length
        );
    }
    return result;
}

template <class ripple_carry_op, class simd_op, class simd_shift_op>
inline APyCFixedArray
APyCFixedArray::_apycfixed_base_add_sub(const APyCFixed& rhs) const
{
    // Increase word length of result by one
    const int res_int_bits = std::max(rhs.int_bits(), int_bits()) + 1;
    const int res_frac_bits = std::max(rhs.frac_bits(), frac_bits());
    const int res_bits = res_int_bits + res_frac_bits;

    // Resulting vector
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // Special case #1: Operands and result fit in single limb
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        if (frac_bits() == rhs.frac_bits()) {
            // Operands have equally many fractional bits.
            simd_op()(
                _data.begin(),
                rhs._data[0],
                rhs._data[1],
                result._data.begin(),
                _nitems * 2
            );
        } else {
            auto rhs_shift_amount = unsigned(res_frac_bits - rhs.frac_bits());
            auto lhs_shift_amount = unsigned(res_frac_bits - frac_bits());
            simd_shift_op()(
                _data.begin(),
                rhs._data[0],
                rhs._data[1],
                result._data.begin(),
                lhs_shift_amount,
                rhs_shift_amount,
                _nitems * 2
            );
        }
        return result; // early exit
    }

    // Most general case: works in any situation
    APyCFixed imm(res_bits, res_int_bits);
    unsigned rhs_shift_amount = unsigned(res_frac_bits - rhs.frac_bits());
    unsigned lhs_shift_amount = unsigned(res_frac_bits - frac_bits());
    _cast_no_quantize_no_overflow(
        std::begin(_data),        // src
        std::begin(result._data), // dst
        _itemsize / 2,            // src_limbs
        result._itemsize / 2,     // dst_limbs
        2 * _nitems,              // n_items
        lhs_shift_amount          // left_shift_amount
    );
    _cast_no_quantize_no_overflow(
        rhs.real_cbegin(), // src_begin
        rhs.real_cend(),   // src_end
        imm.real_begin(),  // dst_begin
        imm.real_end(),    // dst_end
        rhs_shift_amount   // left_shift_amount
    );
    _cast_no_quantize_no_overflow(
        rhs.imag_cbegin(), // src_begin
        rhs.imag_cend(),   // src_end
        imm.imag_begin(),  // dst_begin
        imm.imag_end(),    // dst_end
        rhs_shift_amount   // left_shift_amount
    );
    for (std::size_t i = 0; i < result._data.size(); i += result._itemsize) {
        // Perform ripple-carry operation
        ripple_carry_op {}(          // real part
            result._data.data() + i, // dst
            result._data.data() + i, // src1
            imm._data.data(),        // src2
            result._itemsize / 2     // limb vector length
        );
        ripple_carry_op {}(                                 // imaginary part
            result._data.data() + i + result._itemsize / 2, // dst
            result._data.data() + i + result._itemsize / 2, // src1
            imm._data.data() + 0 + result._itemsize / 2,    // src2
            result._itemsize / 2                            // limb vector length
        );
    }

    return result;
}

APyCFixedArray APyCFixedArray::operator+(const APyCFixedArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::plus<>>(rhs, "__add__");
    }

    return _apycfixedarray_base_add_sub<
        apy_add_n_functor<>,
        simd::add_functor<>,
        simd::shift_add_functor<>>(rhs);
}

APyCFixedArray APyCFixedArray::operator+(const APyCFixed& rhs) const
{
    return _apycfixed_base_add_sub<
        apy_add_n_functor<>,
        simd::add_const_even_odd_functor<>,
        simd::shift_add_const_even_odd_functor<>>(rhs);
}

APyCFixedArray APyCFixedArray::operator-(const APyCFixedArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::minus<>>(rhs, "__sub__");
    }

    return _apycfixedarray_base_add_sub<
        apy_sub_n_functor<>,
        simd::sub_functor<>,
        simd::shift_sub_functor<>>(rhs);
}

APyCFixedArray APyCFixedArray::operator-(const APyCFixed& rhs) const
{
    return _apycfixed_base_add_sub<
        apy_sub_n_functor<>,
        simd::sub_const_even_odd_functor<>,
        simd::shift_sub_const_even_odd_functor<>>(rhs);
}

APyCFixedArray APyCFixedArray::rsub(const APyCFixed& lhs) const
{
    // Increase word length of result by one
    const int res_int_bits = std::max(lhs.int_bits(), int_bits()) + 1;
    const int res_frac_bits = std::max(lhs.frac_bits(), frac_bits());
    const int res_bits = res_int_bits + res_frac_bits;

    // Resulting vector
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // Special case #1: Operands and result fit in single limb
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        if (frac_bits() == lhs.frac_bits()) {
            simd::vector_rsub_const_even_odd(
                _data.begin(),
                lhs._data[0],
                lhs._data[1],
                result._data.begin(),
                _nitems * 2
            );
        } else {
            auto rhs_shift_amount = unsigned(res_frac_bits - frac_bits());
            auto lhs_shift_amount = unsigned(res_frac_bits - lhs.frac_bits());
            if (rhs_shift_amount) {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < _nitems * 2; i += 2) {
                    result._data[i + 0]
                        = lhs._data[0] - (_data[i + 0] << rhs_shift_amount);
                    result._data[i + 1]
                        = lhs._data[1] - (_data[i + 1] << rhs_shift_amount);
                }
            } else {
                auto lhs_real = lhs._data[0] << lhs_shift_amount;
                auto lhs_imag = lhs._data[1] << lhs_shift_amount;
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < _nitems * 2; i += 2) {
                    result._data[i + 0] = lhs_real - _data[i + 0];
                    result._data[i + 1] = lhs_imag - _data[i + 1];
                }
            }
        }
        return result; // early exit
    }

    // Most general case: works in any situation
    APyCFixed imm(res_bits, res_int_bits);
    auto rhs_shift_amount = unsigned(res_frac_bits - frac_bits());
    auto lhs_shift_amount = unsigned(res_frac_bits - lhs.frac_bits());
    _cast_no_quantize_no_overflow(
        std::begin(_data),        // src
        std::begin(result._data), // dst
        _itemsize / 2,            // src_limbs
        result._itemsize / 2,     // dst_limbs
        2 * _nitems,              // n_items
        rhs_shift_amount          // left_shift_amount
    );
    _cast_no_quantize_no_overflow(
        lhs.real_cbegin(), // src_begin
        lhs.real_cend(),   // src_end
        imm.real_begin(),  // dst_begin
        imm.real_end(),    // dst_end
        lhs_shift_amount   // left_shift_amount
    );
    _cast_no_quantize_no_overflow(
        lhs.imag_cbegin(), // src_begin
        lhs.imag_cend(),   // src_end
        imm.imag_begin(),  // dst_begin
        imm.imag_end(),    // dst_end
        lhs_shift_amount   // left_shift_amount
    );
    auto result_it = result._data.begin();
    for (; result_it != result._data.end(); result_it += result._itemsize) {
        // Perform ripple-carry operation
        apy_inplace_reversed_subtraction_same_length( // real part
            result_it,                                // dst_begin
            result_it + result._itemsize / 2,         // dst_end
            imm.real_begin()                          // src_begin
        );
        apy_inplace_reversed_subtraction_same_length( // imaginary part
            result_it + result._itemsize / 2,         // dst_begin
            result_it + result._itemsize,             // dst_end
            imm.imag_begin()                          // src_begin
        );
    }

    return result;
}

APyCFixedArray APyCFixedArray::operator*(const APyCFixedArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::multiplies<>>(rhs, "__mul__");
    }

    const int res_int_bits = 1 + int_bits() + rhs.int_bits();
    const int res_frac_bits = frac_bits() + rhs.frac_bits();
    const int res_bits = res_int_bits + res_frac_bits;

    // Resulting `APyCFixedArray` fixed-point tensor
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // Single limb specialization
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_mul_complex(
            std::begin(_data),        // src1
            std::begin(rhs._data),    // src2
            std::begin(result._data), // dst
            result._data.size()       // elements
        );
        return result; // early exit
    }

    // Double limb result specialization
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            if (unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    complex_multiplication_1_1_2(
                        result._data.data() + 2 * i,
                        _data.data() + i,
                        rhs._data.data() + i
                    );
                }
            } else {
                // Right-hand side does not fit in single limb, but left-hand side does.
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    complex_multiplication_1_2_2(
                        result._data.data() + 2 * i,
                        _data.data() + i,
                        rhs._data.data() + 2 * i
                    );
                }
            }
        } else {
            APY_ASSERT(unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS);
            // Left-hand side does not fit in single limb, but right-hand side does.
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                complex_multiplication_1_2_2(
                    result._data.data() + 2 * i,
                    rhs._data.data() + i,
                    _data.data() + 2 * i
                );
            }
        }
        return result; // early exit
    }

    // Scratch data:
    // * op1_abs:       2 * src1_limbs
    // * op2_abs:       2 * src2_limbs
    // * prod_imm:      2 + 2 * src1_limbs + 2 * src2_limbs
    std::size_t src1_limbs = _itemsize / 2;
    std::size_t src2_limbs = rhs._itemsize / 2;
    std::size_t scratch_size = 2 + 4 * src1_limbs + 4 * src2_limbs;
    ScratchVector<apy_limb_t, 64> scratch(scratch_size);
    auto op1_abs_begin = std::begin(scratch);
    auto op2_abs_begin = op1_abs_begin + 2 * src1_limbs;
    auto prod_imm_begin = op2_abs_begin + 2 * src2_limbs;
    auto a_abs = op1_abs_begin;
    auto b_abs = a_abs + src1_limbs;
    auto c_abs = op2_abs_begin;
    auto d_abs = c_abs + src2_limbs;
    auto prod_imm_0 = prod_imm_begin;
    auto prod_imm_1 = prod_imm_0 + src1_limbs + src2_limbs + 1;

    auto src1_it = std::begin(_data);
    auto src2_it = std::begin(rhs._data);
    auto dst = std::begin(result._data);
    if (src1_limbs >= src2_limbs) {
        for (std::size_t i = 0; i < result._nitems; i++) {
            complex_fixed_point_product<true>(
                src1_it + i * _itemsize,
                src2_it + i * rhs._itemsize,
                dst + i * result._itemsize,
                src1_limbs,
                src2_limbs,
                result._itemsize / 2,
                a_abs,
                b_abs,
                c_abs,
                d_abs,
                prod_imm_0,
                prod_imm_1
            );
        }
    } else {
        for (std::size_t i = 0; i < result._nitems; i++) {
            complex_fixed_point_product<false>(
                src1_it + i * _itemsize,
                src2_it + i * rhs._itemsize,
                dst + i * result._itemsize,
                src1_limbs,
                src2_limbs,
                result._itemsize / 2,
                a_abs,
                b_abs,
                c_abs,
                d_abs,
                prod_imm_0,
                prod_imm_1
            );
        }
    }
    return result;
}

APyCFixedArray APyCFixedArray::operator*(const APyFixedArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::multiplies<>>(rhs, "__mul__");
    }

    const int res_int_bits = int_bits() + rhs.int_bits();
    const int res_frac_bits = frac_bits() + rhs.frac_bits();
    const int res_bits = res_int_bits + res_frac_bits;

    // Resulting `APyCFixedArray` fixed-point tensor
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // Single limb specialization
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_mul_complex_real(
            std::begin(_data),        // complex source
            std::begin(rhs._data),    // real source
            std::begin(result._data), // destination
            result._data.size()       // interleaved elements
        );
        return result; // early exit
    }

    // Double limb result specialization
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS
            && unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                complex_real_multiplication_1_1_2(
                    &result._data[2 * i], &_data[i], &rhs._data[i / 2]
                );
            }
            return result; // early exit
        } else if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            // Left-hand side fits in one limb, right-hand side uses two limbs.
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < result._nitems; i++) {
                complex_real_multiplication_1_2_2(
                    &result._data[i * result._itemsize],
                    &_data[i * _itemsize],
                    &rhs._data[i * rhs._itemsize]
                );
            }
            return result; // early exit
        } else {
            // Left-hand side uses two limbs, right-hand side fits in one limb.
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < result._nitems; i++) {
                complex_real_multiplication_2_1_2(
                    &result._data[i * result._itemsize],
                    &_data[i * _itemsize],
                    &rhs._data[i * rhs._itemsize]
                );
            }
            return result; // early exit
        }
    }

    // Scratch data:
    // * op1_abs:       src1_limbs
    // * op2_abs:       src2_limbs
    // * prod_imm:      2 + 2 * src1_limbs + 2 * src2_limbs
    std::size_t src1_limbs = _itemsize / 2;
    std::size_t src2_limbs = rhs._itemsize;
    std::size_t scratch_size = 2 + 3 * src1_limbs + 3 * src2_limbs;
    ScratchVector<apy_limb_t, 64> scratch(scratch_size);
    auto op1_abs_begin = std::begin(scratch);
    auto op2_abs_begin = op1_abs_begin + src1_limbs;
    auto prod_imm_begin = op2_abs_begin + src2_limbs;

    if (src1_limbs >= src2_limbs) {
        for (std::size_t i = 0; i < result._nitems; i++) {
            complex_real_fixed_point_product<true>(
                std::begin(_data) + i * _itemsize,               // src1
                std::begin(rhs._data) + i * rhs._itemsize,       // src2
                std::begin(result._data) + i * result._itemsize, // dst
                src1_limbs,                                      // src1_limbs
                src2_limbs,                                      // src2_limbs
                result._itemsize / 2,                            // dst_limbs
                op1_abs_begin,                                   // op1_abs
                op2_abs_begin,                                   // op2_abs
                prod_imm_begin                                   // prod_imm
            );
        }
    } else {
        for (std::size_t i = 0; i < result._nitems; i++) {
            complex_real_fixed_point_product<false>(
                std::begin(_data) + i * _itemsize,               // src1
                std::begin(rhs._data) + i * rhs._itemsize,       // src2
                std::begin(result._data) + i * result._itemsize, // dst
                src1_limbs,                                      // src1_limbs
                src2_limbs,                                      // src2_limbs
                result._itemsize / 2,                            // dst_limbs
                op1_abs_begin,                                   // op1_abs
                op2_abs_begin,                                   // op2_abs
                prod_imm_begin                                   // prod_imm
            );
        }
    }

    return result;
}

APyCFixedArray APyCFixedArray::operator*(const APyCFixed& rhs) const
{
    const int res_int_bits = 1 + int_bits() + rhs.int_bits();
    const int res_frac_bits = frac_bits() + rhs.frac_bits();
    const int res_bits = res_int_bits + res_frac_bits;

    // Resulting `APyCFixedArray` fixed-point tensor
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // Single limb specialization
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_mul_complex_const(
            std::begin(_data),        // src
            rhs._data[0],             // real constant
            rhs._data[1],             // imaginary constant
            std::begin(result._data), // dst
            result._data.size()       // elements
        );
        return result; // early exit
    }

    // Double limb result specialization
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            if (unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    complex_multiplication_1_1_2(
                        result._data.data() + 2 * i, _data.data() + i, rhs._data.data()
                    );
                }
            } else {
                // Right-hand side does not fit in single limb, but left-hand side does.
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    complex_multiplication_1_2_2(
                        result._data.data() + 2 * i, _data.data() + i, rhs._data.data()
                    );
                }
            }
        } else {
            APY_ASSERT(unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS);
            // Left-hand side does not fit in single limb, but right-hand side does.
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                complex_multiplication_1_2_2(
                    result._data.data() + 2 * i, rhs._data.data(), _data.data() + 2 * i
                );
            }
        }
        return result; // early exit
    }

    // Scratch data:
    // * op1_abs:       _itemsize
    // * op2_abs:       rhs._data.size()
    // * prod_imm:      2 + _itemsize + rhs._data.size()
    std::size_t scratch_size = 2 + 2 * _itemsize + 2 * rhs._data.size();
    ScratchVector<apy_limb_t, 64> scratch(scratch_size);
    auto op1_abs_begin = std::begin(scratch);
    auto op2_abs_begin = op1_abs_begin + _itemsize;
    auto prod_imm_begin = op2_abs_begin + rhs._data.size();

    const std::size_t src1_limbs = _itemsize / 2;
    const std::size_t src2_limbs = rhs._data.size() / 2;
    auto a_abs = op1_abs_begin;
    auto b_abs = a_abs + src1_limbs;
    auto c_abs = op2_abs_begin;
    auto d_abs = c_abs + src2_limbs;
    auto prod_imm_0 = prod_imm_begin;
    auto prod_imm_1 = prod_imm_0 + src1_limbs + src2_limbs + 1;
    auto multiply = [&](auto src1_ge_src2) {
        auto src1_it = std::begin(_data);
        auto src2_it = std::begin(rhs._data);
        auto dst = std::begin(result._data);
        for (std::size_t i = 0; i < result._nitems; i++) {
            complex_fixed_point_product<decltype(src1_ge_src2)::value>(
                src1_it + i * _itemsize,
                src2_it,
                dst + i * result._itemsize,
                src1_limbs,
                src2_limbs,
                result._itemsize / 2,
                a_abs,
                b_abs,
                c_abs,
                d_abs,
                prod_imm_0,
                prod_imm_1
            );
        }
    };
    if (src1_limbs >= src2_limbs) {
        multiply(std::true_type {});
    } else {
        multiply(std::false_type {});
    }

    return result;
}

APyCFixedArray APyCFixedArray::operator*(const APyFixed& rhs) const
{
    const int res_int_bits = int_bits() + rhs.int_bits();
    const int res_frac_bits = frac_bits() + rhs.frac_bits();
    const int res_bits = res_int_bits + res_frac_bits;

    // Resulting `APyCFixedArray` fixed-point tensor
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // Single limb specialization
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_mul_const(
            std::begin(_data),        // src1
            rhs._data[0],             // src2
            std::begin(result._data), // dst
            result._data.size()       // elements
        );
        return result; // early exit
    }

    // Double limb result specialization
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS
            && unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < result._nitems; i++) {
                complex_real_multiplication_1_1_2(
                    &result._data[i * result._itemsize],
                    &_data[i * _itemsize],
                    rhs._data.data()
                );
            }
            return result; // early exit
        } else if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < result._nitems; i++) {
                complex_real_multiplication_1_2_2(
                    &result._data[i * result._itemsize],
                    &_data[i * _itemsize],
                    rhs._data.data()
                );
            }
            return result; // early exit
        } else {
            APY_ASSERT(unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS);
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < result._nitems; i++) {
                complex_real_multiplication_2_1_2(
                    &result._data[i * result._itemsize],
                    &_data[i * _itemsize],
                    rhs._data.data()
                );
            }
            return result; // early exit
        }
    }

    // Scratch data:
    // * op1_abs:       src1_limbs
    // * op2_abs:       src2_limbs
    // * prod_imm:      2 + 2 * src1_limbs + 2 * src2_limbs
    std::size_t src1_limbs = _itemsize / 2;
    std::size_t src2_limbs = rhs._data.size();
    std::size_t scratch_size = 2 + 3 * src1_limbs + 3 * src2_limbs;
    ScratchVector<apy_limb_t, 64> scratch(scratch_size);
    auto op1_abs_begin = std::begin(scratch);
    auto op2_abs_begin = op1_abs_begin + src1_limbs;
    auto prod_imm_begin = op2_abs_begin + src2_limbs;

    if (src1_limbs >= src2_limbs) {
        for (std::size_t i = 0; i < result._nitems; i++) {
            complex_real_fixed_point_product<true>(
                std::begin(_data) + i * _itemsize,               // src1
                std::begin(rhs._data),                           // src2
                std::begin(result._data) + i * result._itemsize, // dst
                src1_limbs,                                      // src1_limbs
                src2_limbs,                                      // src2_limbs
                result._itemsize / 2,                            // dst_limbs
                op1_abs_begin,                                   // op1_abs
                op2_abs_begin,                                   // op2_abs
                prod_imm_begin                                   // prod_imm
            );
        }
    } else {
        for (std::size_t i = 0; i < result._nitems; i++) {
            complex_real_fixed_point_product<false>(
                std::begin(_data) + i * _itemsize,               // src1
                std::begin(rhs._data),                           // src2
                std::begin(result._data) + i * result._itemsize, // dst
                src1_limbs,                                      // src1_limbs
                src2_limbs,                                      // src2_limbs
                result._itemsize / 2,                            // dst_limbs
                op1_abs_begin,                                   // op1_abs
                op2_abs_begin,                                   // op2_abs
                prod_imm_begin                                   // prod_imm
            );
        }
    }

    return result;
}

APyCFixedArray APyCFixedArray::operator/(const APyFixedArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::divides<>>(rhs, "__truediv__");
    }

    const int res_int_bits = int_bits() + rhs.frac_bits() + 1;
    const int res_frac_bits = frac_bits() + rhs.int_bits();
    const int res_bits = res_int_bits + res_frac_bits;
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // SIMD check for zeros
    if (std::size_t(rhs.bits()) <= APY_LIMB_SIZE_BITS
        && simd::vector_any_zero(rhs._data.begin(), rhs._data.size())) {
        PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
        throw nb::python_error();
    }

    // Single limb specialization
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        const int rhs_bits = rhs.bits();
        VECTORIZE_LOOP
        for (std::size_t i = 0; i < result._nitems; i += 1) {
            apy_limb_signed_t den = rhs._data[i];
            // No need to check if den is zero as SIMD check above is done
            apy_limb_signed_t real
                = (apy_limb_signed_t(_data[2 * i + 0]) << rhs_bits) / den;
            apy_limb_signed_t imag
                = (apy_limb_signed_t(_data[2 * i + 1]) << rhs_bits) / den;
            result._data[2 * i + 0] = real;
            result._data[2 * i + 1] = imag;
        }
        return result; // early exit
    }

    // Result fits in two limbs.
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
                    __int128 numerator_real = (__int128)(apy_limb_signed_t)_data[2 * i];
                    __int128 numerator_imag
                        = (__int128)(apy_limb_signed_t)_data[2 * i + 1];
                    numerator_real <<= rhs.bits();
                    numerator_imag <<= rhs.bits();
                    auto tmp_res_real = numerator_real / denominator;
                    auto tmp_res_imag = numerator_imag / denominator;
                    result._data[4 * i + 0] = apy_limb_t(tmp_res_real);
                    result._data[4 * i + 1]
                        = apy_limb_t(tmp_res_real >> APY_LIMB_SIZE_BITS);
                    result._data[4 * i + 2] = apy_limb_t(tmp_res_imag);
                    result._data[4 * i + 3]
                        = apy_limb_t(tmp_res_imag >> APY_LIMB_SIZE_BITS);
                }
            } else {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < _nitems; i++) {
                    denominator = (__int128)(apy_limb_signed_t)rhs._data[i];
                    // No need to check if denominator is zero, as this is already
                    // checked by SIMD specialization above
                    __int128 numerator_real = (__int128)_data[4 * i];
                    numerator_real |= ((__int128)(apy_limb_signed_t)_data[4 * i + 1])
                        << APY_LIMB_SIZE_BITS;
                    __int128 numerator_imag = (__int128)_data[4 * i + 2];
                    numerator_imag |= ((__int128)(apy_limb_signed_t)_data[4 * i + 3])
                        << APY_LIMB_SIZE_BITS;
                    numerator_real <<= rhs.bits();
                    numerator_imag <<= rhs.bits();
                    auto tmp_res_real = numerator_real / denominator;
                    auto tmp_res_imag = numerator_imag / denominator;
                    result._data[4 * i + 0] = apy_limb_t(tmp_res_real);
                    result._data[4 * i + 1]
                        = apy_limb_t(tmp_res_real >> APY_LIMB_SIZE_BITS);
                    result._data[4 * i + 2] = apy_limb_t(tmp_res_imag);
                    result._data[4 * i + 3]
                        = apy_limb_t(tmp_res_imag >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            APY_ASSERT(unsigned(bits()) <= APY_LIMB_SIZE_BITS);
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
                __int128 numerator_real = (__int128)(apy_limb_signed_t)_data[2 * i];
                __int128 numerator_imag = (__int128)(apy_limb_signed_t)_data[2 * i + 1];
                numerator_real <<= rhs.bits();
                numerator_imag <<= rhs.bits();
                auto tmp_res_real = numerator_real / denominator;
                auto tmp_res_imag = numerator_imag / denominator;
                result._data[4 * i + 0] = apy_limb_t(tmp_res_real);
                result._data[4 * i + 1]
                    = apy_limb_t(tmp_res_real >> APY_LIMB_SIZE_BITS);
                result._data[4 * i + 2] = apy_limb_t(tmp_res_imag);
                result._data[4 * i + 3]
                    = apy_limb_t(tmp_res_imag >> APY_LIMB_SIZE_BITS);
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
                    std::int64_t numerator_real
                        = (std::int64_t)(apy_limb_signed_t)_data[2 * i];
                    std::int64_t numerator_imag
                        = (std::int64_t)(apy_limb_signed_t)_data[2 * i + 1];
                    numerator_real <<= rhs.bits();
                    numerator_imag <<= rhs.bits();
                    auto tmp_res_real = numerator_real / denominator;
                    auto tmp_res_imag = numerator_imag / denominator;
                    result._data[4 * i + 0] = apy_limb_t(tmp_res_real);
                    result._data[4 * i + 1]
                        = apy_limb_t(tmp_res_real >> APY_LIMB_SIZE_BITS);
                    result._data[4 * i + 2] = apy_limb_t(tmp_res_imag);
                    result._data[4 * i + 3]
                        = apy_limb_t(tmp_res_imag >> APY_LIMB_SIZE_BITS);
                }
            } else {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < _nitems; i++) {
                    denominator = (std::int64_t)(apy_limb_signed_t)rhs._data[i];
                    // No need to check if denominator is zero, as this is already
                    // checked by SIMD specialization above
                    std::int64_t numerator_real = (std::int64_t)_data[4 * i];
                    numerator_real
                        |= ((std::int64_t)(apy_limb_signed_t)_data[4 * i + 1])
                        << APY_LIMB_SIZE_BITS;
                    std::int64_t numerator_imag = (std::int64_t)_data[4 * i + 2];
                    numerator_imag
                        |= ((std::int64_t)(apy_limb_signed_t)_data[4 * i + 3])
                        << APY_LIMB_SIZE_BITS;
                    numerator_real <<= rhs.bits();
                    numerator_imag <<= rhs.bits();
                    auto tmp_res_real = numerator_real / denominator;
                    auto tmp_res_imag = numerator_imag / denominator;
                    result._data[4 * i + 0] = apy_limb_t(tmp_res_real);
                    result._data[4 * i + 1]
                        = apy_limb_t(tmp_res_real >> APY_LIMB_SIZE_BITS);
                    result._data[4 * i + 2] = apy_limb_t(tmp_res_imag);
                    result._data[4 * i + 3]
                        = apy_limb_t(tmp_res_imag >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            APY_ASSERT(unsigned(bits()) <= APY_LIMB_SIZE_BITS);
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
                std::int64_t numerator_real
                    = (std::int64_t)(apy_limb_signed_t)_data[2 * i];
                std::int64_t numerator_imag
                    = (std::int64_t)(apy_limb_signed_t)_data[2 * i + 1];
                numerator_real <<= rhs.bits();
                numerator_imag <<= rhs.bits();
                auto tmp_res_real = numerator_real / denominator;
                auto tmp_res_imag = numerator_imag / denominator;
                result._data[4 * i + 0] = apy_limb_t(tmp_res_real);
                result._data[4 * i + 1]
                    = apy_limb_t(tmp_res_real >> APY_LIMB_SIZE_BITS);
                result._data[4 * i + 2] = apy_limb_t(tmp_res_imag);
                result._data[4 * i + 3]
                    = apy_limb_t(tmp_res_imag >> APY_LIMB_SIZE_BITS);
            }
        }
        return result;
    }
#endif

    // TODO: Do not rely on APyFixed for division, but implement a more efficient
    // limb-wise division algorithm that directly produces the correctly shifted result.
    // Create fixed-point scalars for numerator and denominator to perform division
    APyFixed denominator(rhs.bits(), rhs.int_bits());
    APyFixed numerator(bits(), int_bits());
    for (std::size_t i = 0; i < _nitems; i++) {
        auto den_begin = std::begin(rhs._data) + i * rhs._itemsize;
        auto den_end = den_begin + rhs._itemsize;
        if (limb_vector_is_zero(den_begin, den_end)) {
            PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
            throw nb::python_error();
        }

        std::copy_n(den_begin, rhs._itemsize, std::begin(denominator._data));

        std::copy_n(
            std::begin(_data) + i * _itemsize,
            _itemsize / 2,
            std::begin(numerator._data)
        );
        APyFixed real_quotient = numerator / denominator;
        std::copy_n(
            std::begin(real_quotient._data),
            real_quotient._data.size(),
            std::begin(result._data) + i * result._itemsize
        );

        std::copy_n(
            std::begin(_data) + i * _itemsize + _itemsize / 2,
            _itemsize / 2,
            std::begin(numerator._data)
        );

        APyFixed imag_quotient = numerator / denominator;

        std::copy_n(
            std::begin(imag_quotient._data),
            imag_quotient._data.size(),
            std::begin(result._data) + i * result._itemsize + result._itemsize / 2
        );
    }

    return result;
}

APyCFixedArray APyCFixedArray::operator/(const APyFixed& rhs) const
{
    if (rhs.is_zero()) {
        PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
        throw nb::python_error();
    }

    const int res_int_bits = int_bits() + rhs.frac_bits() + 1;
    const int res_frac_bits = frac_bits() + rhs.int_bits();
    const int res_bits = res_int_bits + res_frac_bits;
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // Single limb specialization
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        const int rhs_bits = rhs.bits();
        simd::vector_shift_div_const_signed(
            std::begin(_data),        // complex numerator
            rhs._data[0],             // real denominator
            std::begin(result._data), // destination
            rhs_bits,                 // numerator shift
            result._data.size()       // interleaved elements
        );
        return result; // early exit
    }

    // Double limb result specialization
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
#if COMPILER_LIMB_SIZE == 64
#if defined(__SIZEOF_INT128__)
        __int128 den;
        if (unsigned(rhs.bits()) <= COMPILER_LIMB_SIZE) {
            den = (__int128)apy_limb_signed_t(rhs._data[0]);
        } else {
            den = ((__int128)apy_limb_signed_t(rhs._data[1]) << COMPILER_LIMB_SIZE)
                | (__int128)rhs._data[0];
        }
        int rhs_bits = rhs.bits();
        if (unsigned(bits()) <= COMPILER_LIMB_SIZE) {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < 2 * result._nitems; i += 2) {
                __int128 real
                    = ((__int128)apy_limb_signed_t(_data[i + 0]) << rhs_bits) / den;
                result._data[2 * i + 0] = apy_limb_t(real);
                result._data[2 * i + 1] = apy_limb_t(real >> COMPILER_LIMB_SIZE);
                __int128 imag
                    = ((__int128)apy_limb_signed_t(_data[i + 1]) << rhs_bits) / den;
                result._data[2 * i + 2] = apy_limb_t(imag);
                result._data[2 * i + 3] = apy_limb_t(imag >> COMPILER_LIMB_SIZE);
            }
        } else {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < 4 * result._nitems; i += 4) {
                __int128 real = (__int128)apy_limb_signed_t(_data[i + 1])
                        << COMPILER_LIMB_SIZE
                    | (__int128)_data[i + 0];
                real = (real << rhs_bits) / den;
                result._data[i + 0] = apy_limb_t(real);
                result._data[i + 1] = apy_limb_t(real >> COMPILER_LIMB_SIZE);
                __int128 imag = (__int128)apy_limb_signed_t(_data[i + 3])
                        << COMPILER_LIMB_SIZE
                    | (__int128)_data[i + 2];
                imag = (imag << rhs_bits) / den;
                result._data[i + 2] = apy_limb_t(imag);
                result._data[i + 3] = apy_limb_t(imag >> COMPILER_LIMB_SIZE);
            }
        }
        return result; // early exit
#endif
#endif
#if COMPILER_LIMB_SIZE == 32
        std::int64_t den;
        if (unsigned(rhs.bits()) <= COMPILER_LIMB_SIZE) {
            den = (std::int64_t)apy_limb_signed_t(rhs._data[0]);
        } else {
            den = ((std::int64_t)apy_limb_signed_t(rhs._data[1]) << COMPILER_LIMB_SIZE)
                | (std::int64_t)rhs._data[0];
        }
        int rhs_bits = rhs.bits();
        if (unsigned(bits()) <= COMPILER_LIMB_SIZE) {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < 2 * result._nitems; i += 2) {
                std::int64_t real
                    = ((std::int64_t)apy_limb_signed_t(_data[i + 0]) << rhs_bits) / den;
                result._data[2 * i + 0] = apy_limb_t(real);
                result._data[2 * i + 1] = apy_limb_t(real >> COMPILER_LIMB_SIZE);
                std::int64_t imag
                    = ((std::int64_t)apy_limb_signed_t(_data[i + 1]) << rhs_bits) / den;
                result._data[2 * i + 2] = apy_limb_t(imag);
                result._data[2 * i + 3] = apy_limb_t(imag >> COMPILER_LIMB_SIZE);
            }
        } else {
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < 4 * result._nitems; i += 4) {
                std::int64_t real = (std::int64_t)apy_limb_signed_t(_data[i + 1])
                        << COMPILER_LIMB_SIZE
                    | (std::int64_t)_data[i + 0];
                real = (real << rhs_bits) / den;
                result._data[i + 0] = apy_limb_t(real);
                result._data[i + 1] = apy_limb_t(real >> COMPILER_LIMB_SIZE);
                std::int64_t imag = (std::int64_t)apy_limb_signed_t(_data[i + 3])
                        << COMPILER_LIMB_SIZE
                    | (std::int64_t)_data[i + 2];
                imag = (imag << rhs_bits) / den;
                result._data[i + 2] = apy_limb_t(imag);
                result._data[i + 3] = apy_limb_t(imag >> COMPILER_LIMB_SIZE);
            }
        }
        return result; // early exit
#endif
    }
    std::size_t res_real_limbs = bits_to_limbs(res_bits);
    ScratchVector<apy_limb_t, 16> scratch(res_real_limbs);
    ScratchVector<apy_limb_t, 16> abs_den(rhs._data.size());
    bool den_negative
        = limb_vector_abs(rhs._data.begin(), rhs._data.end(), std::begin(abs_den));
    std::size_t den_significant_limbs
        = significant_limbs(std::begin(abs_den), std::end(abs_den));

    for (std::size_t i = 0; i < _nitems; i++) {
        auto res_real = std::begin(result._data) + i * result._itemsize;
        auto res_imag = res_real + result._itemsize / 2;
        auto src_real_begin = std::begin(_data) + i * _itemsize;
        auto src_real_end = src_real_begin + _itemsize / 2;
        auto src_imag_begin = src_real_end;
        auto src_imag_end = src_imag_begin + _itemsize / 2;

        fixed_point_division_precomputed_denominator(
            res_real,
            src_real_begin,
            src_real_end,
            std::begin(abs_den),
            den_significant_limbs,
            den_negative,
            rhs.bits(),
            res_real_limbs,
            scratch
        );

        fixed_point_division_precomputed_denominator(
            res_imag,
            src_imag_begin,
            src_imag_end,
            std::begin(abs_den),
            den_significant_limbs,
            den_negative,
            rhs.bits(),
            res_real_limbs,
            scratch
        );
    }

    return result;
}

APyCFixedArray APyCFixedArray::operator/(const APyCFixedArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::divides<>>(rhs, "__truediv__");
    }

    // Divider bits (denominator known to be positive)
    const int num_int_bits = 1 + int_bits() + rhs.int_bits();
    const int num_frac_bits = frac_bits() + rhs.frac_bits();
    const int div_bits = num_int_bits + num_frac_bits + rhs.bits();

    const int res_int_bits = int_bits() + rhs.frac_bits() + 1;
    const int res_frac_bits = frac_bits() + rhs.int_bits();
    const int res_bits = res_int_bits + res_frac_bits;
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    if (unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
        // SIMD check for pairwise-zero complex denominators
        if (simd::vector_any_zero_pairwise(rhs._data.begin(), rhs._data.size())) {
            PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
            throw nb::python_error();
        }
    }

    // Single limb specialization
    if (std::size_t(div_bits) <= APY_LIMB_SIZE_BITS) {

        simd::vector_shift_div_complex(
            std::begin(_data),        // complex numerator
            std::begin(rhs._data),    // complex denominator
            std::begin(result._data), // destination
            rhs.bits(),               // numerator shift
            result._data.size()       // interleaved elements
        );
        return result; // early exit
    }

#if (COMPILER_LIMB_SIZE == 64)
#if defined(__SIZEOF_INT128__)
    // Double limb result specialization
    if (unsigned(div_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        // div_bits = num_int_bits + num_frac_bits + rhs.bits()
        //          = (1 + int_bits() + rhs.int_bits()) + (frac_bits() +
        //          rhs.frac_bits()) + rhs.bits() = 1 + (int_bits() + frac_bits()) +
        //          2 * rhs.bits()
        // Denominator is always single limb, so we can use 128-bit integer for
        // intermediate result without overflow
        APY_ASSERT(unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS);
        auto rhs_bits = unsigned(rhs.bits());
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
                // Left-hand side and result fit in single limb, but right-hand side
                // does not.

                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    __int128 den_real = (__int128)apy_limb_signed_t(rhs._data[i + 0]);
                    __int128 den_imag = (__int128)apy_limb_signed_t(rhs._data[i + 1]);
                    __int128 den = den_real * den_real + den_imag * den_imag;
                    __int128 num_real = (__int128)apy_limb_signed_t(_data[i + 0]);
                    __int128 num_imag = (__int128)apy_limb_signed_t(_data[i + 1]);
                    __int128 real = num_real * den_real + num_imag * den_imag;
                    __int128 imag = num_imag * den_real - num_real * den_imag;
                    result._data[i + 0] = apy_limb_signed_t((real << rhs_bits) / den);
                    result._data[i + 1] = apy_limb_signed_t((imag << rhs_bits) / den);
                }
            } else {
                for (std::size_t i = 0; i < result._nitems * 4; i += 4) {
                    __int128 den_real
                        = (__int128)apy_limb_signed_t(rhs._data[(i >> 1) + 0]);
                    __int128 den_imag
                        = (__int128)apy_limb_signed_t(rhs._data[(i >> 1) + 1]);
                    __int128 den = den_real * den_real + den_imag * den_imag;
                    __int128 num_real
                        = (__int128)apy_limb_signed_t(_data[(i >> 1) + 0]);
                    __int128 num_imag
                        = (__int128)apy_limb_signed_t(_data[(i >> 1) + 1]);
                    __int128 real = num_real * den_real + num_imag * den_imag;
                    __int128 imag = num_imag * den_real - num_real * den_imag;
                    __int128 res_real = (real << rhs_bits) / den;
                    __int128 res_imag = (imag << rhs_bits) / den;
                    result._data[i + 0] = apy_limb_signed_t(res_real);
                    result._data[i + 1]
                        = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                    result._data[i + 2] = apy_limb_signed_t(res_imag);
                    result._data[i + 3]
                        = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            // If left-hand side does not fit in single limb, then result also
            // cannot fit in single limb.
            APY_ASSERT(unsigned(res_bits) > APY_LIMB_SIZE_BITS);
            for (std::size_t i = 0; i < result._nitems * 4; i += 4) {
                __int128 den_real
                    = (__int128)apy_limb_signed_t(rhs._data[(i >> 1) + 0]);
                __int128 den_imag
                    = (__int128)apy_limb_signed_t(rhs._data[(i >> 1) + 1]);
                std::int64_t den = den_real * den_real + den_imag * den_imag;
                __int128 num_real = (__int128)(_data[i + 0])
                    | (__int128)apy_limb_signed_t(_data[i + 1]) << APY_LIMB_SIZE_BITS;
                __int128 num_imag = (__int128)(_data[i + 2])
                    | (__int128)apy_limb_signed_t(_data[i + 3]) << APY_LIMB_SIZE_BITS;
                __int128 real = num_real * den_real + num_imag * den_imag;
                __int128 imag = num_imag * den_real - num_real * den_imag;
                __int128 res_real = (real << rhs_bits) / den;
                __int128 res_imag = (imag << rhs_bits) / den;
                result._data[i + 0] = apy_limb_signed_t(res_real);
                result._data[i + 1] = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                result._data[i + 2] = apy_limb_signed_t(res_imag);
                result._data[i + 3] = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
            }
        }
        // Early exit for double limb result specialization
        return result;
    }

#endif
#elif (COMPILER_LIMB_SIZE == 32)
    // Double limb result specialization
    if (unsigned(div_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        // div_bits = num_int_bits + num_frac_bits + rhs.bits()
        //          = (1 + int_bits() + rhs.int_bits()) + (frac_bits() +
        //          rhs.frac_bits()) + rhs.bits() = 1 + (int_bits() + frac_bits()) +
        //          2 * rhs.bits()
        // Denominator is always single limb, so we can use 128-bit integer for
        // intermediate result without overflow
        APY_ASSERT(unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS);
        auto rhs_bits = unsigned(rhs.bits());
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
                // Left-hand side and result fit in single limb, but right-hand side
                // does not.
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    std::int64_t den_real
                        = (std::int64_t)apy_limb_signed_t(rhs._data[i + 0]);
                    std::int64_t den_imag
                        = (std::int64_t)apy_limb_signed_t(rhs._data[i + 1]);
                    std::int64_t den = den_real * den_real + den_imag * den_imag;
                    std::int64_t num_real
                        = (std::int64_t)apy_limb_signed_t(_data[i + 0]);
                    std::int64_t num_imag
                        = (std::int64_t)apy_limb_signed_t(_data[i + 1]);
                    std::int64_t real = num_real * den_real + num_imag * den_imag;
                    std::int64_t imag = num_imag * den_real - num_real * den_imag;
                    result._data[i + 0] = apy_limb_signed_t((real << rhs_bits) / den);
                    result._data[i + 1] = apy_limb_signed_t((imag << rhs_bits) / den);
                }
            } else {
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    std::int64_t den_real
                        = (std::int64_t)apy_limb_signed_t(rhs._data[i + 0]);
                    std::int64_t den_imag
                        = (std::int64_t)apy_limb_signed_t(rhs._data[i + 1]);
                    std::int64_t den = den_real * den_real + den_imag * den_imag;
                    std::int64_t num_real
                        = (std::int64_t)apy_limb_signed_t(_data[i + 0]);
                    std::int64_t num_imag
                        = (std::int64_t)apy_limb_signed_t(_data[i + 1]);
                    std::int64_t real = num_real * den_real + num_imag * den_imag;
                    std::int64_t imag = num_imag * den_real - num_real * den_imag;
                    std::int64_t res_real = (real << rhs_bits) / den;
                    std::int64_t res_imag = (imag << rhs_bits) / den;
                    result._data[2 * i + 0] = apy_limb_signed_t(res_real);
                    result._data[2 * i + 1]
                        = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                    result._data[2 * i + 2] = apy_limb_signed_t(res_imag);
                    result._data[2 * i + 3]
                        = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            // If left-hand side does not fit in single limb, then result also
            // cannot fit in single limb.
            APY_ASSERT(unsigned(res_bits) > APY_LIMB_SIZE_BITS);
            for (std::size_t i = 0; i < result._nitems * 4; i += 4) {
                std::int64_t den_real
                    = (std::int64_t)apy_limb_signed_t(rhs._data[(i >> 1) + 0]);
                std::int64_t den_imag
                    = (std::int64_t)apy_limb_signed_t(rhs._data[(i >> 1) + 1]);
                std::int64_t den = den_real * den_real + den_imag * den_imag;
                std::int64_t num_real = (std::int64_t)(_data[i + 0])
                    | (std::int64_t)apy_limb_signed_t(_data[i + 1])
                        << APY_LIMB_SIZE_BITS;
                std::int64_t num_imag = (std::int64_t)(_data[i + 2])
                    | (std::int64_t)apy_limb_signed_t(_data[i + 3])
                        << APY_LIMB_SIZE_BITS;
                std::int64_t real = num_real * den_real + num_imag * den_imag;
                std::int64_t imag = num_imag * den_real - num_real * den_imag;
                std::int64_t res_real = (real << rhs_bits) / den;
                std::int64_t res_imag = (imag << rhs_bits) / den;
                result._data[i + 0] = apy_limb_signed_t(res_real);
                result._data[i + 1] = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                result._data[i + 2] = apy_limb_signed_t(res_imag);
                result._data[i + 3] = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
            }
        }
        // Early exit for double limb result specialization
        return result;
    }

#endif

    // General case: This always works but is slower than the special cases.
    std::size_t src1_limbs = _itemsize / 2;
    std::size_t src2_limbs = rhs._itemsize / 2;
    std::size_t dst_limbs = result._itemsize / 2;
    std::size_t div_limbs = bits_to_limbs(div_bits);

    // Scratch data (size):
    // * op1_abs:   src1_limbs
    // * op2_abs:   src2_limbs
    // * prod_imm:  2 + 2 * src1_limbs + 2 * src2_limbs
    // * num_imm:   div_limbs
    // * den_imm:   2 * src2_limbs
    // * qte_imm:   div_limbs
    std::size_t scratch_limbs = 2 + 3 * src1_limbs + 5 * src2_limbs + 2 * div_limbs;
    ScratchVector<apy_limb_t, 64> scratch(scratch_limbs);

    auto op1_abs = std::begin(scratch);
    auto op2_abs = op1_abs + src1_limbs;
    auto prod_imm = op2_abs + src2_limbs;
    auto num_imm = prod_imm + 2 + 2 * src1_limbs + 2 * src2_limbs;
    auto den_imm = num_imm + div_limbs;
    auto qte_imm = den_imm + 2 * src2_limbs;

    auto divide = [&](auto order) {
        for (std::size_t i = 0; i < result._nitems; i++) {
            bool den_zero = limb_vector_is_zero(
                std::begin(rhs._data) + (i + 0) * rhs._itemsize,
                std::begin(rhs._data) + (i + 1) * rhs._itemsize
            );
            if (den_zero) {
                PyErr_SetString(
                    PyExc_ZeroDivisionError, "fixed-point division by zero"
                );
                throw nb::python_error();
            }

            complex_fixed_point_division<decltype(order)::value>(
                std::begin(_data) + i * _itemsize,               // src1
                std::begin(rhs._data) + i * rhs._itemsize,       // src2
                std::begin(result._data) + i * result._itemsize, // dst
                src1_limbs,                                      // src1_limbs
                src2_limbs,                                      // src2_limbs
                dst_limbs,                                       // dst_limbs
                rhs.bits(),                                      // src2_bits
                div_limbs,                                       // div_limbs
                op1_abs,                                         // op1_abs
                op2_abs,                                         // op2_abs
                prod_imm,                                        // prod_imm
                den_imm,                                         // den_imm
                num_imm,                                         // num_imm
                qte_imm                                          // qte_imm
            );
        }
    };
    if (src1_limbs >= src2_limbs) {
        divide(std::true_type {});
    } else {
        divide(std::false_type {});
    }

    return result;
}

APyCFixedArray APyCFixedArray::operator/(const APyCFixed& rhs) const
{
    if (rhs.is_zero()) {
        PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
        throw nb::python_error();
    }

    // Divider bits (denominator known to be positive)
    const int num_int_bits = 1 + int_bits() + rhs.int_bits();
    const int num_frac_bits = frac_bits() + rhs.frac_bits();
    const int div_bits = num_int_bits + num_frac_bits + rhs.bits();

    const int res_int_bits = int_bits() + rhs.frac_bits() + 1;
    const int res_frac_bits = frac_bits() + rhs.int_bits();
    const int res_bits = res_int_bits + res_frac_bits;
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // Single limb specialization
    if (unsigned(div_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_shift_div_complex_const(
            std::begin(_data),        // complex numerator
            rhs._data[0],             // real denominator
            rhs._data[1],             // imaginary denominator
            std::begin(result._data), // destination
            rhs.bits(),               // numerator shift
            result._data.size()       // interleaved elements
        );
        return result; // early exit
    }

#if (COMPILER_LIMB_SIZE == 64)
#if defined(__SIZEOF_INT128__)
    // Double limb result specialization
    if (unsigned(div_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        // div_bits = num_int_bits + num_frac_bits + rhs.bits()
        //          = (1 + int_bits() + rhs.int_bits()) + (frac_bits() +
        //          rhs.frac_bits()) + rhs.bits() = 1 + (int_bits() + frac_bits()) +
        //          2 * rhs.bits()
        // Denominator is always single limb, so we can use 128-bit integer for
        // intermediate result without overflow
        APY_ASSERT(unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS);
        __int128 den_real = (__int128)apy_limb_signed_t(rhs._data[0]);
        __int128 den_imag = (__int128)apy_limb_signed_t(rhs._data[1]);
        __int128 den = den_real * den_real + den_imag * den_imag;
        auto rhs_bits = unsigned(rhs.bits());
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
                // Left-hand side and result fit in single limb, but right-hand side
                // does not.
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    __int128 num_real = (__int128)apy_limb_signed_t(_data[i + 0]);
                    __int128 num_imag = (__int128)apy_limb_signed_t(_data[i + 1]);
                    __int128 real = num_real * den_real + num_imag * den_imag;
                    __int128 imag = num_imag * den_real - num_real * den_imag;
                    result._data[i + 0] = apy_limb_signed_t((real << rhs_bits) / den);
                    result._data[i + 1] = apy_limb_signed_t((imag << rhs_bits) / den);
                }
            } else {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < result._nitems * 4; i += 4) {
                    __int128 num_real
                        = (__int128)apy_limb_signed_t(_data[(i >> 1) + 0]);
                    __int128 num_imag
                        = (__int128)apy_limb_signed_t(_data[(i >> 1) + 1]);
                    __int128 real = num_real * den_real + num_imag * den_imag;
                    __int128 imag = num_imag * den_real - num_real * den_imag;
                    __int128 res_real = (real << rhs_bits) / den;
                    __int128 res_imag = (imag << rhs_bits) / den;
                    result._data[i + 0] = apy_limb_signed_t(res_real);
                    result._data[i + 1]
                        = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                    result._data[i + 2] = apy_limb_signed_t(res_imag);
                    result._data[i + 3]
                        = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            // If left-hand side does not fit in single limb, then result also
            // cannot fit in single limb.
            APY_ASSERT(unsigned(res_bits) > APY_LIMB_SIZE_BITS);
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < result._nitems * 4; i += 4) {
                __int128 num_real = (__int128)(_data[i + 0])
                    | (__int128)apy_limb_signed_t(_data[i + 1]) << APY_LIMB_SIZE_BITS;
                __int128 num_imag = (__int128)(_data[i + 2])
                    | (__int128)apy_limb_signed_t(_data[i + 3]) << APY_LIMB_SIZE_BITS;
                __int128 real = num_real * den_real + num_imag * den_imag;
                __int128 imag = num_imag * den_real - num_real * den_imag;
                __int128 res_real = (real << rhs_bits) / den;
                __int128 res_imag = (imag << rhs_bits) / den;
                result._data[i + 0] = apy_limb_signed_t(res_real);
                result._data[i + 1] = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                result._data[i + 2] = apy_limb_signed_t(res_imag);
                result._data[i + 3] = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
            }
        }
        // Early exit for double limb result specialization
        return result;
    }

#endif
#elif (COMPILER_LIMB_SIZE == 32)
    // Double limb result specialization
    if (unsigned(div_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        // div_bits = num_int_bits + num_frac_bits + rhs.bits()
        //          = (1 + int_bits() + rhs.int_bits()) + (frac_bits() +
        //          rhs.frac_bits()) + rhs.bits() = 1 + (int_bits() + frac_bits()) +
        //          2 * rhs.bits()
        // Denominator is always single limb, so we can use 128-bit integer for
        // intermediate result without overflow
        APY_ASSERT(unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS);
        std::int64_t den_real = (std::int64_t)apy_limb_signed_t(rhs._data[0]);
        std::int64_t den_imag = (std::int64_t)apy_limb_signed_t(rhs._data[1]);
        std::int64_t den = den_real * den_real + den_imag * den_imag;
        auto rhs_bits = unsigned(rhs.bits());
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
                // Left-hand side and result fit in single limb, but right-hand side
                // does not.
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    std::int64_t num_real
                        = (std::int64_t)apy_limb_signed_t(_data[i + 0]);
                    std::int64_t num_imag
                        = (std::int64_t)apy_limb_signed_t(_data[i + 1]);
                    std::int64_t real = num_real * den_real + num_imag * den_imag;
                    std::int64_t imag = num_imag * den_real - num_real * den_imag;
                    result._data[i + 0] = apy_limb_signed_t((real << rhs_bits) / den);
                    result._data[i + 1] = apy_limb_signed_t((imag << rhs_bits) / den);
                }
            } else {
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    std::int64_t num_real
                        = (std::int64_t)apy_limb_signed_t(_data[i + 0]);
                    std::int64_t num_imag
                        = (std::int64_t)apy_limb_signed_t(_data[i + 1]);
                    std::int64_t real = num_real * den_real + num_imag * den_imag;
                    std::int64_t imag = num_imag * den_real - num_real * den_imag;
                    std::int64_t res_real = (real << rhs_bits) / den;
                    std::int64_t res_imag = (imag << rhs_bits) / den;
                    result._data[2 * i + 0] = apy_limb_signed_t(res_real);
                    result._data[2 * i + 1]
                        = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                    result._data[2 * i + 2] = apy_limb_signed_t(res_imag);
                    result._data[2 * i + 3]
                        = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            // If left-hand side does not fit in single limb, then result also
            // cannot fit in single limb.
            APY_ASSERT(unsigned(res_bits) > APY_LIMB_SIZE_BITS);
            VECTORIZE_LOOP
            for (std::size_t i = 0; i < result._nitems * 4; i += 4) {
                std::int64_t num_real = (std::int64_t)(_data[i + 0])
                    | (std::int64_t)apy_limb_signed_t(_data[i + 1])
                        << APY_LIMB_SIZE_BITS;
                std::int64_t num_imag = (std::int64_t)(_data[i + 2])
                    | (std::int64_t)apy_limb_signed_t(_data[i + 3])
                        << APY_LIMB_SIZE_BITS;
                std::int64_t real = num_real * den_real + num_imag * den_imag;
                std::int64_t imag = num_imag * den_real - num_real * den_imag;
                std::int64_t res_real = (real << rhs_bits) / den;
                std::int64_t res_imag = (imag << rhs_bits) / den;
                result._data[i + 0] = apy_limb_signed_t(res_real);
                result._data[i + 1] = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                result._data[i + 2] = apy_limb_signed_t(res_imag);
                result._data[i + 3] = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
            }
        }
        // Early exit for double limb result specialization
        return result;
    }

#endif
    // General case: This always works but is slower than the special cases.
    std::size_t src1_limbs = _itemsize / 2;
    std::size_t src2_limbs = rhs._data.size() / 2;
    std::size_t dst_limbs = result._itemsize / 2;
    std::size_t div_limbs = bits_to_limbs(div_bits);

    // Scratch data (size):
    // * op1_abs:   src1_limbs
    // * op2_abs:   src2_limbs
    // * prod_imm:  2 + 2 * src1_limbs + 2 * src2_limbs
    // * num_imm:   div_limbs
    // * den_imm:   2 * src2_limbs
    // * qte_imm:   div_limbs
    std::size_t scratch_limbs = 2 + 3 * src1_limbs + 5 * src2_limbs + 2 * div_limbs;
    ScratchVector<apy_limb_t, 64> scratch(scratch_limbs);

    auto op1_abs = std::begin(scratch);
    auto op2_abs = op1_abs + src1_limbs;
    auto prod_imm = op2_abs + src2_limbs;
    auto num_imm = prod_imm + 2 + 2 * src1_limbs + 2 * src2_limbs;
    auto den_imm = num_imm + div_limbs;
    auto qte_imm = den_imm + 2 * src2_limbs;

    auto divide = [&](auto order) {
        for (std::size_t i = 0; i < result._nitems; i++) {
            complex_fixed_point_division<decltype(order)::value>(
                std::begin(_data) + i * _itemsize,               // src1
                std::begin(rhs._data),                           // src2
                std::begin(result._data) + i * result._itemsize, // dst
                src1_limbs,                                      // src1_limbs
                src2_limbs,                                      // src2_limbs
                dst_limbs,                                       // dst_limbs
                rhs.bits(),                                      // src2_bits
                div_limbs,                                       // div_limbs
                op1_abs,                                         // op1_abs
                op2_abs,                                         // op2_abs
                prod_imm,                                        // prod_imm
                den_imm,                                         // den_imm
                num_imm,                                         // num_imm
                qte_imm                                          // qte_imm
            );
        }
    };
    if (src1_limbs >= src2_limbs) {
        divide(std::true_type {});
    } else {
        divide(std::false_type {});
    }

    return result;
}

APyCFixedArray APyCFixedArray::operator<<(const int shift_val) const
{
    // Left and right shift of data only affects the binary point in the data
    APyCFixedArray result = *this;
    result._int_bits += shift_val;
    return result;
}

APyCFixedArray APyCFixedArray::operator>>(const int shift_val) const
{
    // Left and right shift of data only affects the binary point in the data
    APyCFixedArray result = *this;
    result._int_bits -= shift_val;
    return result;
}

APyCFixedArray& APyCFixedArray::operator<<=(const int shift_val)
{
    // Left shift in place
    _int_bits += shift_val;
    return *this;
}

APyCFixedArray& APyCFixedArray::operator>>=(const int shift_val)
{
    // Right shift in place
    _int_bits -= shift_val;
    return *this;
}

APyCFixedArray APyCFixedArray::rdiv_real(const APyFixed& lhs) const
{
    // Divider bits (denominator known to be positive)
    const int num_int_bits = 1 + int_bits() + lhs.int_bits();
    const int num_frac_bits = frac_bits() + lhs.frac_bits();
    const int div_bits = num_int_bits + num_frac_bits + bits();

    const int res_int_bits = lhs.int_bits() + frac_bits() + 1;
    const int res_frac_bits = lhs.frac_bits() + int_bits();
    const int res_bits = res_int_bits + res_frac_bits;
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // Single limb specialization
    if (unsigned(div_bits) <= APY_LIMB_SIZE_BITS) {
        apy_limb_signed_t num = apy_limb_signed_t(lhs._data[0]);
        for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
            apy_limb_signed_t den_real = apy_limb_signed_t(_data[i + 0]);
            apy_limb_signed_t den_imag = apy_limb_signed_t(_data[i + 1]);
            apy_limb_signed_t den = den_real * den_real + den_imag * den_imag;
            if (den == 0) {
                PyErr_SetString(
                    PyExc_ZeroDivisionError, "fixed-point division by zero"
                );
                throw nb::python_error();
            }

            apy_limb_signed_t real = num * den_real;
            apy_limb_signed_t imag = -num * den_imag;

            result._data[i + 0] = (apy_limb_signed_t(real << bits()) / den);
            result._data[i + 1] = (apy_limb_signed_t(imag << bits()) / den);
        }
        return result; // early exit
    }

#if (COMPILER_LIMB_SIZE == 64)
#if defined(__SIZEOF_INT128__)
    // Double limb result specialization
    if (unsigned(div_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        APY_ASSERT(unsigned(bits()) <= APY_LIMB_SIZE_BITS);
        if (unsigned(lhs.bits()) <= APY_LIMB_SIZE_BITS) {
            __int128 num = (__int128)apy_limb_signed_t(lhs._data[0]);
            if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    __int128 den_real = (__int128)apy_limb_signed_t(_data[i + 0]);
                    __int128 den_imag = (__int128)apy_limb_signed_t(_data[i + 1]);
                    __int128 den = den_real * den_real + den_imag * den_imag;
                    if (den == 0) {
                        PyErr_SetString(
                            PyExc_ZeroDivisionError, "fixed-point division by zero"
                        );
                        throw nb::python_error();
                    }
                    __int128 real = num * den_real;
                    __int128 imag = -num * den_imag;
                    result._data[i + 0] = apy_limb_signed_t((real << bits()) / den);
                    result._data[i + 1] = apy_limb_signed_t((imag << bits()) / den);
                }
            } else {
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    __int128 den_real = (__int128)apy_limb_signed_t(_data[i + 0]);
                    __int128 den_imag = (__int128)apy_limb_signed_t(_data[i + 1]);
                    __int128 den = den_real * den_real + den_imag * den_imag;
                    if (den == 0) {
                        PyErr_SetString(
                            PyExc_ZeroDivisionError, "fixed-point division by zero"
                        );
                        throw nb::python_error();
                    }

                    __int128 real = num * den_real;
                    __int128 imag = -num * den_imag;
                    __int128 res_real = (real << bits()) / den;
                    __int128 res_imag = (imag << bits()) / den;
                    result._data[2 * i + 0] = apy_limb_signed_t(res_real);
                    result._data[2 * i + 1]
                        = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                    result._data[2 * i + 2] = apy_limb_signed_t(res_imag);
                    result._data[2 * i + 3]
                        = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            APY_ASSERT(unsigned(res_bits) > APY_LIMB_SIZE_BITS);
            __int128 num = (__int128)(lhs._data[0])
                | (__int128)apy_limb_signed_t(lhs._data[1]) << APY_LIMB_SIZE_BITS;

            for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                __int128 den_real = (__int128)apy_limb_signed_t(_data[i + 0]);
                __int128 den_imag = (__int128)apy_limb_signed_t(_data[i + 1]);
                __int128 den = den_real * den_real + den_imag * den_imag;
                if (den == 0) {
                    PyErr_SetString(
                        PyExc_ZeroDivisionError, "fixed-point division by zero"
                    );
                    throw nb::python_error();
                }
                __int128 real = num * den_real;
                __int128 imag = -num * den_imag;
                __int128 res_real = (real << bits()) / den;
                __int128 res_imag = (imag << bits()) / den;
                result._data[2 * i + 0] = apy_limb_signed_t(res_real);
                result._data[2 * i + 1]
                    = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                result._data[2 * i + 2] = apy_limb_signed_t(res_imag);
                result._data[2 * i + 3]
                    = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
            }
        }
        return result;
    }

#endif
#elif (COMPILER_LIMB_SIZE == 32)
    // Double limb result specialization
    if (unsigned(div_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        APY_ASSERT(unsigned(bits()) <= APY_LIMB_SIZE_BITS);
        if (unsigned(lhs.bits()) <= APY_LIMB_SIZE_BITS) {
            std::int64_t num = (std::int64_t)apy_limb_signed_t(lhs._data[0]);
            if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    std::int64_t den_real
                        = (std::int64_t)apy_limb_signed_t(_data[i + 0]);
                    std::int64_t den_imag
                        = (std::int64_t)apy_limb_signed_t(_data[i + 1]);
                    std::int64_t den = den_real * den_real + den_imag * den_imag;
                    if (den == 0) {
                        PyErr_SetString(
                            PyExc_ZeroDivisionError, "fixed-point division by zero"
                        );
                        throw nb::python_error();
                    }
                    std::int64_t real = num * den_real;
                    std::int64_t imag = -num * den_imag;
                    result._data[i + 0] = apy_limb_signed_t((real << bits()) / den);
                    result._data[i + 1] = apy_limb_signed_t((imag << bits()) / den);
                }
            } else {
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    std::int64_t den_real
                        = (std::int64_t)apy_limb_signed_t(_data[i + 0]);
                    std::int64_t den_imag
                        = (std::int64_t)apy_limb_signed_t(_data[i + 1]);
                    std::int64_t den = den_real * den_real + den_imag * den_imag;
                    if (den == 0) {
                        PyErr_SetString(
                            PyExc_ZeroDivisionError, "fixed-point division by zero"
                        );
                        throw nb::python_error();
                    }

                    std::int64_t real = num * den_real;
                    std::int64_t imag = -num * den_imag;
                    std::int64_t res_real = (real << bits()) / den;
                    std::int64_t res_imag = (imag << bits()) / den;
                    result._data[2 * i + 0] = apy_limb_signed_t(res_real);
                    result._data[2 * i + 1]
                        = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                    result._data[2 * i + 2] = apy_limb_signed_t(res_imag);
                    result._data[2 * i + 3]
                        = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            APY_ASSERT(unsigned(res_bits) > APY_LIMB_SIZE_BITS);
            std::int64_t num = (std::int64_t)(lhs._data[0])
                | (std::int64_t)apy_limb_signed_t(lhs._data[1]) << APY_LIMB_SIZE_BITS;

            for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                std::int64_t den_real = (std::int64_t)apy_limb_signed_t(_data[i + 0]);
                std::int64_t den_imag = (std::int64_t)apy_limb_signed_t(_data[i + 1]);
                std::int64_t den = den_real * den_real + den_imag * den_imag;
                if (den == 0) {
                    PyErr_SetString(
                        PyExc_ZeroDivisionError, "fixed-point division by zero"
                    );
                    throw nb::python_error();
                }
                std::int64_t real = num * den_real;
                std::int64_t imag = -num * den_imag;
                std::int64_t res_real = (real << bits()) / den;
                std::int64_t res_imag = (imag << bits()) / den;
                result._data[2 * i + 0] = apy_limb_signed_t(res_real);
                result._data[2 * i + 1]
                    = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                result._data[2 * i + 2] = apy_limb_signed_t(res_imag);
                result._data[2 * i + 3]
                    = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
            }
        }
        return result;
    }
#endif

    // General case: This always works but is slower than the special cases.
    std::size_t src1_limbs = lhs._data.size();
    std::size_t src2_limbs = _itemsize / 2;
    std::size_t dst_limbs = result._itemsize / 2;
    std::size_t div_limbs = bits_to_limbs(div_bits);

    // Scratch data (size):
    // * op1_abs:   src1_limbs
    // * op2_abs:   src2_limbs
    // * prod_imm:  2 + 2 * src1_limbs + 2 * src2_limbs
    // * num_imm:   div_limbs
    // * den_imm:   2 * src2_limbs
    // * qte_imm:   div_limbs
    std::size_t scratch_limbs = 2 + 3 * src1_limbs + 5 * src2_limbs + 2 * div_limbs;
    ScratchVector<apy_limb_t, 64> scratch(scratch_limbs);

    auto op1_abs = std::begin(scratch);
    auto op2_abs = op1_abs + src1_limbs;
    auto prod_imm = op2_abs + src2_limbs;
    auto num_imm = prod_imm + 2 + 2 * src1_limbs + 2 * src2_limbs;
    auto den_imm = num_imm + div_limbs;
    auto qte_imm = den_imm + 2 * src2_limbs;

    std::vector<apy_limb_t> lhs_complex(2 * src1_limbs, apy_limb_t(0));
    std::copy_n(std::begin(lhs._data), src1_limbs, std::begin(lhs_complex));

    auto divide = [&](auto order) {
        for (std::size_t i = 0; i < result._nitems; i++) {
            bool den_zero = limb_vector_is_zero(
                std::begin(_data) + (i + 0) * _itemsize,
                std::begin(_data) + (i + 1) * _itemsize
            );
            if (den_zero) {
                PyErr_SetString(
                    PyExc_ZeroDivisionError, "fixed-point division by zero"
                );
                throw nb::python_error();
            }

            complex_fixed_point_division<decltype(order)::value>(
                std::begin(lhs_complex),                         // src1
                std::begin(_data) + i * _itemsize,               // src2
                std::begin(result._data) + i * result._itemsize, // dst
                src1_limbs,                                      // src1_limbs
                src2_limbs,                                      // src2_limbs
                dst_limbs,                                       // dst_limbs
                bits(),                                          // src2_bits
                div_limbs,                                       // div_limbs
                op1_abs,                                         // op1_abs
                op2_abs,                                         // op2_abs
                prod_imm,                                        // prod_imm
                den_imm,                                         // den_imm
                num_imm,                                         // num_imm
                qte_imm                                          // qte_imm
            );
        }
    };
    if (src1_limbs >= src2_limbs) {
        divide(std::true_type {});
    } else {
        divide(std::false_type {});
    }

    return result;
}

APyCFixedArray APyCFixedArray::rdiv(const APyCFixed& lhs) const
{
    // Divider bits (denominator known to be positive)
    const int num_int_bits = 1 + int_bits() + lhs.int_bits();
    const int num_frac_bits = frac_bits() + lhs.frac_bits();
    const int div_bits = num_int_bits + num_frac_bits + bits();

    const int res_int_bits = lhs.int_bits() + frac_bits() + 1;
    const int res_frac_bits = lhs.frac_bits() + int_bits();
    const int res_bits = res_int_bits + res_frac_bits;
    APyCFixedArray result(_shape, res_bits, res_int_bits);

    // Single limb specialization
    if (std::size_t(div_bits) <= APY_LIMB_SIZE_BITS) {
        // SIMD check for pairwise-zero complex denominators
        if (simd::vector_any_zero_pairwise(_data.begin(), _data.size())) {
            PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
            throw nb::python_error();
        }

        simd::vector_shift_rdiv_complex(
            lhs._data[0],
            lhs._data[1],
            std::begin(_data),
            std::begin(result._data),
            bits(),
            result._data.size()
        );
        return result; // early exit
    }

#if (COMPILER_LIMB_SIZE == 64)
#if defined(__SIZEOF_INT128__)
    // Double limb result specialization
    if (unsigned(div_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        // div_bits = num_int_bits + num_frac_bits + rhs.bits()
        //          = (1 + int_bits() + rhs.int_bits()) + (frac_bits() +
        //          rhs.frac_bits()) + rhs.bits() = 1 + (int_bits() + frac_bits()) +
        //          2 * rhs.bits()
        // Denominator is always single limb, so we can use 128-bit integer for
        // intermediate result without overflow
        APY_ASSERT(unsigned(bits()) <= APY_LIMB_SIZE_BITS);
        // Check for pairwise-zero complex denominators
        if (simd::vector_any_zero_pairwise(_data.begin(), _data.size())) {
            PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
            throw nb::python_error();
        }
        if (unsigned(lhs.bits()) <= APY_LIMB_SIZE_BITS) {
            __int128 num_real = (__int128)apy_limb_signed_t(lhs._data[0]);
            __int128 num_imag = (__int128)apy_limb_signed_t(lhs._data[1]);
            if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
                // Left-hand side and result fit in single limb, but right-hand side
                // does not.
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    __int128 den_real = (__int128)apy_limb_signed_t(_data[i + 0]);
                    __int128 den_imag = (__int128)apy_limb_signed_t(_data[i + 1]);
                    __int128 den = den_real * den_real + den_imag * den_imag;
                    __int128 real = num_real * den_real + num_imag * den_imag;
                    __int128 imag = num_imag * den_real - num_real * den_imag;
                    result._data[i + 0] = apy_limb_signed_t((real << bits()) / den);
                    result._data[i + 1] = apy_limb_signed_t((imag << bits()) / den);
                }
            } else {
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    __int128 den_real = (__int128)apy_limb_signed_t(_data[i + 0]);
                    __int128 den_imag = (__int128)apy_limb_signed_t(_data[i + 1]);
                    __int128 den = den_real * den_real + den_imag * den_imag;
                    __int128 real = num_real * den_real + num_imag * den_imag;
                    __int128 imag = num_imag * den_real - num_real * den_imag;
                    __int128 res_real = (real << bits()) / den;
                    __int128 res_imag = (imag << bits()) / den;
                    result._data[2 * i + 0] = apy_limb_signed_t(res_real);
                    result._data[2 * i + 1]
                        = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                    result._data[2 * i + 2] = apy_limb_signed_t(res_imag);
                    result._data[2 * i + 3]
                        = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            // If left-hand side does not fit in single limb, then result also
            // cannot fit in single limb.
            APY_ASSERT(unsigned(res_bits) > APY_LIMB_SIZE_BITS);
            __int128 num_real = (__int128)(lhs._data[0])
                | (__int128)apy_limb_signed_t(lhs._data[1]) << APY_LIMB_SIZE_BITS;
            __int128 num_imag = (__int128)(lhs._data[2])
                | (__int128)apy_limb_signed_t(lhs._data[3]) << APY_LIMB_SIZE_BITS;

            for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                __int128 den_real = (__int128)apy_limb_signed_t(_data[i + 0]);
                __int128 den_imag = (__int128)apy_limb_signed_t(_data[i + 1]);
                __int128 den = den_real * den_real + den_imag * den_imag;
                if (den == 0) {
                    PyErr_SetString(
                        PyExc_ZeroDivisionError, "fixed-point division by zero"
                    );
                    throw nb::python_error();
                }
                __int128 real = num_real * den_real + num_imag * den_imag;
                __int128 imag = num_imag * den_real - num_real * den_imag;
                __int128 res_real = (real << bits()) / den;
                __int128 res_imag = (imag << bits()) / den;
                result._data[2 * i + 0] = apy_limb_signed_t(res_real);
                result._data[2 * i + 1]
                    = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                result._data[2 * i + 2] = apy_limb_signed_t(res_imag);
                result._data[2 * i + 3]
                    = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
            }
        }
        // Early exit for double limb result specialization
        return result;
    }

#endif
#elif (COMPILER_LIMB_SIZE == 32)
    // Double limb result specialization
    if (unsigned(div_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        // div_bits = num_int_bits + num_frac_bits + rhs.bits()
        //          = (1 + int_bits() + rhs.int_bits()) + (frac_bits() +
        //          rhs.frac_bits()) + rhs.bits() = 1 + (int_bits() + frac_bits()) +
        //          2 * rhs.bits()
        // Denominator is always single limb, so we can use 128-bit integer for
        // intermediate result without overflow
        APY_ASSERT(unsigned(bits()) <= APY_LIMB_SIZE_BITS);
        // Check for pairwise-zero complex denominators
        if (simd::vector_any_zero_pairwise(_data.begin(), _data.size())) {
            PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
            throw nb::python_error();
        }
        if (unsigned(lhs.bits()) <= APY_LIMB_SIZE_BITS) {
            std::int64_t num_real = (std::int64_t)apy_limb_signed_t(lhs._data[0]);
            std::int64_t num_imag = (std::int64_t)apy_limb_signed_t(lhs._data[1]);
            if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
                // Left-hand side and result fit in single limb, but right-hand side
                // does not.
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    std::int64_t den_real
                        = (std::int64_t)apy_limb_signed_t(_data[i + 0]);
                    std::int64_t den_imag
                        = (std::int64_t)apy_limb_signed_t(_data[i + 1]);
                    std::int64_t den = den_real * den_real + den_imag * den_imag;
                    std::int64_t real = num_real * den_real + num_imag * den_imag;
                    std::int64_t imag = num_imag * den_real - num_real * den_imag;
                    result._data[i + 0] = apy_limb_signed_t((real << bits()) / den);
                    result._data[i + 1] = apy_limb_signed_t((imag << bits()) / den);
                }
            } else {
                for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                    std::int64_t den_real
                        = (std::int64_t)apy_limb_signed_t(_data[i + 0]);
                    std::int64_t den_imag
                        = (std::int64_t)apy_limb_signed_t(_data[i + 1]);
                    std::int64_t den = den_real * den_real + den_imag * den_imag;
                    std::int64_t real = num_real * den_real + num_imag * den_imag;
                    std::int64_t imag = num_imag * den_real - num_real * den_imag;
                    std::int64_t res_real = (real << bits()) / den;
                    std::int64_t res_imag = (imag << bits()) / den;
                    result._data[2 * i + 0] = apy_limb_signed_t(res_real);
                    result._data[2 * i + 1]
                        = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                    result._data[2 * i + 2] = apy_limb_signed_t(res_imag);
                    result._data[2 * i + 3]
                        = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
                }
            }
        } else {
            // If left-hand side does not fit in single limb, then result also
            // cannot fit in single limb.
            APY_ASSERT(unsigned(res_bits) > APY_LIMB_SIZE_BITS);
            std::int64_t num_real = (std::int64_t)(lhs._data[0])
                | (std::int64_t)apy_limb_signed_t(lhs._data[1]) << APY_LIMB_SIZE_BITS;
            std::int64_t num_imag = (std::int64_t)(lhs._data[2])
                | (std::int64_t)apy_limb_signed_t(lhs._data[3]) << APY_LIMB_SIZE_BITS;

            for (std::size_t i = 0; i < result._nitems * 2; i += 2) {
                std::int64_t den_real = (std::int64_t)apy_limb_signed_t(_data[i + 0]);
                std::int64_t den_imag = (std::int64_t)apy_limb_signed_t(_data[i + 1]);
                std::int64_t den = den_real * den_real + den_imag * den_imag;
                std::int64_t real = num_real * den_real + num_imag * den_imag;
                std::int64_t imag = num_imag * den_real - num_real * den_imag;
                std::int64_t res_real = (real << bits()) / den;
                std::int64_t res_imag = (imag << bits()) / den;
                result._data[2 * i + 0] = apy_limb_signed_t(res_real);
                result._data[2 * i + 1]
                    = apy_limb_signed_t(res_real >> APY_LIMB_SIZE_BITS);
                result._data[2 * i + 2] = apy_limb_signed_t(res_imag);
                result._data[2 * i + 3]
                    = apy_limb_signed_t(res_imag >> APY_LIMB_SIZE_BITS);
            }
        }
        // Early exit for double limb result specialization
        return result;
    }
#endif

    // General case: This always works but is slower than the special cases.
    std::size_t src1_limbs = lhs._data.size() / 2;
    std::size_t src2_limbs = _itemsize / 2;
    std::size_t dst_limbs = result._itemsize / 2;
    std::size_t div_limbs = bits_to_limbs(div_bits);

    // Scratch data (size):
    // * op1_abs:   src1_limbs
    // * op2_abs:   src2_limbs
    // * prod_imm:  2 + 2 * src1_limbs + 2 * src2_limbs
    // * num_imm:   div_limbs
    // * den_imm:   2 * src2_limbs
    // * qte_imm:   div_limbs
    std::size_t scratch_limbs = 2 + 3 * src1_limbs + 5 * src2_limbs + 2 * div_limbs;
    ScratchVector<apy_limb_t, 64> scratch(scratch_limbs);

    auto op1_abs = std::begin(scratch);
    auto op2_abs = op1_abs + src1_limbs;
    auto prod_imm = op2_abs + src2_limbs;
    auto num_imm = prod_imm + 2 + 2 * src1_limbs + 2 * src2_limbs;
    auto den_imm = num_imm + div_limbs;
    auto qte_imm = den_imm + 2 * src2_limbs;

    auto divide = [&](auto order) {
        for (std::size_t i = 0; i < result._nitems; i++) {
            bool den_zero = limb_vector_is_zero(
                std::begin(_data) + (i + 0) * _itemsize,
                std::begin(_data) + (i + 1) * _itemsize
            );
            if (den_zero) {
                PyErr_SetString(
                    PyExc_ZeroDivisionError, "fixed-point division by zero"
                );
                throw nb::python_error();
            }

            complex_fixed_point_division<decltype(order)::value>(
                std::begin(lhs._data),                           // src1
                std::begin(_data) + i * _itemsize,               // src2
                std::begin(result._data) + i * result._itemsize, // dst
                src1_limbs,                                      // src1_limbs
                src2_limbs,                                      // src2_limbs
                dst_limbs,                                       // dst_limbs
                bits(),                                          // src2_bits
                div_limbs,                                       // div_limbs
                op1_abs,                                         // op1_abs
                op2_abs,                                         // op2_abs
                prod_imm,                                        // prod_imm
                den_imm,                                         // den_imm
                num_imm,                                         // num_imm
                qte_imm                                          // qte_imm
            );
        }
    };
    if (src1_limbs >= src2_limbs) {
        divide(std::true_type {});
    } else {
        divide(std::false_type {});
    }

    return result;
}

//! Elementwise unary negation
APyCFixedArray APyCFixedArray::operator-() const
{
    // Increase word length of result by one
    const int res_int_bits = _int_bits + 1;
    const int res_bits = _bits + 1;

    // Specialization 1: Single limb
    APyCFixedArray result(_shape, res_bits, res_int_bits);
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        simd::vector_neg(result._data.begin(), _data.begin(), _data.size());
        return result;
    }

    // Specialization 2: Same number of limb
    if (_itemsize == result._itemsize) {
        // Copy inverted data into the result
        simd::vector_not(result._data.begin(), _data.begin(), _itemsize * _nitems);
        auto it_begin = result._data.begin();
        for (std::size_t i = 0; i < 2 * _nitems; i++) {
            auto it_end = it_begin + result._itemsize / 2;
            // Add one LSB to get negated results
            limb_vector_add_one_lsb_inplace(it_begin, it_end);
            it_begin = it_end;
        }
        return result; // early return specialization #2
    }

    // General case: one more limb in result
    auto src_begin = _data.begin();
    auto dst_begin = result._data.begin();
    for (std::size_t i = 0; i < 2 * _nitems; i++) {
        auto src_end = src_begin + _itemsize / 2;
        auto dst_end = dst_begin + result._itemsize / 2;
        // Copy inverted data into the result
        std::transform(src_begin, src_end, dst_begin, std::bit_not {});
        std::fill(
            dst_begin + _itemsize / 2,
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

APyCFixedArray APyCFixedArray::operator~() const
{
    // Resulting `APyCFixedArray` fixed-point tensor
    APyCFixedArray result(_shape, _bits, _int_bits);
    simd::vector_not(result._data.begin(), _data.begin(), _itemsize * _nitems);
    return result;
}

template <typename T>
ThirdPartyArray<bool> APyCFixedArray::operator==(const T& rhs) const
{
    auto is_zero = [](auto begin, auto end) { return limb_vector_is_zero(begin, end); };
    return make_third_party_ndarray(
        (*this - rhs).template to_ndarray<bool>(is_zero, "__eq__"), get_array_library()
    );
}

template <typename T>
ThirdPartyArray<bool> APyCFixedArray::operator!=(const T& rhs) const
{
    auto is_non_zero
        = [](auto begin, auto end) { return !limb_vector_is_zero(begin, end); };
    return make_third_party_ndarray(
        (*this - rhs).template to_ndarray<bool>(is_non_zero, "__ne__"),
        get_array_library()
    );
}

using ComparissonArray = ThirdPartyArray<bool>;

// Explicit instantiation of needed comparison functions
template ComparissonArray APyCFixedArray::operator==(const APyCFixedArray& rhs) const;
template ComparissonArray APyCFixedArray::operator==(const APyCFixed& rhs) const;
template ComparissonArray APyCFixedArray::operator!=(const APyCFixedArray& rhs) const;
template ComparissonArray APyCFixedArray::operator!=(const APyCFixed& rhs) const;

/* ******************************************************************************** *
 * *                            Public member functions                           * *
 * ******************************************************************************** */

std::string APyCFixedArray::repr() const
{
    const auto formatter = [bits = _bits](auto cbegin_it, auto cend_it) -> std::string {
        std::size_t itemsize = std::distance(cbegin_it, cend_it);
        auto creal_it = cbegin_it;
        auto cimag_it = cbegin_it + itemsize / 2;

        std::vector<apy_limb_t> real_data(itemsize / 2);
        std::vector<apy_limb_t> imag_data(itemsize / 2);
        std::copy(creal_it, creal_it + itemsize / 2, std::begin(real_data));
        std::copy(cimag_it, cimag_it + itemsize / 2, std::begin(imag_data));

        // Zero sign bits outside of bit-range
        if (bits % APY_LIMB_SIZE_BITS) {
            apy_limb_t and_mask = (apy_limb_t(1) << (bits % APY_LIMB_SIZE_BITS)) - 1;
            real_data.back() &= and_mask;
            imag_data.back() &= and_mask;
        }
        return fmt::format(
            "({}, {})",
            bcds_to_string(double_dabble(real_data)),
            bcds_to_string(double_dabble(imag_data))
        );
    };

    auto&& kw_args = { fmt::format("int_bits={}", int_bits()),
                       fmt::format("frac_bits={}", frac_bits()) };

    return array_repr({ formatter }, kw_args);
}

nb::ndarray<nb::numpy, std::complex<double>> APyCFixedArray::to_numpy(
    std::optional<nb::object> dtype, std::optional<bool> copy
) const
{
    (void)dtype;

    ComplexFixedPointToDouble<vector_const_iterator> converter(spec());
    return nb::ndarray<nb::numpy, std::complex<double>>(
        to_ndarray<std::complex<double>>(converter, "to_numpy", copy)
    );
}

std::variant<
    nb::list,
    nb::ndarray<nb::numpy, std::uint64_t>,
    nb::ndarray<nb::numpy, std::uint32_t>,
    nb::ndarray<nb::numpy, std::uint16_t>,
    nb::ndarray<nb::numpy, std::uint8_t>>
APyCFixedArray::to_bits(bool numpy) const
{
    using RESULT_TYPE = std::variant<
        nb::list,
        nb::ndarray<nb::numpy, std::uint64_t>,
        nb::ndarray<nb::numpy, std::uint32_t>,
        nb::ndarray<nb::numpy, std::uint16_t>,
        nb::ndarray<nb::numpy, std::uint8_t>>;

    if (numpy) {
        if (_bits <= 8) {
            return RESULT_TYPE(
                std::in_place_type<nb::ndarray<nb::numpy, std::uint8_t>>,
                to_bits_ndarray<nb::numpy, std::uint8_t>()
            );
        } else if (_bits <= 16) {
            return RESULT_TYPE(
                std::in_place_type<nb::ndarray<nb::numpy, std::uint16_t>>,
                to_bits_ndarray<nb::numpy, std::uint16_t>()
            );
        } else if (_bits <= 32) {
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

template <typename NB_ARRAY_TYPE, typename INT_TYPE>
nb::ndarray<NB_ARRAY_TYPE, INT_TYPE> APyCFixedArray::to_bits_ndarray() const
{
    constexpr std::size_t INT_TYPE_SIZE_BITS = 8 * sizeof(INT_TYPE);
    if (_bits > int(INT_TYPE_SIZE_BITS)) {
        throw nb::value_error(
            fmt::format(
                "APyCFixedArray::to_bits_ndarray(): only supports <= {}-bit elements",
                INT_TYPE_SIZE_BITS
            )
                .c_str()
        );
    }

    INT_TYPE* result_data = new INT_TYPE[2 * _nitems]; // 2x for real and complex parts
    const INT_TYPE MASK = (INT_TYPE(1) << (bits() % INT_TYPE_SIZE_BITS)) - 1;
    if (_itemsize == 2) {
        // Real and complex parts fit into one limb each
        if (_bits % (INT_TYPE_SIZE_BITS)) {
            for (std::size_t i = 0; i < _data.size(); i++) {
                result_data[i] = INT_TYPE(_data[i]) & MASK;
            }
        } else {
            for (std::size_t i = 0; i < _data.size(); i++) {
                result_data[i] = INT_TYPE(_data[i]);
            }
        }
    } else {                                  // _itemsize > 2
        const auto part_size = _itemsize / 2; // Size of a real/imag part

        if (_bits % (INT_TYPE_SIZE_BITS)) {
            for (std::size_t i = 0; i < 2 * _nitems; i++) {
                INT_TYPE value {};

                // Endian-safe copy
                for (std::size_t j = 0; j < part_size; j++) {
                    const std::size_t shift = j * APY_LIMB_SIZE_BITS;
                    value |= INT_TYPE(_data[i * part_size + j]) << shift;
                }

                result_data[i] = value & MASK;
            }
        } else {
            for (std::size_t i = 0; i < 2 * _nitems; i++) {
                INT_TYPE value {};
                // Endian-safe copy
                for (std::size_t j = 0; j < part_size; j++) {
                    const std::size_t shift = j * APY_LIMB_SIZE_BITS;
                    value |= INT_TYPE(_data[i * part_size + j]) << shift;
                }
                result_data[i] = value;
            }
        }
    }

    // Delete `result_data` when the `owner` capsule expires
    nb::capsule owner(result_data, [](void* p) noexcept { delete[] (INT_TYPE*)p; });

    std::vector<size_t> result_shape(_shape.begin(), _shape.end());
    result_shape.push_back(2); // Split real and imaginary bit patterns

    return nb::ndarray<NB_ARRAY_TYPE, INT_TYPE>(
        result_data, ndim() + 1, result_shape.data(), owner
    );
}

nb::list APyCFixedArray::to_bits_python_recursive_descent(
    std::size_t dim, std::vector<apy_limb_t>::const_iterator& it
) const
{
    nb::list result;
    if (dim == ndim() - 1) {
        // Most inner dimension: append data
        for (std::size_t i = 0; i < _shape[dim]; i++) {
            const auto complex_data = nb::make_tuple(
                python_limb_vec_to_long(
                    it, it + _itemsize / 2, false, _bits % APY_LIMB_SIZE_BITS
                ),
                python_limb_vec_to_long(
                    it + _itemsize / 2,
                    it + _itemsize,
                    false,
                    _bits % APY_LIMB_SIZE_BITS
                )
            );
            result.append(complex_data);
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

APyCFixedArray APyCFixedArray::cast(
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
    APyCFixedArray::vector_type result_data(
        checked_size_mul(checked_size_mul(_nitems, 2), result_limbs) + pad_limbs
    );

    // Do the casting: `fixed_point_cast_unsafe` is safe to use because of `pad_limbs`
    for (std::size_t i = 0; i < 2 * _nitems; i++) {
        fixed_point_cast_unsafe(
            std::begin(_data) + (i + 0) * _itemsize / 2,
            std::begin(_data) + (i + 1) * _itemsize / 2,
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

    result_data.resize(checked_size_mul(checked_size_mul(_nitems, 2), result_limbs));
    return APyCFixedArray(_shape, new_bits, new_int_bits, std::move(result_data));
}

std::tuple<int, int, std::vector<std::size_t>, std::vector<std::uint64_t>>
APyCFixedArray::python_pickle() const
{
    // While pickling, we convert the limb vector to a 64-bit vector, so that the
    // serialized data becomes consistent between 32-bit and 64-bit systems
    auto&& u64_vec = limb_vector_to_u64_vec(std::begin(_data), std::end(_data));
    return std::make_tuple(_bits, _int_bits, _shape, u64_vec);
}

//! Python un-pickling
void APyCFixedArray::python_unpickle(
    APyCFixedArray* apycfixedarray,
    const std::tuple<int, int, std::vector<std::size_t>, std::vector<std::uint64_t>>&
        state
)
{
    auto&& [bits, int_bits, shape, u64_vec] = state;
    APyCFixedArray new_fx(shape, bits, int_bits);
    new_fx._data = limb_vector_from_u64_vec<APyCFixedArray::vector_type>(u64_vec);
    new_fx._data.resize(2 * bits_to_limbs(bits) * fold_shape(shape));
    new (apycfixedarray) APyCFixedArray(new_fx);
}

APyCFixedArray APyCFixedArray::conj() const
{
    APyCFixedArray res(_shape, bits() + 1, int_bits() + 1);

    const std::size_t SRC_N = _itemsize / 2;
    const std::size_t DST_N = res._itemsize / 2;

    if (res._itemsize == 2) {
        // Single limb specialization
        simd::vector_conj(res._data.begin(), _data.begin(), 2 * res._nitems);
        return res; // early return specialization #1
    }

    if (res._itemsize > _itemsize) {
        // One additional limb required because of extra integer bit
        for (std::size_t i = 0; i < res._nitems; i++) {
            auto src_re = std::begin(_data) + i * _itemsize;
            auto src_im = src_re + _itemsize / 2;
            auto dst_re = std::begin(res._data) + i * res._itemsize;
            auto dst_im = dst_re + res._itemsize / 2;
            limb_vector_copy_n_sign_extend(src_re, SRC_N, dst_re, DST_N);
            limb_vector_copy_n_sign_extend(src_im, SRC_N, dst_im, DST_N);
            limb_vector_negate_inplace(dst_im, dst_im + DST_N);
        }
    } else {
        // No additional limbs required
        APY_ASSERT(_itemsize == res._itemsize);
        const std::size_t DST_N = res._itemsize / 2;
        for (std::size_t i = 0; i < res._nitems; i++) {
            auto src = std::begin(_data) + i * _itemsize;
            auto dst = std::begin(res._data) + i * res._itemsize;
            std::copy_n(src, _itemsize, dst);
            limb_vector_negate_inplace(dst + DST_N, dst + 2 * DST_N);
        }
    }

    return res;
}

//! Return hermitian transpose
APyCFixedArray APyCFixedArray::hermitian_transpose() const
{
    return conj().transpose();
}

std::variant<APyCFixedArray, APyCFixed>
APyCFixedArray::sum(const std::optional<PyShapeParam_t>& py_axis) const
{
    // Extract axes to sum over
    std::vector<std::size_t> axes = cpp_axes_from_python(py_axis, _ndim);

    // Return how many elements will be summed together
    std::size_t n_elems = array_fold_get_elements(axes);

    // Compute the result word length
    int pad_bits = n_elems ? bit_width(n_elems - 1) : 0;
    int bits = _bits + pad_bits;
    int int_bits = _int_bits + pad_bits;
    std::size_t res_itemsize = 2 * bits_to_limbs(bits);

    auto fold = fold_complex_accumulate<vector_type>(_itemsize / 2, res_itemsize / 2);

    return array_fold(axes, fold, std::nullopt /* no init */, bits, int_bits);
}

APyCFixedArray APyCFixedArray::cumsum(std::optional<nb::int_> py_axis) const
{
    std::optional<std::size_t> axis = py_axis.has_value()
        ? std::optional<std::size_t>(nb::cast<std::size_t>(*py_axis))
        : std::nullopt;

    if (axis.has_value() && axis >= _ndim) {
        std::string msg = fmt::format(
            "APyCFixedArray.cumsum: axis {} out of range (ndim = {})", *axis, _ndim
        );
        throw nb::index_error(msg.c_str());
    }

    // Return how many elements will be summed together
    std::size_t n_elems = axis.has_value() ? _shape[*axis] : _nitems;

    // Compute the result word length
    int pad_bits = n_elems ? bit_width(n_elems - 1) : 0;
    int bits = _bits + pad_bits;
    int int_bits = _int_bits + pad_bits;
    std::size_t res_itemsize = 2 * bits_to_limbs(bits);

    // Accumulation function
    auto fold = fold_complex_accumulate<vector_type>(_itemsize / 2, res_itemsize / 2);

    auto post_proc = [](auto, auto) { /* no post processing */ };
    return array_fold_cumulative(axis, fold, post_proc, std::nullopt, bits, int_bits);
}

std::variant<APyCFixedArray, APyCFixed>
APyCFixedArray::prod(const std::optional<PyShapeParam_t>& py_axis) const
{
    // Extract axes to sum over
    std::vector<std::size_t> axes = cpp_axes_from_python(py_axis, _ndim);

    // Return how many elements will be summed together
    std::size_t n_elems = array_fold_get_elements(axes);

    if (n_elems == 0) {
        // Empty array, return scalar one (NumPy semantics)
        using RESULT_TYPE = std::variant<APyCFixedArray, APyCFixed>;
        return RESULT_TYPE(
            std::in_place_type<APyCFixed>, APyCFixed::one(_bits, _int_bits)
        );
    } else {
        // Non-empty array
        int int_bits = (_int_bits - 1) * n_elems + 2 + (n_elems + 1) / 2;
        int frac_bits = (_bits - _int_bits) * n_elems;
        int bits = int_bits + frac_bits;
        std::size_t res_itemsize = 2 * bits_to_limbs(bits);

        const std::size_t src_limbs = _itemsize / 2;
        const std::size_t acc_limbs = res_itemsize / 2;
        APyCFixed init_one(_bits, _int_bits, { apy_limb_t(1) });

        if (src_limbs == 1 && acc_limbs == 1) {
            auto fold = fold_complex_multiply_one_limb<vector_type>();
            return array_fold(axes, fold, init_one, bits, int_bits);
        }

        std::size_t scratch_size = 2 + 2 * res_itemsize + 2 * _itemsize;
        ScratchVector<apy_limb_t, 64> scratch(scratch_size);
        auto a_abs = std::begin(scratch);
        auto b_abs = a_abs + acc_limbs;
        auto c_abs = b_abs + acc_limbs;
        auto d_abs = c_abs + src_limbs;
        auto prod_imm_0 = d_abs + src_limbs;
        auto prod_imm_1 = prod_imm_0 + acc_limbs + src_limbs + 1;
        auto fold = fold_complex_multiply_multi_limb<vector_type>(
            src_limbs, acc_limbs, a_abs, b_abs, c_abs, d_abs, prod_imm_0, prod_imm_1
        );

        return array_fold(axes, fold, init_one, bits, int_bits);
    }
}

APyCFixedArray APyCFixedArray::cumprod(std::optional<nb::int_> py_axis) const
{
    std::optional<std::size_t> axis = py_axis.has_value()
        ? std::optional<std::size_t>(nb::cast<std::size_t>(*py_axis))
        : std::nullopt;

    if (axis.has_value() && axis >= _ndim) {
        std::string msg = fmt::format(
            "APyCFixedArray.cumprod: axis {} out of range (ndim = {})", *axis, _ndim
        );
        throw nb::index_error(msg.c_str());
    }

    // Return how many elements will be multiplied together
    std::size_t n_elems = axis.has_value() ? _shape[*axis] : _nitems;

    // Compute the result word length
    int int_bits
        = std::max(int((_int_bits - 1) * n_elems + 2 + (n_elems + 1) / 2), _int_bits);
    int frac_bits = std::max(int((_bits - _int_bits) * n_elems), _bits - _int_bits);
    int bits = int_bits + frac_bits;
    std::size_t res_itemsize = 2 * bits_to_limbs(bits);

    const std::size_t src_limbs = _itemsize / 2;
    const std::size_t acc_limbs = res_itemsize / 2;
    const int frac_bit_shift = _bits - _int_bits;

    APyCFixed init_one(_bits, _int_bits, { apy_limb_t(1) });

    if (src_limbs == 1 && acc_limbs == 1) {
        auto post_proc_one_limb = [&](auto dst_it, std::size_t n) {
            int shift_amnt = frac_bit_shift < 0 ? -frac_bit_shift * n
                                                : frac_bit_shift * (n_elems - 1 - n);
            if (unsigned(shift_amnt) >= APY_LIMB_SIZE_BITS) {
                dst_it[0] = 0;
                dst_it[1] = 0;
            } else {
                dst_it[0] <<= shift_amnt;
                dst_it[1] <<= shift_amnt;
            }
        };
        auto fold = fold_complex_multiply_one_limb<vector_type>();
        return array_fold_cumulative(
            axis, fold, post_proc_one_limb, init_one, bits, int_bits
        );
    }

    auto post_proc = [&](auto dst_it, std::size_t n) {
        std::size_t res_limbs = res_itemsize / 2;
        int shift_amnt = frac_bit_shift < 0 ? -frac_bit_shift * n
                                            : frac_bit_shift * (n_elems - 1 - n);
        limb_vector_lsl(dst_it, dst_it + res_limbs, shift_amnt);
        limb_vector_lsl(dst_it + res_limbs, dst_it + 2 * res_limbs, shift_amnt);
    };

    std::size_t scratch_size = 2 + 2 * res_itemsize + 2 * _itemsize;
    ScratchVector<apy_limb_t, 64> scratch(scratch_size);
    auto a_abs = std::begin(scratch);
    auto b_abs = a_abs + acc_limbs;
    auto c_abs = b_abs + acc_limbs;
    auto d_abs = c_abs + src_limbs;
    auto prod_imm_0 = d_abs + src_limbs;
    auto prod_imm_1 = prod_imm_0 + acc_limbs + src_limbs + 1;
    auto fold = fold_complex_multiply_multi_limb<vector_type>(
        src_limbs, acc_limbs, a_abs, b_abs, c_abs, d_abs, prod_imm_0, prod_imm_1
    );

    return array_fold_cumulative(axis, fold, post_proc, init_one, bits, int_bits);
}

//! Return real part
APyFixedArray APyCFixedArray::get_real() const
{
    APyFixedArray result(_shape, _bits, _int_bits);
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < _nitems; i++) {
        std::copy_n(
            real_begin() + i * _itemsize,
            _itemsize / 2,
            std::begin(result._data) + i * result._itemsize
        );
    }
    return result;
}

//! Return imaginary part
APyFixedArray APyCFixedArray::get_imag() const
{
    APyFixedArray result(_shape, _bits, _int_bits);
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < _nitems; i++) {
        std::copy_n(
            imag_begin() + i * _itemsize,
            _itemsize / 2,
            std::begin(result._data) + i * result._itemsize
        );
    }
    return result;
}

/* ********************************************************************************** *
 * *                            Static array creation                               * *
 * * ******************************************************************************** */

APyCFixedArray APyCFixedArray::zeros(
    const PyShapeParam_t& shape,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    std::vector<std::size_t> new_shape = cpp_shape_from_python_shape_like(shape);
    APyCFixedArray result(new_shape, int_bits, frac_bits, bits);
    return result;
}

APyCFixedArray APyCFixedArray::ones(
    const PyShapeParam_t& shape,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    const int res_bits = bits_from_optional(bits, int_bits, frac_bits);
    const int res_int_bits = int_bits.has_value() ? *int_bits : *bits - *frac_bits;
    return full(shape, APyCFixed::one(res_bits, res_int_bits));
}

APyCFixedArray APyCFixedArray::eye(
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
    return diagonal(shape, APyCFixed::one(res_bits, res_int_bits));
}

APyCFixedArray APyCFixedArray::identity(
    const nb::int_& N,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    return eye(N, std::nullopt, int_bits, frac_bits, bits);
}

APyCFixedArray APyCFixedArray::from_complex(
    const nb::typed<nb::iterable, nb::any>& cplx_seq,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    if (nb::isinstance<nb::ndarray<>>(cplx_seq)) {
        // Sequence is NDArray. Initialize using `from_array`
        auto ndarray = nb::cast<nb::ndarray<nb::c_contig>>(cplx_seq);
        return from_array(ndarray, int_bits, frac_bits, bits);
    }

    APyCFixedArray result(
        python_iterable_extract_shape<
            false,
            nb::float_,
            nb::int_,
            APyFixed,
            APyFloat,
            APyCFixed,
            std::complex<double>>(cplx_seq, "APyCFixedArray.from_complex"),
        int_bits,
        frac_bits,
        bits
    );

    // Extract all Python doubles and integers
    auto py_obj = python_iterable_walk<
        nb::float_,
        nb::int_,
        APyFixed,
        APyFloat,
        APyCFixed,
        std::complex<double>>(cplx_seq, "APyCFixedArray.from_complex");

    // Function used to set a single scalar from a floating-point
    unsigned float_shift {};
    std::function<void(APyCFixedArray&, std::size_t, double, unsigned)> from_fp;
    if (result._itemsize == 2) {
        float_shift = (APY_LIMB_SIZE_BITS - result._bits) & (APY_LIMB_SIZE_BITS - 1);
        from_fp = [](APyCFixedArray& res, std::size_t i, double val, unsigned shift) {
            res._data[i]
                = fixed_point_from_double_single_limb(val, res.frac_bits(), shift);
        };
    } else {
        APY_ASSERT(result._itemsize >= 4);
        APY_ASSERT(result._itemsize % 2 == 0);
        from_fp = [](APyCFixedArray& res, std::size_t i, double val, unsigned) {
            fixed_point_from_double(
                val,
                std::begin(res._data) + (i + 0) * (res._itemsize / 2),
                std::begin(res._data) + (i + 1) * (res._itemsize / 2),
                res.bits(),
                res.int_bits()
            );
        };
    }

    // Function used to cast fixed-point data to `*this` format
    auto fx_cast = [](APyCFixedArray& res, std::size_t i, auto&& fx) {
        using CleanFx_t = remove_cvref_t<decltype(fx)>;
        constexpr bool is_cplx = std::is_same_v<CleanFx_t, APyCFixed>;

        std::size_t offst = res._itemsize / 2;
        for (std::size_t j = 0; j < 1 + is_cplx; j++) {
            auto fx_begin = std::begin(fx._data) + j * fx._data.size() / 2;
            auto fx_end = fx_begin + (is_cplx ? fx._data.size() / 2 : fx._data.size());
            fixed_point_cast(
                fx_begin,
                fx_end,
                (j ? res.imag_begin() : res.real_begin()) + i * res._itemsize,
                (j ? res.imag_begin() : res.real_begin()) + i * res._itemsize + offst,
                fx._bits,
                fx._int_bits,
                res._bits,
                res._int_bits,
                QuantizationMode::RND_INF,
                OverflowMode::WRAP
            );
        }
    };

    for (std::size_t i = 0; i < result._nitems; i++) {
        if (nb::isinstance<nb::float_>(py_obj[i])) {
            // Python double object
            double val = static_cast<double>(nb::cast<nb::float_>(py_obj[i]));
            from_fp(result, 2 * i, val, float_shift);
        } else if (nb::isinstance<nb::int_>(py_obj[i])) {
            // Python integer object
            fixed_point_from_py_integer(
                nb::cast<nb::int_>(py_obj[i]),
                std::begin(result._data) + i * result._itemsize,
                std::begin(result._data) + i * result._itemsize + result._itemsize / 2,
                result._bits,
                result._int_bits
            );
        } else if (nb::isinstance<APyFixed>(py_obj[i])) {
            const APyFixed& fx = static_cast<APyFixed>(nb::cast<APyFixed>(py_obj[i]));
            fx_cast(result, i, fx);
        } else if (nb::isinstance<APyFloat>(py_obj[i])) {
            const APyFixed& fx = nb::cast<APyFloat>(py_obj[i]).to_fixed();
            fx_cast(result, i, fx);
        } else if (nb::isinstance<APyCFixed>(py_obj[i])) {
            const APyCFixed& cfx = nb::cast<APyCFixed>(py_obj[i]);
            fx_cast(result, i, cfx);
        } else if (nb::isinstance<std::complex<double>>(py_obj[i])) {
            // Complex double object
            std::complex<double> cplx = nb::cast<std::complex<double>>(py_obj[i]);
            from_fp(result, 2 * i + 0, cplx.real(), float_shift);
            from_fp(result, 2 * i + 1, cplx.imag(), float_shift);
        } else {
            APYTYPES_UNREACHABLE();
        };
    }

    return result;
}

APyCFixedArray APyCFixedArray::from_numbers(
    const nb::typed<nb::iterable, nb::any>& number_seq,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    return from_complex(number_seq, int_bits, frac_bits, bits);
}

APyCFixedArray APyCFixedArray::from_array(
    const nb::ndarray<nb::c_contig>& ndarray,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    std::size_t ndim = ndarray.ndim();
    if (ndim == 0) {
        throw nb::value_error(
            "APyCFixedArray.from_array: zero-dimensional arrays not supported"
        );
    }
    std::vector<std::size_t> shape(ndim, 0);
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < ndim; i++) {
        shape[i] = ndarray.shape(i);
    }

    APyCFixedArray result(shape, int_bits, frac_bits, bits);
    result._set_values_from_ndarray(ndarray);
    return result;
}

APyCFixedArray APyCFixedArray::from_bits(
    const nb::typed<nb::iterable, nb::any>& bit_pattern_sequence,
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<int> bits
)
{
    return APyCFixedArray(bit_pattern_sequence, int_bits, frac_bits, bits);
}

std::string APyCFixedArray::to_string_dec() const
{
    FixedPointToDouble<vector_const_iterator> converter(spec());
    const auto formatter = [&](auto cbegin_it, auto cend_it) -> std::string {
        auto imag_begin = cbegin_it + _itemsize / 2;
        double real_as_double = converter(cbegin_it, imag_begin);
        double imag_as_double = converter(imag_begin, cend_it);
        if (imag_as_double < 0) {
            return fmt::format("{}{}j", real_as_double, imag_as_double);
        } else {
            return fmt::format("{}+{}j", real_as_double, imag_as_double);
        }
    };

    return array_format(formatter, /*line_width=*/88, /*is_summary_allow=*/false);
}

std::string APyCFixedArray::to_string(int base) const
{
    switch (base) {
    case 10:
        return to_string_dec();
    default:
        auto msg
            = fmt::format("APyCFixedArray.__str__: base={} is not supported", base);
        throw nb::value_error(msg.c_str());
    }
}

/* ********************************************************************************** *
 * *                            Private member functions                            * *
 * ********************************************************************************** */

void APyCFixedArray::_set_bits_from_ndarray(const nb::ndarray<nb::c_contig>& ndarray)
{

    // Each `_check_and_set_bits_from_ndarray` checks the dtype of `ndarray` and
    // converts all the data if it matches. If successful,
    // `_check_and_set_bits_from_ndarray` returns true. Otherwise, the next
    // attempted conversion will take place
    if (_check_and_set_bits_from_ndarray<std::int64_t>(ndarray))
        return;
    if (_check_and_set_bits_from_ndarray<std::int32_t>(ndarray))
        return;
    if (_check_and_set_bits_from_ndarray<std::int16_t>(ndarray))
        return;
    if (_check_and_set_bits_from_ndarray<std::int8_t>(ndarray))
        return;
    if (_check_and_set_bits_from_ndarray<std::uint64_t>(ndarray))
        return;
    if (_check_and_set_bits_from_ndarray<std::uint32_t>(ndarray))
        return;
    if (_check_and_set_bits_from_ndarray<std::uint16_t>(ndarray))
        return;
    if (_check_and_set_bits_from_ndarray<std::uint8_t>(ndarray))
        return;

    // None of the `CHECK_AND_SET_BITS_FROM_NPTYPE` succeeded. Unsupported type,
    // throw an error. If possible, it would be nice to show a string representation
    // of the `dtype`. Seems hard to achieve with nanobind, but please fix this if
    // you find out how this can be achieved.
    throw nb::type_error(
        "APyFixedArray.__init__: unsupported `dtype` in ndarray, expecting integer"
    );
}

template <typename CPP_DTYPE>
bool APyCFixedArray::_check_and_set_bits_from_ndarray(
    const nb::ndarray<nb::c_contig>& ndarray
)
{
    static_assert(APY_LIMB_SIZE_BITS == 32 || APY_LIMB_SIZE_BITS == 64);
    APY_ASSERT(ndarray.ndim() > 0);

    bool is_complex_collapse = ndarray.shape(ndarray.ndim() - 1) == 2;
    std::size_t data_offset = is_complex_collapse ? (_itemsize / 2) : _itemsize;

    if (ndarray.dtype() == nb::dtype<CPP_DTYPE>()) {
        auto ndarray_view = ndarray.view<CPP_DTYPE, nb::ndim<1>>();
        if constexpr (APY_LIMB_SIZE_BITS == 32) {
            if constexpr (sizeof(apy_limb_t) < sizeof(CPP_DTYPE)) {
                for (std::size_t i = 0; i < ndarray.size(); i++) {
                    _data[i * data_offset + 0] = ndarray_view.data()[i];
                    if (_itemsize > 2) {
                        _data[i * data_offset + 1] = ndarray_view.data()[i] >> 32;
                    }
                    if constexpr (std::is_signed_v<CPP_DTYPE>) {
                        if (_itemsize > 2) {
                            bool negative = ndarray_view.data()[i] < 0;
                            apy_limb_t limb = negative ? -1 : 0;
                            std::size_t real_n = _itemsize / 2 - 1;
                            std::fill_n(
                                real_begin() + i * data_offset + 1, real_n, limb
                            );
                        }
                    }
                    if (!is_complex_collapse) {
                        std::fill_n(imag_begin() + i * _itemsize, _itemsize / 2, 0);
                    }
                }
            } else {
                for (std::size_t i = 0; i < ndarray.size(); i++) {
                    apy_limb_t int_data;
                    if constexpr (std::is_signed<CPP_DTYPE>::value) {
                        int_data = apy_limb_signed_t(ndarray_view.data()[i]);
                        _data[i * data_offset] = int_data;
                        if (_itemsize > 2) {
                            bool negative = apy_limb_signed_t(int_data) < 0;
                            apy_limb_t limb = negative ? -1 : 0;
                            std::size_t real_n = _itemsize / 2 - 1;
                            std::fill_n(
                                real_begin() + i * data_offset + 1, real_n, limb
                            );
                        }
                    } else {
                        int_data = apy_limb_t(ndarray_view.data()[i]);
                        _data[i * data_offset] = int_data;
                    }
                    if (!is_complex_collapse) {
                        std::fill_n(imag_begin() + i * _itemsize, _itemsize / 2, 0);
                    }
                }
            }
        } else { /* APY_LIMB_SIZE_BITS == 64 */
            for (std::size_t i = 0; i < ndarray.size(); i++) {
                apy_limb_t data;
                if constexpr (std::is_signed<CPP_DTYPE>::value) {
                    data = static_cast<apy_limb_signed_t>(ndarray_view.data()[i]);
                } else {
                    data = static_cast<apy_limb_t>(ndarray_view.data()[i]);
                }
                _data[i * data_offset] = data;
                if (_itemsize / 2 >= 2) {
                    apy_limb_t limb = apy_limb_signed_t(data) < 0 ? -1 : 0;
                    std::size_t real_n = _itemsize / 2 - 1;
                    std::fill_n(real_begin() + i * data_offset + 1, real_n, limb);
                }
                if (!is_complex_collapse) {
                    std::fill_n(imag_begin() + i * _itemsize, _itemsize / 2, 0);
                }
            }
        }

        return true; // Setting data successful!
    }

    return false; // Setting data failed...
}

void APyCFixedArray::_set_values_from_ndarray(const nb::ndarray<nb::c_contig>& ndarray)
{
#define CHECK_AND_SET_VALUES_FROM_COMPLEX_NPTYPE(__TYPE__)                             \
    do {                                                                               \
        if (ndarray.dtype() == nb::dtype<__TYPE__>()) {                                \
            auto view = ndarray.view<__TYPE__, nb::ndim<1>>();                         \
            if (_itemsize == 2) {                                                      \
                unsigned limb_shift_val                                                \
                    = (APY_LIMB_SIZE_BITS - bits()) & (APY_LIMB_SIZE_BITS - 1);        \
                int _frac_bits = frac_bits();                                          \
                for (std::size_t i = 0; i < ndarray.size(); i++) {                     \
                    std::complex<double> cplx = view.data()[i];                        \
                    _data[2 * i + 0] = fixed_point_from_double_single_limb(            \
                        cplx.real(), _frac_bits, limb_shift_val                        \
                    );                                                                 \
                    _data[2 * i + 1] = fixed_point_from_double_single_limb(            \
                        cplx.imag(), _frac_bits, limb_shift_val                        \
                    );                                                                 \
                }                                                                      \
            } else {                                                                   \
                APY_ASSERT(_itemsize >= 4);                                            \
                APY_ASSERT(_itemsize % 2 == 0);                                        \
                for (std::size_t i = 0; i < ndarray.size(); i++) {                     \
                    std::complex<double> cplx = view.data()[i];                        \
                    fixed_point_from_double(                                           \
                        cplx.real(),                                                   \
                        real_begin() + i * _itemsize,                                  \
                        real_begin() + i * _itemsize + _itemsize / 2,                  \
                        _bits,                                                         \
                        _int_bits                                                      \
                    );                                                                 \
                    fixed_point_from_double(                                           \
                        cplx.imag(),                                                   \
                        imag_begin() + i * _itemsize,                                  \
                        imag_begin() + i * _itemsize + _itemsize / 2,                  \
                        _bits,                                                         \
                        _int_bits                                                      \
                    );                                                                 \
                }                                                                      \
            }                                                                          \
            return; /* Conversion completed, exit `_set_values_from_ndarray()` */      \
        }                                                                              \
    } while (0)

#define CHECK_AND_SET_VALUES_FROM_FLOAT_NPTYPE(__TYPE__)                               \
    do {                                                                               \
        if (ndarray.dtype() == nb::dtype<__TYPE__>()) {                                \
            auto view = ndarray.view<__TYPE__, nb::ndim<1>>();                         \
            if (_itemsize == 2) {                                                      \
                unsigned limb_shift_val                                                \
                    = (APY_LIMB_SIZE_BITS - bits()) & (APY_LIMB_SIZE_BITS - 1);        \
                int _frac_bits = frac_bits();                                          \
                for (std::size_t i = 0; i < ndarray.size(); i++) {                     \
                    _data[2 * i + 0] = fixed_point_from_double_single_limb(            \
                        view.data()[i], _frac_bits, limb_shift_val                     \
                    );                                                                 \
                    _data[2 * i + 1] = 0;                                              \
                }                                                                      \
            } else {                                                                   \
                APY_ASSERT(_itemsize >= 4);                                            \
                APY_ASSERT(_itemsize % 2 == 0);                                        \
                for (std::size_t i = 0; i < ndarray.size(); i++) {                     \
                    fixed_point_from_double(                                           \
                        view.data()[i],                                                \
                        real_begin() + i * _itemsize,                                  \
                        real_begin() + i * _itemsize + _itemsize / 2,                  \
                        _bits,                                                         \
                        _int_bits                                                      \
                    );                                                                 \
                    std::fill_n(imag_begin() + i * _itemsize, _itemsize / 2, 0);       \
                }                                                                      \
            }                                                                          \
            return; /* Conversion completed, exit `_set_values_from_ndarray()` */      \
        }                                                                              \
    } while (0)

#define CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(__TYPE__)                                 \
    do {                                                                               \
        if (ndarray.dtype() == nb::dtype<__TYPE__>()) {                                \
            auto view = ndarray.view<__TYPE__, nb::ndim<1>>();                         \
            for (std::size_t i = 0; i < ndarray.size(); i++) {                         \
                fixed_point_from_integer(                                              \
                    static_cast<__TYPE__>(view.data()[i]),                             \
                    real_begin() + i * _itemsize,                                      \
                    real_begin() + i * _itemsize + _itemsize / 2,                      \
                    _bits,                                                             \
                    _int_bits                                                          \
                );                                                                     \
                std::fill_n(imag_begin() + i * _itemsize, _itemsize / 2, 0);           \
            }                                                                          \
            return; /* Conversion completed, exit `_set_values_from_ndarray()` */      \
        }                                                                              \
    } while (0)

    // Each `CHECK_AND_SET_VALUES_FROM_NPTYPE` checks the dtype of `ndarray` and
    // converts all the data if it matches. If successful, the macro returns.
    // Otherwise, the next attempted conversion will take place.
    CHECK_AND_SET_VALUES_FROM_COMPLEX_NPTYPE(std::complex<double>);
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

#undef CHECK_AND_SET_VALUES_FROM_COMPLEX_NPTYPE
#undef CHECK_AND_SET_VALUES_FROM_FLOAT_NPTYPE
#undef CHECK_AND_SET_VALUES_FROM_INT_NPTYPE

    // None of the `CHECK_AND_VALUES_FROM_NPTYPE` succeeded. Unsupported type, throw
    // an error. If possible, it would be nice to show a string representation of
    // the `dtype`. Seems hard to achieve with nanobind, but please fix this if you
    // find out how this can be achieved.
    throw nb::type_error(
        "APyCFixedArray.from_array: unsupported `dtype` in ndarray, expecting "
        "complex or float or integer"
    );
}

std::variant<APyCFixedArray, APyCFixed>
APyCFixedArray::matmul(const APyCFixedArray& rhs) const
{
    using RESULT_TYPE = std::variant<APyCFixedArray, APyCFixed>;

    APY_ASSERT(ndim() >= 1);
    APY_ASSERT(rhs.ndim() >= 1);

    if (ndim() == 1 && rhs.ndim() == 1) {
        if (_shape[0] == rhs._shape[0]) {
            // Dimensionality for a standard scalar inner product checks out.
            // Perform the checked inner product.
            return RESULT_TYPE(
                std::in_place_type<APyCFixed>,
                checked_inner_product(rhs, get_accumulator_mode_fixed())
            );
        }
    } else if (ndim() == 2 && (rhs.ndim() == 1 || rhs.ndim() == 2)) {
        if (_shape[1] == rhs._shape[0]) {
            // Dimensionality for a standard 2D matrix multiplication checks out.
            // Perform the checked 2D matrix
            return RESULT_TYPE(
                std::in_place_type<APyCFixedArray>,
                checked_2d_matmul(rhs, get_accumulator_mode_fixed())
            );
        }
    } else if (ndim() == 1 && rhs.ndim() == 2) {
        if (_shape[0] == rhs._shape[0]) {
            // Dimensionality for a vector-matrix multiplication checks out. Perform
            // the checked 2D matrix
            return RESULT_TYPE(
                std::in_place_type<APyCFixedArray>,
                checked_2d_matmul(rhs, get_accumulator_mode_fixed())
            );
        }
    }

    // Unsupported `__matmul__` dimensionality, raise exception
    throw std::length_error(
        fmt::format(
            "APyCFixedArray.__matmul__: input shape mismatch, lhs: {}, rhs: {}",
            tuple_string_from_vec(_shape),
            tuple_string_from_vec(rhs._shape)
        )
    );
}

std::variant<APyCFixedArray, APyCFixed>
APyCFixedArray::matmul(const APyFixedArray& rhs) const
{
    using RESULT_TYPE = std::variant<APyCFixedArray, APyCFixed>;

    APY_ASSERT(ndim() >= 1);
    APY_ASSERT(rhs.ndim() >= 1);

    if (ndim() == 1 && rhs.ndim() == 1) {
        if (_shape[0] == rhs._shape[0]) {
            return RESULT_TYPE(
                std::in_place_type<APyCFixed>,
                checked_inner_product(rhs, get_accumulator_mode_fixed())
            );
        }
    } else if (ndim() == 2 && (rhs.ndim() == 1 || rhs.ndim() == 2)) {
        if (_shape[1] == rhs._shape[0]) {
            return RESULT_TYPE(
                std::in_place_type<APyCFixedArray>,
                checked_2d_matmul(rhs, get_accumulator_mode_fixed())
            );
        }
    } else if (ndim() == 1 && rhs.ndim() == 2) {
        if (_shape[0] == rhs._shape[0]) {
            return RESULT_TYPE(
                std::in_place_type<APyCFixedArray>,
                checked_2d_matmul(rhs, get_accumulator_mode_fixed())
            );
        }
    }

    throw std::length_error(
        fmt::format(
            "APyCFixedArray.__matmul__: input shape mismatch, lhs: {}, rhs: {}",
            tuple_string_from_vec(_shape),
            tuple_string_from_vec(rhs._shape)
        )
    );
}

std::variant<APyCFixedArray, APyCFixed>
APyCFixedArray::rmatmul(const APyFixedArray& lhs) const
{
    using RESULT_TYPE = std::variant<APyCFixedArray, APyCFixed>;

    APY_ASSERT(lhs.ndim() >= 1);
    APY_ASSERT(ndim() >= 1);

    if (lhs.ndim() == 1 && ndim() == 1) {
        if (lhs._shape[0] == _shape[0]) {
            return RESULT_TYPE(
                std::in_place_type<APyCFixed>,
                checked_inner_product(lhs, get_accumulator_mode_fixed())
            );
        }
    } else if (lhs.ndim() == 2 && (ndim() == 1 || ndim() == 2)) {
        if (lhs._shape[1] == _shape[0]) {
            const std::size_t M = lhs._shape[0];
            const std::size_t N = lhs._shape[1];
            const std::size_t res_cols = _ndim > 1 ? _shape[1] : 1;
            const std::vector<std::size_t> res_shape = ndim() > 1
                ? std::vector<std::size_t> { lhs._shape[0], _shape[1] }
                : std::vector<std::size_t> { lhs._shape[0] };

            std::size_t pad_bits = N ? bit_width(N - 1) : 0;
            std::size_t res_bits = bits() + lhs.bits() + pad_bits;
            std::size_t res_int_bits = int_bits() + lhs.int_bits() + pad_bits;
            auto mode = get_accumulator_mode_fixed();
            if (mode.has_value()) {
                res_bits = mode->bits;
                res_int_bits = mode->int_bits;
            }

            const bool use_threadpool
                = is_mac_with_threadpool_justified(M * N * res_cols);
            const std::size_t n_threads
                = use_threadpool ? thread_pool.get_thread_count() : 1;

            APyCFixedArray res(res_shape, res_bits, res_int_bits);
            ComplexRealFixedPointInnerProduct inner_product(
                spec(), lhs.spec(), res.spec(), mode
            );
            ComplexRealFixedPointInnerProduct* inner_product_ptr = &inner_product;

            const std::size_t limbs_per_col = 2 * bits_to_limbs(_bits) * _shape[0];
            std::vector<apy_limb_t> cache_col(n_threads * limbs_per_col);

            auto matmul_task = [&](std::size_t x) {
                const std::size_t thread_i = ThisThread::get_index().value_or(0);
                const auto current_col
                    = std::begin(cache_col) + thread_i * limbs_per_col;
                auto&& current_inner_product = inner_product_ptr[thread_i];

                if (_ndim > 1) {
                    for (std::size_t row = 0; row < _shape[0]; row++) {
                        std::copy_n(
                            _data.begin() + (x + row * res_cols) * _itemsize,
                            _itemsize,
                            current_col + row * _itemsize
                        );
                    }
                } else {
                    std::copy_n(_data.begin(), _data.size(), current_col);
                }

                for (std::size_t row = 0; row < M; row++) {
                    current_inner_product(
                        current_col,
                        lhs._data.begin() + row * N * lhs._itemsize,
                        res._data.begin() + (row * res_cols + x) * res._itemsize,
                        N
                    );
                }
            };

            if (n_threads > 1) {
                std::vector<ComplexRealFixedPointInnerProduct> cache_inner_prod(
                    n_threads, inner_product
                );
                inner_product_ptr = cache_inner_prod.data();
                thread_pool.detach_loop(0, res_cols, matmul_task);
                thread_pool.wait();
            } else {
                for (std::size_t x = 0; x < res_cols; x++) {
                    matmul_task(x);
                }
            }

            return RESULT_TYPE(std::in_place_type<APyCFixedArray>, std::move(res));
        }
    }

    throw std::length_error(
        fmt::format(
            "APyCFixedArray.__rmatmul__: input shape mismatch, lhs: {}, rhs: {}",
            tuple_string_from_vec(lhs._shape),
            tuple_string_from_vec(_shape)
        )
    );
}

APyCFixedArray APyCFixedArray::outer_product(const APyCFixedArray& rhs) const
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

    const int res_int_bits = 1 + int_bits() + rhs.int_bits();
    const int res_frac_bits = frac_bits() + rhs.frac_bits();
    const int res_bits = res_int_bits + res_frac_bits;
    APyCFixedArray res({ _shape[0], rhs._shape[0] }, res_bits, res_int_bits);

    // Special case #1: single-limb product
    if (unsigned(res_bits) <= APY_LIMB_SIZE_BITS) {
        for (std::size_t y = 0; y < _shape[0]; y++) {
            simd::vector_mul_complex_const(
                std::begin(rhs._data),
                _data[2 * y + 0],
                _data[2 * y + 1],
                std::begin(res._data) + 2 * y * rhs._shape[0],
                2 * rhs._shape[0]
            );
        }
        return res; // early exit
    }

    // Special case #2: dual-limb result specialization
    if (unsigned(res_bits) <= 2 * APY_LIMB_SIZE_BITS) {
        if (unsigned(bits()) <= APY_LIMB_SIZE_BITS) {
            if (unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS) {
                // Both operands fit in one limb.
                auto size = res._itemsize * rhs._shape[0];
                for (std::size_t y = 0; y < _shape[0]; y++) {
                    const apy_limb_t* a = _data.data() + _itemsize * y;
                    const auto dst_tmp = y * size + res._data.data();
                    VECTORIZE_LOOP
                    for (std::size_t x = 0; x < rhs._shape[0]; x++) {
                        const apy_limb_t* b = rhs._data.data() + rhs._itemsize * x;
                        apy_limb_t* dst = dst_tmp + res._itemsize * x;
                        complex_multiplication_1_1_2(dst, a, b);
                    }
                }
            } else {
                // Left operand fits in one limb, right operand uses two limbs.
                auto size = res._itemsize * rhs._shape[0];
                for (std::size_t y = 0; y < _shape[0]; y++) {
                    const apy_limb_t* a = _data.data() + _itemsize * y;
                    const auto dst_tmp = y * size + res._data.data();
                    VECTORIZE_LOOP
                    for (std::size_t x = 0; x < rhs._shape[0]; x++) {
                        const apy_limb_t* b = rhs._data.data() + rhs._itemsize * x;
                        apy_limb_t* dst = dst_tmp + res._itemsize * x;
                        complex_multiplication_1_2_2(dst, a, b);
                    }
                }
            }
        } else {
            APY_ASSERT(unsigned(rhs.bits()) <= APY_LIMB_SIZE_BITS);
            // Left operand uses two limbs, right operand fits in one limb.
            auto size = res._itemsize * rhs._shape[0];
            for (std::size_t y = 0; y < _shape[0]; y++) {
                const apy_limb_t* a = _data.data() + _itemsize * y;
                const auto dst_tmp = y * size + res._data.data();
                VECTORIZE_LOOP
                for (std::size_t x = 0; x < rhs._shape[0]; x++) {
                    const apy_limb_t* b = rhs._data.data() + rhs._itemsize * x;
                    apy_limb_t* dst = dst_tmp + res._itemsize * x;
                    complex_multiplication_1_2_2(dst, b, a);
                }
            }
        }
        return res; // early exit
    }

    //
    // General case: always works but is the slowest
    //
    // Scratch data:
    // * op1_abs:       _itemsize
    // * op2_abs:       rhs._itemsize
    // * prod_imm:      2 + _itemsize + rhs._itemsize
    std::size_t scratch_size = 2 + 2 * _itemsize + 2 * rhs._itemsize;
    ScratchVector<apy_limb_t, 64> scratch(scratch_size);
    auto op1_abs_begin = std::begin(scratch);
    auto op2_abs_begin = op1_abs_begin + _itemsize;
    auto prod_imm_begin = op2_abs_begin + rhs._itemsize;
    auto size = res._itemsize * rhs._shape[0];
    const std::size_t src1_limbs = _itemsize / 2;
    const std::size_t src2_limbs = rhs._itemsize / 2;
    auto a_abs = op1_abs_begin;
    auto b_abs = a_abs + src1_limbs;
    auto c_abs = op2_abs_begin;
    auto d_abs = c_abs + src2_limbs;
    auto prod_imm_0 = prod_imm_begin;
    auto prod_imm_1 = prod_imm_0 + src1_limbs + src2_limbs + 1;
    auto multiply = [&](auto src1_ge_src2) {
        for (std::size_t y = 0; y < _shape[0]; y++) {
            const apy_limb_t* src1_it = _data.data() + _itemsize * y;
            const auto dst_row = y * size + res._data.data();
            const apy_limb_t* src2_it = rhs._data.data();
            auto* dst = dst_row;
            for (std::size_t x = 0; x < rhs._shape[0]; x++) {
                complex_fixed_point_product<decltype(src1_ge_src2)::value>(
                    src1_it,
                    src2_it,
                    dst,
                    src1_limbs,
                    src2_limbs,
                    res._itemsize / 2,
                    a_abs,
                    b_abs,
                    c_abs,
                    d_abs,
                    prod_imm_0,
                    prod_imm_1
                );
                if (x + 1 < rhs._shape[0]) {
                    src2_it += rhs._itemsize;
                    dst += res._itemsize;
                }
            }
        }
    };
    if (src1_limbs >= src2_limbs) {
        multiply(std::true_type {});
    } else {
        multiply(std::false_type {});
    }

    return res;
}

// Evaluate the inner between two vectors. This method assumes that the shape of
// both `*this` and `rhs` are equally long. Anything else is undefined behaviour.
APyCFixed APyCFixedArray::checked_inner_product(
    const APyCFixedArray& rhs, std::optional<APyFixedAccumulatorOption> mode
) const
{
    int pad_bits = _shape[0] ? bit_width(_shape[0] - 1) : 0;
    int res_bits = 1 + bits() + rhs.bits() + pad_bits;
    int res_int_bits = 1 + int_bits() + rhs.int_bits() + pad_bits;
    if (mode.has_value()) {
        res_bits = mode->bits;
        res_int_bits = mode->int_bits;
    }

    APyCFixedArray res_arr({ 1 }, res_bits, res_int_bits);

    auto inner_product
        = ComplexFixedPointInnerProduct(spec(), rhs.spec(), res_arr.spec(), mode);

    inner_product(
        std::begin(_data),         // src1
        std::begin(rhs._data),     // src2
        std::begin(res_arr._data), // dst
        _nitems
    );

    APyCFixed res(res_bits, res_int_bits);
    std::copy(res_arr._data.begin(), res_arr._data.end(), res._data.begin());
    return res;
}

APyCFixed APyCFixedArray::checked_inner_product(
    const APyFixedArray& rhs, std::optional<APyFixedAccumulatorOption> mode
) const
{
    int pad_bits = _shape[0] ? bit_width(_shape[0] - 1) : 0;
    int res_bits = bits() + rhs.bits() + pad_bits;
    int res_int_bits = int_bits() + rhs.int_bits() + pad_bits;
    if (mode.has_value()) {
        res_bits = mode->bits;
        res_int_bits = mode->int_bits;
    }

    APyCFixedArray res_arr({ 1 }, res_bits, res_int_bits);
    auto inner_product
        = ComplexRealFixedPointInnerProduct(spec(), rhs.spec(), res_arr.spec(), mode);

    inner_product(
        std::begin(_data),         // src1
        std::begin(rhs._data),     // src2
        std::begin(res_arr._data), // dst
        _nitems
    );

    APyCFixed res(res_bits, res_int_bits);
    std::copy(res_arr._data.begin(), res_arr._data.end(), res._data.begin());
    return res;
}

// Evaluate the matrix product between two 2D matrices. This method assumes that the
// shape of `*this` and `rhs` have been checked to match a 2d matrix multiplication.
APyCFixedArray APyCFixedArray::checked_2d_matmul(
    const APyCFixedArray& rhs, std::optional<APyFixedAccumulatorOption> mode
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

    // Resulting number of bits
    std::size_t pad_bits = N ? bit_width(N - 1) : 0;
    std::size_t res_bits = 1 + bits() + rhs.bits() + pad_bits;
    std::size_t res_int_bits = 1 + int_bits() + rhs.int_bits() + pad_bits;
    if (mode.has_value()) {
        res_bits = mode->bits;
        res_int_bits = mode->int_bits;
    }

    const bool use_threadpool = is_mac_with_threadpool_justified(M * N * res_cols);
    const std::size_t n_threads = use_threadpool ? thread_pool.get_thread_count() : 1;

    // Resulting tensor
    APyCFixedArray res(res_shape, res_bits, res_int_bits);

    // Specialized inner product functor
    ComplexFixedPointInnerProduct inner_product(spec(), rhs.spec(), res.spec(), mode);
    ComplexFixedPointInnerProduct* inner_product_ptr = &inner_product;

    // RHS column cache
    const std::size_t limbs_per_col = 2 * bits_to_limbs(rhs._bits) * rhs._shape[0];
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
        std::vector<ComplexFixedPointInnerProduct> cache_inner_prod(
            n_threads, inner_product
        );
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

APyCFixedArray APyCFixedArray::checked_2d_matmul(
    const APyFixedArray& rhs, std::optional<APyFixedAccumulatorOption> mode
) const
{
    const std::size_t M = (_ndim > 1) ? _shape[0] : 1;
    const std::size_t N = (_ndim > 1) ? _shape[1] : _shape[0];
    const std::size_t res_cols = rhs._ndim > 1 ? rhs._shape[1] : 1;

    const std::vector<std::size_t> res_shape = (_ndim > 1 && rhs._ndim > 1)
        ? std::vector<std::size_t> { _shape[0], rhs._shape[1] }
        : std::vector<std::size_t> { _ndim > 1 ? _shape[0] : rhs._shape[1] };

    std::size_t pad_bits = N ? bit_width(N - 1) : 0;
    std::size_t res_bits = bits() + rhs.bits() + pad_bits;
    std::size_t res_int_bits = int_bits() + rhs.int_bits() + pad_bits;
    if (mode.has_value()) {
        res_bits = mode->bits;
        res_int_bits = mode->int_bits;
    }

    const bool use_threadpool = is_mac_with_threadpool_justified(M * N * res_cols);
    const std::size_t n_threads = use_threadpool ? thread_pool.get_thread_count() : 1;

    APyCFixedArray res(res_shape, res_bits, res_int_bits);

    ComplexRealFixedPointInnerProduct inner_product(
        spec(), rhs.spec(), res.spec(), mode
    );
    ComplexRealFixedPointInnerProduct* inner_product_ptr = &inner_product;

    const std::size_t limbs_per_col = rhs._shape[0] * bits_to_limbs(rhs.bits());
    std::vector<apy_limb_t> cache_col(n_threads * limbs_per_col);

    auto matmul_task = [&](std::size_t x) {
        const std::size_t thread_i = ThisThread::get_index().value_or(0);
        const auto current_col = std::begin(cache_col) + thread_i * limbs_per_col;
        auto&& current_inner_product = inner_product_ptr[thread_i];

        for (std::size_t row = 0; row < rhs._shape[0]; row++) {
            std::copy_n(
                rhs._data.begin() + (x + row * res_cols) * rhs._itemsize,
                rhs._itemsize,
                current_col + row * rhs._itemsize
            );
        }

        current_inner_product(
            std::begin(_data),                         // src1, A: [M x N]
            current_col,                               // src2, b: [N x 1]
            std::begin(res._data) + res._itemsize * x, // dst
            N,
            M,
            res_cols
        );
    };

    if (n_threads > 1) {
        std::vector<ComplexRealFixedPointInnerProduct> cache_inner_prod(
            n_threads, inner_product
        );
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

//! Perform a linear convolution with `other` using `mode`
APyCFixedArray APyCFixedArray::convolve(
    const APyCFixedArray& other, const ConvolutionMode conv_mode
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
    APyCFixedArray b_cpy = swap ? *this : other;
    multi_limb_reverse(std::begin(b_cpy._data), std::end(b_cpy._data), b_cpy._itemsize);

    // Let `a` be a pointer to the longer array, and let `b` be a pointer to the
    // reverse copy of the shorter array.
    const APyCFixedArray* a = swap ? &other : this;
    const APyCFixedArray* b = &b_cpy;

    // Get convolution properties from the convolution mode
    auto [len, n_left, n_right] = get_conv_lengths(conv_mode, a, b);

    // Compute resulting bit specification
    int pad_bits = b->_shape[0] ? bit_width(b->_shape[0] - 1) : 0;
    int res_bits = 1 + a->bits() + b->bits() + pad_bits;
    int res_int_bits = 1 + a->int_bits() + b->int_bits() + pad_bits;
    std::optional<APyFixedAccumulatorOption> acc = get_accumulator_mode_fixed();
    if (acc.has_value()) {
        res_bits = acc->bits;
        res_int_bits = acc->int_bits;
    }

    APyCFixedArray res({ len }, res_bits, res_int_bits);

    auto inner_product
        = ComplexFixedPointInnerProduct(a->spec(), b->spec(), res.spec(), acc);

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
