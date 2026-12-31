/*
 * APyTypes array base class, for sharing functionality between array types. All the
 * member functions of the APyType's arrays types I don't want to write twice...
 */

#ifndef _APYARRAY_H
#define _APYARRAY_H

#include "apybuffer.h"
#include "apytypes_common.h"
#include "apytypes_fwd.h"
#include "apytypes_util.h"
#include "array_utils.h"
#include "broadcast.h"
#include "fmt/format.h"

// Python object access through Nanobind
#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>      // nanobind::ndarray
#include <nanobind/stl/complex.h>  // std::complex (with nanobind support)
#include <nanobind/stl/optional.h> // std::optional (with nanobind support)
#include <nanobind/stl/string.h>   // std::string (with nanobind support)
#include <nanobind/stl/variant.h>  // std::variant (with nanobind support)
#include <nanobind/stl/vector.h>   // std::vector (with nanobind support)
namespace nb = nanobind;

#include <algorithm>   // std::min_element
#include <cassert>     // assert
#include <complex>     // std::complex
#include <cstddef>     // std::size_t
#include <functional>  // std::function, std::bind
#include <iterator>    // std::begin
#include <optional>    // std::optional
#include <set>         // std::set
#include <string>      // std::string
#include <string_view> // std::string_view
#include <type_traits> // std::is_same_v
#include <utility>     // std::in_place_type
#include <variant>     // std::variant

/*!
 * APyArray, base class for APyTypes array
 */
template <typename T, typename ARRAY_TYPE> class APyArray : public APyBuffer<T> {

public:
    using vector_type = typename APyBuffer<T>::vector_type;
    using vector_iterator = typename vector_type::iterator;
    using vector_const_iterator = typename vector_type::const_iterator;
    using APyBuffer<T>::_shape;
    using APyBuffer<T>::_ndim;
    using APyBuffer<T>::_data;
    using APyBuffer<T>::_itemsize;
    using APyBuffer<T>::_nitems;

public:
    //! Base constructor for creating a new `APyArray`
    APyArray(const std::vector<std::size_t>& shape, std::size_t itemsize = 1)
        : APyBuffer<T>(shape, itemsize)
    {
    }

    //! Construct an output array whose elements will all be overwritten.
    APyArray(
        APyBufferForOverwrite tag,
        const std::vector<std::size_t>& shape,
        std::size_t itemsize = 1
    )
        : APyBuffer<T>(tag, shape, itemsize)
    {
    }

    //! Constructor for stealing data
    APyArray(
        const std::vector<std::size_t>& shape, std::size_t itemsize, vector_type&& v
    )
        : APyBuffer<T>(shape, itemsize, std::move(v))
    {
    }

    //! Allocate a same-format result whose elements will all be written.
    ARRAY_TYPE create_array_for_overwrite(const std::vector<std::size_t>& shape) const
    {
        return ARRAY_TYPE(
            APyBufferForOverwrite {},
            shape,
            static_cast<const ARRAY_TYPE*>(this)->spec()
        );
    }

    /* ****************************************************************************** *
     * *                    `__getitem__` family of methods                         * *
     * ****************************************************************************** */

    //! Convert a possibly negative integer index `idx` to a positive one if used to
    //! index dimension `dim` of `*this`. Throws `std::out_of_range` if the index could
    //! not be converted or is out of range.
    std::size_t adjust_integer_index(
        std::ptrdiff_t idx, std::size_t dim, std::string_view func_name
    ) const
    {
        // Bounds checking
        if (idx >= std::ptrdiff_t(_shape[dim]) || idx < -std::ptrdiff_t(_shape[dim])) {
            std::string msg = fmt::format(
                "{}.{}: index {} is out of bounds for axis {} with size {}",
                ARRAY_TYPE::ARRAY_NAME,
                func_name,
                idx,
                dim,
                _shape[dim]
            );
            throw std::out_of_range(msg);
        }

        return idx < 0 ? idx + _shape[dim] : idx;
    }

    //! Compute the resulting shape when slicing `*this` with non-empty C++ tuple `key`.
    //! Calling this function requires that `key.size() <= _shape.size()`
    std::vector<std::size_t>
    compute_slice_shape(const std::vector<std::variant<nb::int_, nb::slice>>& key) const
    {
        APY_ASSERT(key.size() <= _shape.size());
        std::vector<std::size_t> shape;

        // Elements in the key tuple
        for (std::size_t i = 0; i < key.size(); i++) {
            if (std::holds_alternative<nb::int_>(key[i])) {
                continue;
            } else { /* std::hold_alternative<nb::slice>(key[i]) */
                auto&& slice = std::get<nb::slice>(key[i]);
                auto [_, __, ___, len] = slice.compute(_shape[i]);
                shape.push_back(len);
            }
        }

        // Any dimension in `*this` not referred to in `key` simply "come along"
        for (std::size_t i = key.size(); i < _shape.size(); i++) {
            shape.push_back(_shape[i]);
        }

        return shape;
    }

    //! Convert a `nb::tuple` of `nb::int_`, `nb::slice`, and `nb::ellipsis` to
    //! a `std::vector<std::variant<nb::int_, nb::slice>>`, resolving any ellipsis
    //! slicing.
    std::vector<std::variant<nb::int_, nb::slice>>
    resolve_python_tuple_slice(const nb::tuple& key, std::string_view func_name) const
    {
        if (key.size() > _ndim) {
            // The key tuple must have fewer elements than this array has number of
            // dimensions
            std::string msg = fmt::format(
                "{}.{}: key tuple size (={}) > ndim (={})",
                ARRAY_TYPE::ARRAY_NAME,
                func_name,
                key.size(),
                _ndim
            );
            throw nb::value_error(msg.c_str());
        }

        nb::int_ integer;
        nb::slice slice;
        nb::ellipsis ellipsis;
        bool ellipsis_found = false;
        std::vector<std::variant<nb::int_, nb::slice>> cpp_tuple;

        for (std::size_t i = 0; i < key.size(); i++) {
            const auto& tuple_element = key[i];
            if (nb::try_cast<nb::slice>(tuple_element, slice)) {
                cpp_tuple.emplace_back(std::in_place_type<nb::slice>, slice);
            } else if (nb::try_cast<nb::int_>(tuple_element, integer)) {
                cpp_tuple.emplace_back(std::in_place_type<nb::int_>, integer);
            } else if (nb::try_cast<nb::ellipsis>(tuple_element, ellipsis)) {
                if (ellipsis_found) {
                    // An ellipsis object has already been processed. Only a single
                    // ellipsis per tuple key is allowed
                    std::string msg = fmt::format(
                        "{}.{}: only one single ellipsis object allowed",
                        ARRAY_TYPE::ARRAY_NAME,
                        func_name
                    );
                    throw nb::value_error(msg.c_str());
                } else {
                    // Found first ellipsis, fill missing dimensions with full slices
                    ellipsis_found = true;
                    std::size_t n_fill = _ndim - key.size() + 1;
                    for (std::size_t j = 0; j < n_fill; j++) {
                        cpp_tuple.emplace_back(
                            std::in_place_type<nb::slice>, _shape[i + j]
                        );
                    }
                }
            } else {
                std::string msg = fmt::format(
                    "{}.{}: supported keys are `int`, `slice`, `ellipsis`, or a single "
                    "tuple thereof",
                    ARRAY_TYPE::ARRAY_NAME,
                    func_name
                );
                throw nb::value_error(msg.c_str());
            }
        }
        return cpp_tuple;
    }

    //! Return item from integer index
    std::variant<ARRAY_TYPE, scalar_variant_t<ARRAY_TYPE>>
    get_item_integer(std::ptrdiff_t idx) const
    {
        using SCALAR_TYPE = scalar_variant_t<ARRAY_TYPE>;
        using RESULT_TYPE = std::variant<ARRAY_TYPE, SCALAR_TYPE>;

        // Adjust a possibly negative index
        idx = adjust_integer_index(idx, 0, "__getitem__");

        if (_ndim == 1) {
            SCALAR_TYPE result = static_cast<const ARRAY_TYPE*>(this)->create_scalar();
            result.copy_n_from(std::begin(_data) + idx * _itemsize, _itemsize);
            return RESULT_TYPE(std::in_place_type<SCALAR_TYPE>, result);
        } else {
            // New shape contains all dimensions except the very first one
            auto new_shape
                = std::vector<std::size_t>(std::begin(_shape) + 1, std::end(_shape));

            // Element stride is the new shape folded over multiplication
            std::size_t element_stride = fold_shape(new_shape);

            ARRAY_TYPE result = create_array_for_overwrite(new_shape);
            auto src = std::begin(_data) + idx * _itemsize * element_stride;
            std::copy_n(src, _itemsize * element_stride, std::begin(result._data));
            return RESULT_TYPE(std::in_place_type<ARRAY_TYPE>, result);
        }
    }

    //! Working part of `get_item_tuple`, using recursive descent to copy items from
    //! `input_it` to `output_it`. Return the number of elements copied. Assumes that
    //! `dim < tuple.size()`.
    std::size_t get_item_tuple_recursive_descent(
        const std::vector<std::variant<nb::int_, nb::slice>>& tuple,
        const std::vector<std::size_t>& strides,
        typename vector_type::const_iterator input_it,
        typename vector_type::iterator output_it,
        std::size_t dim = 0
    ) const
    {
        auto&& element = tuple[dim];
        if (dim == tuple.size() - 1) {
            /*
             * Final dimension in the tuple slice of the recursive descent. Do the
             * actual copying of data.
             */
            if (std::holds_alternative<nb::int_>(element)) {
                auto idx = static_cast<std::ptrdiff_t>(std::get<nb::int_>(element));
                idx = adjust_integer_index(idx, dim, "__getitem__");
                auto src = input_it + _itemsize * idx * strides[dim];
                std::copy_n(src, _itemsize * strides[dim], output_it);
                return strides[dim];
            } else { /* std::holds_alternative<nb::slice>(element) */
                auto&& slice = std::get<nb::slice>(element);
                auto [start, stop, step, len] = slice.compute(_shape[dim]);
                std::size_t elements_copied = 0;
                if (step < 0) {
                    for (std::ptrdiff_t src_i = start; src_i > stop; src_i += step) {
                        auto src = input_it + _itemsize * src_i * strides[dim];
                        auto dst = output_it + _itemsize * elements_copied;
                        std::copy_n(src, _itemsize * strides[dim], dst);
                        elements_copied += strides[dim];
                    }
                } else { /* step >= 0 */
                    for (std::ptrdiff_t src_i = start; src_i < stop; src_i += step) {
                        auto src = input_it + _itemsize * src_i * strides[dim];
                        auto dst = output_it + _itemsize * elements_copied;
                        std::copy_n(src, _itemsize * strides[dim], dst);
                        elements_copied += strides[dim];
                    }
                }
                return elements_copied;
            }
        } else {
            /*
             * This is not yet the final dimension of the tuple slice in this recursive
             * descent. We need to go deeper...
             */
            if (std::holds_alternative<nb::int_>(element)) {
                auto idx = static_cast<std::ptrdiff_t>(std::get<nb::int_>(element));
                idx = adjust_integer_index(idx, dim, "__getitem__");
                return get_item_tuple_recursive_descent(
                    tuple,
                    strides,
                    input_it + _itemsize * idx * strides[dim],
                    output_it,
                    dim + 1
                );
            } else { /* std::holds_alternative<nb::slice>(tuple_element) */
                auto&& slice = std::get<nb::slice>(element);
                auto [start, stop, step, len] = slice.compute(_shape[dim]);
                std::size_t elements_copied = 0;
                if (step < 0) {
                    for (std::ptrdiff_t src_i = start; src_i > stop; src_i += step) {
                        elements_copied += get_item_tuple_recursive_descent(
                            tuple,
                            strides,
                            input_it + _itemsize * src_i * strides[dim],
                            output_it + _itemsize * elements_copied,
                            dim + 1
                        );
                    }
                } else { /* step >= 0 */
                    for (std::ptrdiff_t src_i = start; src_i < stop; src_i += step) {
                        elements_copied += get_item_tuple_recursive_descent(
                            tuple,
                            strides,
                            input_it + _itemsize * src_i * strides[dim],
                            output_it + _itemsize * elements_copied,
                            dim + 1
                        );
                    }
                }

                return elements_copied;
            }
        }
    }

    //! Return item(s) from a `std::vector` of `nb::int_` and `nb::slice`. Assumes
    //! that `tuple.size() <= _shape.size()`.
    std::variant<ARRAY_TYPE, scalar_variant_t<ARRAY_TYPE>>
    get_item_tuple(const std::vector<std::variant<nb::int_, nb::slice>>& tuple) const
    {
        APY_ASSERT(tuple.size() <= _shape.size());
        using SCALAR_TYPE = scalar_variant_t<ARRAY_TYPE>;
        using RESULT_TYPE = std::variant<ARRAY_TYPE, SCALAR_TYPE>;

        // Return everything on an empty tuple
        if (tuple.size() == 0) {
            ARRAY_TYPE result = *static_cast<const ARRAY_TYPE*>(this);
            return RESULT_TYPE(std::in_place_type<ARRAY_TYPE>, result);
        }

        // Compute the resulting shape
        std::vector<std::size_t> result_shape = compute_slice_shape(tuple);

        // Compute the stride of `*this`
        std::vector<std::size_t> strides = strides_from_shape(_shape);

        if (result_shape.size() == 0) {
            /*
             * The result is scalar
             */
            SCALAR_TYPE result = static_cast<const ARRAY_TYPE*>(this)->create_scalar();
            std::size_t item_idx = 0;
            for (std::size_t i = 0; i < tuple.size(); i++) {
                APY_ASSERT(std::holds_alternative<nb::int_>(tuple[i]));
                auto axis = static_cast<std::ptrdiff_t>(std::get<nb::int_>(tuple[i]));
                axis = adjust_integer_index(axis, i, "__getitem__");
                item_idx += strides[i] * axis;
            }
            result.copy_n_from(std::begin(_data) + item_idx * _itemsize, _itemsize);
            return RESULT_TYPE(std::in_place_type<SCALAR_TYPE>, result);
        } else {
            /*
             * The result is an array
             */
            ARRAY_TYPE result = create_array_for_overwrite(result_shape);

            // Perform the recursive descent of data-copying along each dimension
            get_item_tuple_recursive_descent(
                tuple, strides, std::cbegin(_data), std::begin(result._data)
            );

            return RESULT_TYPE(std::in_place_type<ARRAY_TYPE>, result);
        }
    }

    //! Return items from `*this` indexed by a boolean ndarray.
    std::variant<ARRAY_TYPE, scalar_variant_t<ARRAY_TYPE>>
    get_item_ndarray(const nb::ndarray<bool, nb::c_contig>& key) const
    {
        using SCALAR_TYPE = scalar_variant_t<ARRAY_TYPE>;
        using RESULT_TYPE = std::variant<ARRAY_TYPE, SCALAR_TYPE>;

        if (key.ndim() == 0) {
            std::string err_msg = fmt::format(
                "{}.__getitem__: boolean key ndim = 0", ARRAY_TYPE::ARRAY_NAME
            );
            throw nb::index_error(err_msg.c_str());
        } else if (key.ndim() > _ndim) {
            std::string err_msg = fmt::format(
                "{}.__getitem__: boolean key has too many dimensions for indexing; "
                "self.ndim: {}, key.ndim: {} ",
                ARRAY_TYPE::ARRAY_NAME,
                _ndim,
                key.ndim()
            );
            throw nb::index_error(err_msg.c_str());
        }

        for (std::size_t i = 0; i < key.ndim(); i++) {
            if (_shape[i] != key.shape(i)) {
                std::string err_msg = fmt::format(
                    "{}.__getitem__: boolean key did not match shape along axis {}; "
                    "self.shape[{}]: {}, key.shape[{}]: {}",
                    ARRAY_TYPE::ARRAY_NAME,
                    i,
                    i,
                    _shape[i],
                    i,
                    key.shape(i)
                );
                throw nb::index_error(err_msg.c_str());
            }
        }

        // Extract resulting ndim and chunk size. The chunk size is the number of
        // contiguous elements to copy for each `true` value in the slice array.
        std::size_t res_ndim = _ndim - key.ndim() + 1;
        std::size_t chunk_size
            = fold_shape(std::end(_shape) - res_ndim + 1, std::end(_shape));

        // Compute the resulting shape
        std::vector<std::size_t> res_shape(res_ndim);
        std::copy_n(std::end(_shape) - res_ndim, res_ndim, std::begin(res_shape));
        res_shape[0] = std::count(key.data(), key.data() + key.size(), true);

        // Copy elements into result
        ARRAY_TYPE res = create_array_for_overwrite(res_shape);
        std::size_t i_dst = 0;
        for (std::size_t i = 0; i < key.size(); i++) {
            if (key.data()[i]) {
                auto src = std::begin(_data) + i * chunk_size * _itemsize;
                auto dst = std::begin(res._data) + i_dst++ * chunk_size * _itemsize;
                std::copy_n(src, chunk_size * _itemsize, dst);
            }
        }

        // Slicing APyArray with boolean array always returns APyArray
        return RESULT_TYPE(std::in_place_type<ARRAY_TYPE>, res);
    }

    //! Python exported `__getitem__` function
    std::variant<ARRAY_TYPE, scalar_variant_t<ARRAY_TYPE>>
    get_item(const PyArrayKey_t& key_arg) const
    {
        using SCALAR_TYPE = scalar_variant_t<ARRAY_TYPE>;
        using RESULT_TYPE = std::variant<ARRAY_TYPE, SCALAR_TYPE>;

        if (std::holds_alternative<nb::int_>(key_arg)) {

            // Key is of integer type
            auto&& key = static_cast<std::ptrdiff_t>(std::get<nb::int_>(key_arg));
            return RESULT_TYPE(/* RVO from return type */ get_item_integer(key));

        } else if (std::holds_alternative<nb::slice>(key_arg)) {

            // Key is of slice type
            auto&& tuple = nb::make_tuple(std::get<nb::slice>(key_arg));
            auto&& key = resolve_python_tuple_slice(tuple, "__getitem__");
            return RESULT_TYPE(/* RVO from return type */ get_item_tuple(key));

        } else if (std::holds_alternative<nb::ellipsis>(key_arg)) {

            // Key is a single ellipsis, return a copy of `*this`
            return RESULT_TYPE(
                std::in_place_type<ARRAY_TYPE>, *static_cast<const ARRAY_TYPE*>(this)
            );

        } else if (std::holds_alternative<nb::ndarray<bool, nb::c_contig>>(key_arg)) {

            // Key is an ndarray of booleans
            auto&& key = std::get<nb::ndarray<bool, nb::c_contig>>(key_arg);
            return RESULT_TYPE(get_item_ndarray(key));

        } else { /* std::holds_alternative<nb::tuple>(key) */

            // Key is a tuple of slicing instructions
            using VARIANT = std::variant<nb::int_, nb::slice, nb::ellipsis>;
            using TUPLE_TYPE = nb::typed<nb::tuple, VARIANT, nb::ellipsis>;
            auto&& tuple = std::get<TUPLE_TYPE>(key_arg);
            auto&& key = resolve_python_tuple_slice(tuple, "__getitem__");
            return RESULT_TYPE(/* RVO from return type */ get_item_tuple(key));
        }
    }

    /* ****************************************************************************** *
     * *                    `__setitem__` family of methods                         * *
     * ****************************************************************************** */

    //! Working part of `set_item`, using recursive descent to copy items from
    //! `input_it` to `output_it`. Return the number of elements copied. Assumes that
    //! `dim < key.size()`.
    std::size_t set_item_recursive_descent(
        const std::vector<std::variant<nb::int_, nb::slice>>& key,
        const std::vector<std::size_t>& strides,
        typename vector_type::const_iterator input_it,
        typename vector_type::iterator output_it,
        std::size_t dim = 0
    )
    {
        auto&& element = key[dim];
        if (dim == key.size() - 1) {
            /*
             * Final dimension in the tuple key of the recursive descent. Do the
             * actual copying of data.
             */
            if (std::holds_alternative<nb::int_>(element)) {
                auto idx = static_cast<std::ptrdiff_t>(std::get<nb::int_>(element));
                idx = adjust_integer_index(idx, dim, "__setitem__");
                auto dst = output_it + _itemsize * strides[dim] * idx;
                std::copy_n(input_it, _itemsize * strides[dim], dst);
                return strides[dim];
            } else { /* std::holds_alternative<nb::slice>(element) */
                auto&& slice = std::get<nb::slice>(element);
                auto [start, stop, step, len] = slice.compute(_shape[dim]);
                std::size_t elements_copied = 0;
                if (step < 0) {
                    for (std::ptrdiff_t dst_i = start; dst_i > stop; dst_i += step) {
                        auto src = input_it + _itemsize * elements_copied;
                        auto dst = output_it + _itemsize * dst_i * strides[dim];
                        std::copy_n(src, _itemsize * strides[dim], dst);
                        elements_copied += strides[dim];
                    }
                } else { /* step >= 0 */
                    for (std::ptrdiff_t dst_i = start; dst_i < stop; dst_i += step) {
                        auto src = input_it + _itemsize * elements_copied;
                        auto dst = output_it + _itemsize * dst_i * strides[dim];
                        std::copy_n(src, _itemsize * strides[dim], dst);
                        elements_copied += strides[dim];
                    }
                }
                return elements_copied;
            }
        } else {
            /*
             * This is not yet the final dimension of the tuple slice in this recursive
             * descent. We need to go deeper...
             */
            if (std::holds_alternative<nb::int_>(element)) {
                auto idx = static_cast<std::ptrdiff_t>(std::get<nb::int_>(element));
                idx = adjust_integer_index(idx, dim, "__setitem__");
                return set_item_recursive_descent(
                    key,
                    strides,
                    input_it,
                    output_it + _itemsize * idx * strides[dim],
                    dim + 1
                );
            } else { /* std::holds_alternative<nb::slice>(tuple_element) */
                auto&& slice = std::get<nb::slice>(element);
                auto [start, stop, step, len] = slice.compute(_shape[dim]);
                std::size_t elements_copied = 0;
                if (step < 0) {
                    for (std::ptrdiff_t dst_i = start; dst_i > stop; dst_i += step) {
                        elements_copied += set_item_recursive_descent(
                            key,
                            strides,
                            input_it + _itemsize * elements_copied,
                            output_it + _itemsize * dst_i * strides[dim],
                            dim + 1
                        );
                    }
                } else { /* step >= 0 */
                    for (std::ptrdiff_t dst_i = start; dst_i < stop; dst_i += step) {
                        elements_copied += set_item_recursive_descent(
                            key,
                            strides,
                            input_it + _itemsize * elements_copied,
                            output_it + _itemsize * dst_i * strides[dim],
                            dim + 1
                        );
                    }
                }

                return elements_copied;
            }
        }
    }

    void set_item_from_array(
        const std::vector<std::variant<nb::int_, nb::slice>>& key, const ARRAY_TYPE& val
    )
    {
        APY_ASSERT(key.size() <= _shape.size());

        // Make sure that all bit specifiers in `*this` and `val` are equal.
        if (!static_cast<const ARRAY_TYPE*>(this)->is_same_spec(val)) {
            std::string error_msg = fmt::format(
                "{}.__setitem__: `val` has different bit specifiers than `self`",
                ARRAY_TYPE::ARRAY_NAME
            );
            throw nb::value_error(error_msg.c_str());
        }
        APY_ASSERT(_itemsize == val._itemsize);

        // Compute the slice shape
        std::vector<std::size_t> slice_shape = compute_slice_shape(key);
        if (!slice_shape.size()) {
            // `slice_shape` is empty *iff* integers are used to slice all dimensions
            slice_shape.push_back(1);
        }

        // Compute the stride of `*this`
        std::vector<std::size_t> strides = strides_from_shape(_shape);

        if (val._shape == slice_shape) {
            /*
             * Shape of value array and `*this` slice matches up exactly, simply copy
             * the data using recursive descent.
             */
            set_item_recursive_descent(
                key, strides, std::begin(val._data), std::begin(_data)
            );
        } else if (is_broadcastable(val._shape, slice_shape)) {
            /*
             * The value shape can be broadcast to the slice shape. Broadcast first, and
             * then copy the data using recursive descent.
             */
            ARRAY_TYPE val_broadcasted = create_array_for_overwrite(slice_shape);
            broadcast_data_copy(
                std::begin(val._data),             // src
                std::begin(val_broadcasted._data), // dst
                val._shape,                        // src_shape
                slice_shape,                       // dst_shape
                _itemsize                          // itemsize
            );
            set_item_recursive_descent(
                key, strides, std::begin(val_broadcasted._data), std::begin(_data)
            );
        } else {
            std::string error_msg = fmt::format(
                "{}.__setitem__: `val` shape not broadcastable to `key` slice",
                ARRAY_TYPE::ARRAY_NAME
            );
            throw nb::value_error(error_msg.c_str());
        }
    }

    void set_item_from_scalar(
        const std::vector<std::variant<nb::int_, nb::slice>>& key,
        const scalar_variant_t<ARRAY_TYPE>& val
    )
    {
        // Make sure that all bit specifiers in `*this` and `val` are equal.
        if (!static_cast<const ARRAY_TYPE*>(this)->is_same_spec(val)) {
            std::string error_msg = fmt::format(
                "{}.__setitem__: `val` has different bit specifiers than `self`",
                ARRAY_TYPE::ARRAY_NAME
            );
            throw nb::value_error(error_msg.c_str());
        }

        // Make an array out of the scalar and set item from there
        ARRAY_TYPE array_val = create_array_for_overwrite({ 1 });
        val.copy_n_to(std::begin(array_val._data), _itemsize);
        set_item_from_array(key, array_val);
    }

    //! Set items in `*this` indexed by a boolean ndarray. This function assumes that
    //! both `key` is of appropriate shapes to perform the assignment
    void set_item_ndarray_from_scalar(
        const nb::ndarray<bool, nb::c_contig>& key,
        const scalar_variant_t<ARRAY_TYPE>& val
    )
    {
        // Make sure that all bit specifiers in `*this` and `val` are equal.
        if (!static_cast<const ARRAY_TYPE*>(this)->is_same_spec(val)) {
            std::string error_msg = fmt::format(
                "{}.__setitem__: `val` has different bit specifiers than `self`",
                ARRAY_TYPE::ARRAY_NAME
            );
            throw nb::value_error(error_msg.c_str());
        }

        // Extract resulting ndim and chunk size. The chunk size is the number of
        // contiguous elements to copy for each `true` value in the slice array.
        std::size_t res_ndim = _ndim - key.ndim() + 1;
        std::size_t chunk_size
            = fold_shape(std::end(_shape) - res_ndim + 1, std::end(_shape));

        // Set values in `*this` array
        for (std::size_t i = 0; i < key.size(); i++) {
            if (key.data()[i]) {
                for (std::size_t j = 0; j < chunk_size; j++) {
                    std::size_t offset = i * chunk_size * _itemsize + j * _itemsize;
                    val.copy_n_to(std::begin(_data) + offset, _itemsize);
                }
            }
        }
    }

    //! Set items in `*this` indexed by a boolean ndarray. This function assumes that
    //! both `key` and `val` are of appropriate shapes to perform the assignment
    void set_item_ndarray_from_array(
        const nb::ndarray<bool, nb::c_contig>& key, const ARRAY_TYPE& val
    )
    {
        // Make sure that all bit specifiers in `*this` and `val` are equal.
        if (!static_cast<const ARRAY_TYPE*>(this)->is_same_spec(val)) {
            std::string err_msg = fmt::format(
                "{}.__setitem__: `val` has different bit specifiers than `self`",
                ARRAY_TYPE::ARRAY_NAME
            );
            throw nb::value_error(err_msg.c_str());
        }
        APY_ASSERT(_itemsize == val._itemsize);
        APY_ASSERT(_shape.size() > 0);
        APY_ASSERT(val._shape.size() > 0);

        // Compute the slice `ndim`
        std::size_t slice_ndim = _ndim - key.ndim() + 1;
        if (slice_ndim == 1 && val._ndim > 1) {
            // Special case for Numpy slicing compatibility. Only when the slice ndim is
            // one and `val` ndim is greater than one, do we throw a `TypeError` here.
            // If the slice ndim is greater than one, we might first need to squeeze of
            // dimensions of `val` before determening success or failure.
            std::string err_msg = fmt::format(
                "{}.__setitem__: ndarray boolean slicing requires 1-dimensional input, "
                "but input has {} dimensions",
                ARRAY_TYPE::ARRAY_NAME,
                val._ndim
            );
            throw nb::type_error(err_msg.c_str());
        }

        // Count of number of `true` values of the key array
        std::size_t n_true = std::count(key.data(), key.data() + key.size(), true);

        // Compute the slice shape
        std::vector<std::size_t> slice_shape(slice_ndim);
        slice_shape[0] = std::max(n_true, std::size_t(1));
        std::size_t ndim_cpy = slice_ndim - 1;
        std::copy_n(std::end(_shape) - ndim_cpy, ndim_cpy, std::begin(slice_shape) + 1);

        // The chunk size, i.e., the number of elements to copy for each `true` value in
        // the slice array
        std::size_t n_chunk = fold_shape(std::end(_shape) - ndim_cpy, std::end(_shape));

        // Start and sentinel iterator pair of `*this` shape squeezed off leading ones
        auto squeeze_end = std::end(val._shape);
        auto squeeze_begin = std::find_if(
            std::begin(val._shape), std::end(val._shape) - 1, [](auto dim) {
                return dim != 1;
            }
        );

        bool is_squeezed_shape_equal = std::equal(
            std::begin(slice_shape), std::end(slice_shape), squeeze_begin, squeeze_end
        );
        if (val._shape == slice_shape || is_squeezed_shape_equal) {
            // The slice exactly matches the shape of `val`. Simply copy the data
            std::size_t slice_i = 0;
            for (std::size_t i = 0; i < key.size(); i++) {
                if (key.data()[i]) {
                    auto src = std::begin(val._data) + slice_i++ * n_chunk * _itemsize;
                    auto dst = std::begin(_data) + i * n_chunk * _itemsize;
                    std::copy_n(src, n_chunk * _itemsize, dst);
                }
            }
            return;
        }

        // Create vector of the squeezed `val` shape
        std::vector<std::size_t> squeeze_shape(squeeze_begin, squeeze_end);

        if (is_broadcastable(squeeze_shape, slice_shape)) {
            // The elements of `val` can be broadcast to match the slice
            auto broadcast = APyBuffer<T>::make_vector_for_overwrite(
                _itemsize * n_chunk * slice_shape[0]
            );
            broadcast_data_copy(
                std::begin(val._data), // src
                std::begin(broadcast), // dst
                squeeze_shape,         // src_shape
                slice_shape,           // dst_shape
                _itemsize              // itemsize
            );
            std::size_t slice_i = 0;
            for (std::size_t i = 0; i < key.size(); i++) {
                if (key.data()[i]) {
                    auto src = std::begin(broadcast) + slice_i++ * n_chunk * _itemsize;
                    auto dst = std::begin(_data) + i * n_chunk * _itemsize;
                    std::copy_n(src, n_chunk * _itemsize, dst);
                }
            }
            return;
        }

        // The shape of `val` is not compatible with the slice shape
        std::string err_msg = fmt::format(
            "{}.__setitem__: shape mismatch; value array of shape {} can not be "
            "broadcast to the required index slice shape {}",
            ARRAY_TYPE::ARRAY_NAME,
            tuple_string_from_vec(val._shape),
            tuple_string_from_vec(slice_shape)
        );
        throw nb::value_error(err_msg.c_str());
    }

    using set_item_value_t = std::conditional_t<
        std::is_same_v<scalar_variant_t<ARRAY_TYPE>, APyCFixed>
            || std::is_same_v<scalar_variant_t<ARRAY_TYPE>, APyCFloat>,
        std::variant<
            ARRAY_TYPE,
            scalar_variant_t<ARRAY_TYPE>,
            nb::int_,
            nb::float_,
            std::complex<double>>,
        std::variant<ARRAY_TYPE, scalar_variant_t<ARRAY_TYPE>, nb::int_, nb::float_>>;

    //! Set items in `*this` indexed by a boolean ndarray.
    void set_item_ndarray(
        const nb::ndarray<bool, nb::c_contig>& key, const set_item_value_t& val
    )
    {
        if (key.ndim() == 0) {
            std::string err_msg = fmt::format(
                "{}.__setitem__: boolean key ndim = 0", ARRAY_TYPE::ARRAY_NAME
            );
            throw nb::index_error(err_msg.c_str());
        } else if (key.ndim() > _ndim) {
            std::string err_msg = fmt::format(
                "{}.__setitem__: boolean key has too many dimensions for indexing; "
                "self.ndim: {}, key.ndim: {} ",
                ARRAY_TYPE::ARRAY_NAME,
                _ndim,
                key.ndim()
            );
            throw nb::index_error(err_msg.c_str());
        }

        for (std::size_t i = 0; i < key.ndim(); i++) {
            if (_shape[i] != key.shape(i)) {
                std::string err_msg = fmt::format(
                    "{}.__setitem__: boolean key did not match shape along axis {}; "
                    "self.shape[{}]: {}, key.shape[{}]: {}",
                    ARRAY_TYPE::ARRAY_NAME,
                    i,
                    i,
                    _shape[i],
                    i,
                    key.shape(i)
                );
                throw nb::index_error(err_msg.c_str());
            }
        }

        if (std::holds_alternative<scalar_variant_t<ARRAY_TYPE>>(val)) {
            auto&& scalar = std::get<scalar_variant_t<ARRAY_TYPE>>(val);
            set_item_ndarray_from_scalar(key, scalar);
        } else { /* std::holds_alternative<ARRAY_TYPE>(val) */
            auto&& array = std::get<ARRAY_TYPE>(val);
            set_item_ndarray_from_array(key, array);
        }
    }

    //! Python exported `__setitem__` method for APyArrays
    void set_item(const PyArrayKey_t& key, const set_item_value_t& val)
    {
        using SCALAR_TYPE = scalar_variant_t<ARRAY_TYPE>;
        constexpr bool is_complex = std::is_same_v<SCALAR_TYPE, APyCFixed>
            || std::is_same_v<SCALAR_TYPE, APyCFloat>;
        bool is_number = std::holds_alternative<nb::int_>(val)
            || std::holds_alternative<nb::float_>(val);
        if constexpr (is_complex) {
            is_number = is_number || std::holds_alternative<std::complex<double>>(val);
        }
        if (is_number) {
            nb::object number;
            if (std::holds_alternative<nb::int_>(val)) {
                number = std::get<nb::int_>(val);
            } else if (std::holds_alternative<nb::float_>(val)) {
                number = std::get<nb::float_>(val);
            } else if constexpr (is_complex) {
                number = nb::cast(std::get<std::complex<double>>(val));
            }
            SCALAR_TYPE spec = static_cast<const ARRAY_TYPE*>(this)->create_scalar();
            SCALAR_TYPE scalar = [&]() {
                if constexpr (
                    std::is_same_v<SCALAR_TYPE, APyFixed>
                    || std::is_same_v<SCALAR_TYPE, APyCFixed>
                ) {
                    return SCALAR_TYPE::from_number(
                        number, spec.int_bits(), spec.frac_bits()
                    );
                } else {
                    return SCALAR_TYPE::from_number(
                        number,
                        spec.get_exp_bits(),
                        spec.get_man_bits(),
                        spec.get_bias()
                    );
                }
            }();
            set_item(key, scalar);
            return;
        }

        if (std::holds_alternative<nb::ndarray<bool, nb::c_contig>>(key)) {
            auto&& bool_key = std::get<nb::ndarray<bool, nb::c_contig>>(key);
            set_item_ndarray(bool_key, val);
            return; // early exit
        }

        // Convert the variant of Python objects into a tuple of keys
        nb::tuple python_tuple_key;
        if (std::holds_alternative<nb::int_>(key)) {
            python_tuple_key = nb::make_tuple(std::get<nb::int_>(key));
        } else if (std::holds_alternative<nb::slice>(key)) {
            python_tuple_key = nb::make_tuple(std::get<nb::slice>(key));
        } else if (std::holds_alternative<nb::ellipsis>(key)) {
            python_tuple_key = nb::make_tuple(std::get<nb::ellipsis>(key));
        } else { /* std::holds_alternative<PyArrayKeyTuple_t>(key) */
            python_tuple_key = std::get<PyArrayKeyTuple_t>(key);
        }

        // Resolve the tuple of ellipsis objects and flatten to `std::vector` key
        auto&& cpp_key = resolve_python_tuple_slice(python_tuple_key, "__setitem__");

        if (std::holds_alternative<SCALAR_TYPE>(val)) {
            set_item_from_scalar(cpp_key, std::get<SCALAR_TYPE>(val));
        } else { /* (std::holds_alternative<ARRAY_TYPE>(val)) */
            set_item_from_array(cpp_key, std::get<ARRAY_TYPE>(val));
        }
    }

    /* ****************************************************************************** *
     * *                     `broadcast` family of methods                          * *
     * ****************************************************************************** */

    //! Broadcast `*this` array to `shape`. Throws `nb::value_error` if `*this` shape is
    //! incompatible with `shape`.
    ARRAY_TYPE broadcast_to(const std::vector<std::size_t>& shape) const
    {
        if (!is_broadcastable(_shape, shape)) {
            std::string error_msg = fmt::format(
                "Operands could not be broadcast together with shapes: {}, {}",
                tuple_string_from_vec(_shape),
                tuple_string_from_vec(shape)
            );
            throw nb::value_error(error_msg.c_str());
        }

        ARRAY_TYPE result = create_array_for_overwrite(shape);
        broadcast_data_copy(
            _data.begin(), result._data.begin(), _shape, shape, _itemsize
        );
        return result;
    }

    //! Python exported `broadcast_to` method
    ARRAY_TYPE broadcast_to_python(const PyShapeParam_t& python_shape) const
    {
        return broadcast_to(cpp_shape_from_python_shape_like(python_shape));
    }

    template <typename OTHER_ARRAY_TYPE>
    std::vector<std::size_t> binary_broadcast_shape(
        const OTHER_ARRAY_TYPE& rhs, std::string_view exception_bin_op_name
    ) const
    {
        auto new_shape = smallest_broadcastable_shape(_shape, rhs._shape);
        if (new_shape.size() == 0) {
            throw std::length_error(
                fmt::format(
                    "{}.{}: shape mismatch, lhs.shape={}, rhs.shape={}",
                    ARRAY_TYPE::ARRAY_NAME,
                    exception_bin_op_name,
                    tuple_string_from_vec(_shape),
                    tuple_string_from_vec(rhs._shape)
                )
            );
        }

        return new_shape;
    }

    //! Call a kernel on each output row, without expanding either input.
    template <typename OTHER_ARRAY_TYPE, typename RowOp>
    void broadcast_rows(const OTHER_ARRAY_TYPE& rhs, ARRAY_TYPE& result, RowOp op) const
    {
        const auto& shape = result._shape;
        const BroadcastStrides lhs_strides(_shape, shape.size());
        const BroadcastStrides rhs_strides(rhs._shape, shape.size());
        const auto cols = shape.back();
        for (std::size_t row = 0; row < result._nitems / cols; ++row) {
            op(this->data() + lhs_strides.row_offset(row, shape) * _itemsize,
               rhs.data() + rhs_strides.row_offset(row, shape) * rhs._itemsize,
               result.data() + row * cols * result._itemsize,
               cols,
               lhs_strides.inner(),
               rhs_strides.inner());
        }
    }

    template <typename OTHER_ARRAY_TYPE, typename Op>
    void broadcast_scalars(const OTHER_ARRAY_TYPE& rhs, ARRAY_TYPE& result, Op op) const
    {
        auto a = static_cast<const ARRAY_TYPE*>(this)->create_scalar();
        auto b = rhs.create_scalar();
        broadcast_rows(
            rhs,
            result,
            [&](auto lhs, auto right, auto dst, auto n, auto lhs_inc, auto rhs_inc) {
                if (!lhs_inc) {
                    a.copy_n_from(lhs, _itemsize);
                }
                if (!rhs_inc) {
                    b.copy_n_from(right, rhs._itemsize);
                }
                for (std::size_t i = 0; i < n; ++i) {
                    if (lhs_inc) {
                        a.copy_n_from(lhs + i * _itemsize, _itemsize);
                    }
                    if (rhs_inc) {
                        b.copy_n_from(right + i * rhs._itemsize, rhs._itemsize);
                    }
                    op(a, b).copy_n_to(dst + i * result._itemsize, result._itemsize);
                }
            }
        );
    }

    template <typename Op, typename OTHER_ARRAY_TYPE>
    ARRAY_TYPE broadcast_fixed(
        const OTHER_ARRAY_TYPE& rhs, std::string_view name, int bits, int int_bits
    ) const
    {
        ARRAY_TYPE result(
            APyBufferForOverwrite {},
            binary_broadcast_shape(rhs, name),
            { bits, int_bits }
        );
        if constexpr (
            std::is_same_v<Op, std::plus<>> || std::is_same_v<Op, std::minus<>>
            || std::is_same_v<Op, std::bit_and<>> || std::is_same_v<Op, std::bit_or<>>
            || std::is_same_v<Op, std::bit_xor<>>
        ) {
            if (unsigned(bits) <= APY_LIMB_SIZE_BITS) {
                constexpr std::size_t components
                    = std::is_same_v<ARRAY_TYPE, APyFixedArray> ? 1 : 2;
                const auto lhs_shift = result.frac_bits()
                    - static_cast<const ARRAY_TYPE*>(this)->frac_bits();
                const auto rhs_shift = result.frac_bits() - rhs.frac_bits();
                broadcast_rows(
                    rhs,
                    result,
                    [&](auto lhs,
                        auto right,
                        auto dst,
                        auto n,
                        auto lhs_inc,
                        auto rhs_inc) {
                        for (std::size_t i = 0; i < n; ++i) {
                            for (std::size_t c = 0; c < components; ++c) {
                                dst[i * components + c] = Op {}(
                                    lhs[i * lhs_inc * components + c] << lhs_shift,
                                    right[i * rhs_inc * components + c] << rhs_shift
                                );
                            }
                        }
                    }
                );
                return result;
            }
        }
        broadcast_scalars(rhs, result, Op {});
        return result;
    }

    template <class Op>
    ARRAY_TYPE bitwise_fixed(const ARRAY_TYPE& rhs, std::string_view name) const
    {
        const auto& lhs = *static_cast<const ARRAY_TYPE*>(this);
        if (_shape == rhs._shape && lhs.is_same_spec(rhs)) {
            auto result = lhs.create_array_for_overwrite(_shape);
            std::transform(
                _data.begin(),
                _data.end(),
                rhs._data.begin(),
                result._data.begin(),
                Op {}
            );
            return result;
        }
        const auto [bits, int_bits] = aligned_fixed_spec<Op>(lhs.spec(), rhs.spec());
        return broadcast_fixed<Op>(rhs, name, bits, int_bits);
    }

    template <
        template <std::size_t, std::size_t, std::size_t> class Kernel,
        std::size_t Components = 1>
    ARRAY_TYPE broadcast_float(const ARRAY_TYPE& rhs, std::string_view name) const
    {
        const auto lhs_spec = static_cast<const ARRAY_TYPE*>(this)->spec();
        const auto rhs_spec = rhs.spec();
        const auto exp_bits = std::max(lhs_spec.exp_bits, rhs_spec.exp_bits);
        ARRAY_TYPE result(
            APyBufferForOverwrite {},
            binary_broadcast_shape(rhs, name),
            { exp_bits,
              std::max(lhs_spec.man_bits, rhs_spec.man_bits),
              calc_bias(exp_bits, lhs_spec, rhs_spec) }
        );
        const auto qntz = get_float_quantization_mode();
        auto run = [&](const auto& kernel) {
            broadcast_rows(
                rhs,
                result,
                [&](auto lhs,
                    auto right,
                    auto dst,
                    auto n,
                    [[maybe_unused]] auto lhs_inc,
                    [[maybe_unused]] auto rhs_inc) {
                    if constexpr (Components > 1) {
                        // Complex add/sub must round real then imaginary, even when
                        // one of the interleaved pairs repeats (stochastic modes).
                        if (!lhs_inc || !rhs_inc) {
                            for (std::size_t i = 0; i < n; ++i) {
                                kernel(
                                    lhs + i * Components * lhs_inc,
                                    right + i * Components * rhs_inc,
                                    dst + i * Components,
                                    Components
                                );
                            }
                            return;
                        }
                    }
                    kernel(lhs, right, dst, n * Components);
                }
            );
        };
        if (Components == 1 && _shape.back() == 1) {
            run(Kernel<0, 1, 1>(lhs_spec, rhs_spec, result.spec(), qntz));
        } else if (Components == 1 && rhs._shape.back() == 1) {
            run(Kernel<1, 0, 1>(lhs_spec, rhs_spec, result.spec(), qntz));
        } else {
            run(Kernel<1, 1, 1>(lhs_spec, rhs_spec, result.spec(), qntz));
        }
        return result;
    }

    /* ****************************************************************************** *
     * *                     `reshape` family of methods                            * *
     * ****************************************************************************** */

    //! Attempt to reshape `*this` into `new_shape`, resolving any -1 dimension. Returns
    //! the resolved new shape on success.
    //! Allows both nb::tuple and std::vector<std::size_t>.
    template <typename V> std::vector<std::size_t> try_reshape(const V& new_shape) const
    {
        std::vector<std::size_t> new_shape_vec;
        std::size_t index = 0;
        std::size_t reshape_size = 1;
        std::size_t neg_one_count = 0;
        std::ptrdiff_t neg_one_pos = -1;
        for (auto it = new_shape.begin(); it != new_shape.end(); ++it, ++index) {
            std::ptrdiff_t current_value;
            if constexpr (std::is_same<V, nb::tuple>::value) {
                current_value = nb::cast<std::ptrdiff_t>(*it);
            } else {
                current_value = static_cast<std::ptrdiff_t>(*it);
            }

            if (current_value == -1) {
                neg_one_count++;
                neg_one_pos = index;        // store the position of -1
                new_shape_vec.push_back(1); // temporarily push 1, replaced later
            } else if (current_value < -1) {
                std::string error_msg = fmt::format(
                    "{}.reshape: array dimensions must be greater than or equal to -1",
                    ARRAY_TYPE::ARRAY_NAME
                );
                throw nb::value_error(error_msg.c_str());
            } else {
                std::size_t c_size_t;
                if constexpr (std::is_same<V, nb::tuple>::value) {
                    c_size_t = nb::cast<std::size_t>(*it);
                } else {
                    c_size_t = static_cast<std::size_t>(*it);
                }
                new_shape_vec.push_back(c_size_t);
                reshape_size *= c_size_t;
            }
        }

        if (neg_one_count > 1) {
            std::string error_msg = fmt::format(
                "{}.reshape: only one dimension can be -1", ARRAY_TYPE::ARRAY_NAME
            );
            throw nb::value_error(error_msg.c_str());
        }

        if (neg_one_count == 1) {
            if (_nitems % reshape_size != 0) {
                std::string error_msg = fmt::format(
                    "{}.reshape: the size of target array must be unchanged and "
                    "divisible by the known dimensions",
                    ARRAY_TYPE::ARRAY_NAME
                );
                throw nb::value_error(error_msg.c_str());
            }
            new_shape_vec[neg_one_pos] = _nitems / reshape_size;
        }

        std::size_t reshape_elem_count = fold_shape(new_shape_vec);

        // Validate if total elements match the original array
        if (_nitems != reshape_elem_count) {
            std::string error_msg = fmt::format(
                "{}.reshape: target array number of elements does not match the "
                "original array",
                ARRAY_TYPE::ARRAY_NAME
            );
            throw nb::value_error(error_msg.c_str());
        }

        return new_shape_vec;
    }

    //! Return a copy of `*this`, reshaped to `shape`. The returned array will have
    //! exactly the same data as `*this` but with another shape.
    ARRAY_TYPE reshape(const nb::tuple& shape) const
    {
        std::vector<std::size_t> cpp_shape = try_reshape(shape);
        ARRAY_TYPE result = create_array_for_overwrite(cpp_shape);
        std::copy_n(_data.begin(), _data.size(), result._data.begin());

        return result;
    }

    //! Python exported `reshape` method
    ARRAY_TYPE
    python_reshape(const PyShapeParam_t& shape) const
    {
        if (std::holds_alternative<nb::int_>(shape)) {
            return reshape(nb::make_tuple(std::get<nb::int_>(shape)));
        } else { /* std::holds_alternative<PyShapeTuple_t>(shape) */
            return reshape(std::get<PyShapeTuple_t>(shape));
        }
    }

    //! Python exported `flatten` method
    ARRAY_TYPE flatten() const
    {
        // Reuse the reshape function to flatten the array
        return reshape(nb::make_tuple(-1));
    }

    //! Python exported `ravel` method
    ARRAY_TYPE ravel() const { return flatten(); }

protected:
    //! Transpose in tiles so source and destination rows stay in cache together.
    template <class Transform>
    void transpose_2d_into(ARRAY_TYPE& result, Transform transform) const
    {
        const auto rows = _shape[0];
        const auto cols = _shape[1];
        if (!_nitems) {
            return;
        }
        constexpr std::size_t tile = 16;
        for (std::size_t row = 0; row < rows; row += tile) {
            for (std::size_t col = 0; col < cols; col += tile) {
                const auto row_end = std::min(row + tile, rows);
                const auto col_end = std::min(col + tile, cols);
                for (auto y = row; y < row_end; ++y) {
                    for (auto x = col; x < col_end; ++x) {
                        transform(
                            _data.data() + (y * cols + x) * _itemsize,
                            result._data.data() + (x * rows + y) * result._itemsize
                        );
                    }
                }
            }
        }
    }

public:
    //! Python exported `transpose` method.
    ARRAY_TYPE transpose(std::optional<PyShapeTuple_t> axes = std::nullopt) const
    {
        switch (_ndim) {
        case 0:
        case 1:
            // Behave like NumPy, simply return `*this` if single dimensional
            return *static_cast<const ARRAY_TYPE*>(this);
        case 2: {
            // Optimized code for `_ndim` == 2
            ARRAY_TYPE result = create_array_for_overwrite(_shape);
            std::reverse(result._shape.begin(), result._shape.end());
            for (std::size_t y = 0; y < _shape[0]; y++) {
                for (std::size_t x = 0; x < _shape[1]; x++) {
                    std::copy_n(
                        _data.begin() + (y * _shape[1] + x) * _itemsize,       // src
                        _itemsize,                                             // limbs
                        result._data.begin() + (x * _shape[0] + y) * _itemsize // dst
                    );
                }
            }
            return result;
        }

        default: {
            std::vector<std::size_t> new_axis(_ndim);

            if (axes.has_value()) {
                const PyShapeTuple_t& axis_variant = axes.value();
                new_axis = get_normalized_axes(axis_variant, _ndim);
                if (new_axis.size() != _ndim) {
                    throw nb::value_error("Axes don't match array");
                }
            } else {
                // reverse the order of axes by default
                std::iota(new_axis.begin(), new_axis.end(), 0);
                std::reverse(new_axis.begin(), new_axis.end());
            }

            std::vector<std::size_t> new_shape(_ndim);
            for (std::size_t i = 0; i < _ndim; ++i) {
                new_shape[i] = _shape[new_axis[i]];
            }

            ARRAY_TYPE result = create_array_for_overwrite(new_shape);
            transpose_axes_and_copy_data(
                _data.begin(), result._data.begin(), _shape, new_axis, _itemsize
            );
            return result;
        }
        }
    }

    //! Python exported `squeeze` method
    ARRAY_TYPE squeeze(
        std::optional<
            std::variant<nb::int_, nb::typed<nb::tuple, std::size_t, nb::ellipsis>>>
            axis
    ) const
    {
        using nb_typed_tuple = nb::typed<nb::tuple, std::size_t, nb::ellipsis>;
        std::vector<std::size_t> shape = _shape;
        std::set<std::ptrdiff_t> axis_set;
        if (axis.has_value()) {
            // Given an int or tuple of ints, remove the specified dimensions if their
            // size is one. Else throw an error.
            auto ax = *axis;
            nb::tuple axis_tuple;

            if (std::holds_alternative<nb_typed_tuple>(ax)) {
                axis_tuple = std::get<nb_typed_tuple>(ax);
            } else if (std::holds_alternative<nb::int_>(ax)) {
                std::ptrdiff_t axis = std::ptrdiff_t(std::get<nb::int_>(ax));
                axis_tuple = nb::make_tuple(axis);
            }
            for (auto ptr = axis_tuple.begin(); ptr != axis_tuple.end(); ptr++) {
                std::ptrdiff_t axis_n = std::ptrdiff_t(nanobind::cast<nb::int_>(*ptr));
                if (axis_n >= std::ptrdiff_t(shape.size())) {
                    std::string error_msg = fmt::format(
                        "{}.squeeze: specified axis larger than number of array "
                        "dimensions",
                        ARRAY_TYPE::ARRAY_NAME
                    );
                    throw nb::index_error(error_msg.c_str());
                }
                axis_set.insert(axis_n);
            }
            std::ptrdiff_t cnt = 0;
            auto predicate = [&](std::size_t dim) {
                if (axis_set.find(cnt) != axis_set.end() && dim != 1) {
                    std::string error_msg = fmt::format(
                        "{}.squeeze: cannot squeeze non-one dimensions",
                        ARRAY_TYPE::ARRAY_NAME
                    );
                    throw nb::value_error(error_msg.c_str());
                }
                return axis_set.find(cnt++) != axis_set.end() && dim == 1;
            };
            shape.erase(
                std::remove_if(shape.begin(), shape.end(), predicate), shape.end()
            );
        } else {
            // Given no specified axis, remove all dimensions of size one.
            auto predicate = [](std::size_t dim) { return dim == 1; };
            shape.erase(
                std::remove_if(shape.begin(), shape.end(), predicate), shape.end()
            );
        }

        // Don't squeeze all dimensions...
        if (shape.size() == 0) {
            shape = { 1 };
        }

        // Create resulting array and copy the data
        ARRAY_TYPE result = create_array_for_overwrite(shape);
        std::copy_n(_data.begin(), _data.size(), result._data.begin());
        return result;
    }

    //! Python exported `swapaxes` method
    ARRAY_TYPE swapaxes(nb::int_ axis1, nb::int_ axis2) const
    {
        std::size_t _axis1 = get_normalized_axes(axis1, _ndim).front();
        std::size_t _axis2 = get_normalized_axes(axis2, _ndim).front();

        std::vector<std::size_t> new_axis(_ndim);
        std::iota(new_axis.begin(), new_axis.end(), 0);

        // Swap the specified axes
        std::swap(new_axis[_axis1], new_axis[_axis2]);

        std::vector<std::size_t> shape(_ndim);
        for (std::size_t i = 0; i < _ndim; ++i) {
            shape[i] = _shape[new_axis[i]];
        }

        ARRAY_TYPE result = create_array_for_overwrite(shape);
        transpose_axes_and_copy_data(
            std::begin(_data), std::begin(result._data), _shape, new_axis, _itemsize
        );
        return result;
    }

    /* ****************************************************************************** *
     * *                 Static creation methods for common tensors                 * *
     * ****************************************************************************** */

    //! Create a tensor of `shape` and fill all elements using `fill_value`
    static ARRAY_TYPE
    full(const PyShapeParam_t& shape, const scalar_variant_t<ARRAY_TYPE>& fill_value)
    {
        auto cpp_shape = cpp_shape_from_python_shape_like(shape);
        ARRAY_TYPE result(APyBufferForOverwrite {}, cpp_shape, fill_value.spec());
        for (std::size_t i = 0; i < result._nitems; ++i) {
            auto dst_it = std::begin(result._data) + i * result._itemsize;
            fill_value.copy_n_to(dst_it, result._itemsize);
        }
        return result;
    }

    //! Create a tensor of `shape` with diagonal elements set to `diag_value`
    static ARRAY_TYPE diagonal(
        const PyShapeParam_t& shape, const scalar_variant_t<ARRAY_TYPE>& diag_value
    )
    {
        auto cpp_shape = cpp_shape_from_python_shape_like(shape);
        if (cpp_shape.size() > 2) {
            throw nb::value_error("Diagonal tensors with `ndim > 2` not defined");
        }
        ARRAY_TYPE result = ARRAY_TYPE::create_array_static(cpp_shape, diag_value);

        auto min_dim = *std::min_element(cpp_shape.begin(), cpp_shape.end());
        auto strides = strides_from_shape(cpp_shape);
        auto stride_sum = std::accumulate(std::begin(strides), std::end(strides), 0);

        for (std::size_t i = 0; i < min_dim; ++i) {
            auto dst_it = std::begin(result._data) + i * stride_sum * result._itemsize;
            diag_value.copy_n_to(dst_it, result._itemsize);
        }
        return result;
    }

    //! Create a meshgrid from 1-D arrays
    static std::vector<ARRAY_TYPE>
    meshgrid(const nb::typed<nb::sequence, nb::any> arrays, const std::string& indexing)
    {
        if (indexing != "xy" && indexing != "ij") {
            std::string msg = fmt::format(
                "{}.meshgrid: unknown indexing {}", ARRAY_TYPE::ARRAY_NAME, indexing
            );
            throw nb::value_error(msg.c_str());
        }
        std::vector<ARRAY_TYPE> array_vec;
        for (const auto& arr : arrays) {
            array_vec.push_back(nb::cast<ARRAY_TYPE>(arr));
        }

        // Check that arrays have the same bit specifiers and a 1-D shape
        for (std::size_t i = 0; i < array_vec.size(); ++i) {
            if (!array_vec[i].is_same_spec(array_vec[0])) {
                throw nb::value_error(
                    "meshgrid: all arrays must have the same bit specifiers"
                );
            } else if (array_vec[i].ndim() != 1) {
                throw nb::value_error("meshgrid: all arrays must be one dimensional");
            }
        }

        if (array_vec.size() == 1) {
            return array_vec;
        }

        // Reshape the arrays before broadcasting
        std::vector<std::size_t> s0(array_vec.size(), 1);

        for (std::size_t i = 0; i < array_vec.size(); ++i) {
            std::vector<std::size_t> shape = s0;
            shape[i] = array_vec[i]._nitems;
            const auto new_shape = array_vec[i].try_reshape(shape);
            array_vec[i]._shape = new_shape;
        }

        // Adjust for indexing
        if (array_vec.size() >= 2 && indexing == "xy") {
            // Prepare the new shapes for output[0] and output[1]
            std::vector<int> shape0 { 1, -1 }, shape1 { -1, 1 };

            // Append s0[2:] to both shapes
            for (std::size_t i = 2; i < s0.size(); ++i) {
                // Safe cast since s0 only contains small positive values
                shape0.push_back(static_cast<int>(s0[i]));
                shape1.push_back(static_cast<int>(s0[i]));
            }

            // Actually reshape using try_reshape to resolve -1
            array_vec[0]._shape = array_vec[0].try_reshape(shape0);
            array_vec[1]._shape = array_vec[1].try_reshape(shape1);
        }

        // Calculate broadcast shape
        std::vector<std::size_t> broadcast_shape = array_vec[0]._shape;
        for (std::size_t i = 1; i < array_vec.size(); ++i) {
            broadcast_shape
                = smallest_broadcastable_shape(broadcast_shape, array_vec[i]._shape);
        }

        // Broadcast
        for (std::size_t i = 0; i < array_vec.size(); ++i) {
            array_vec[i] = array_vec[i].broadcast_to(broadcast_shape);
        }

        return array_vec;
    }

private:
    //! Compute the next representable value of `x1` in the direction of `x2` for a
    //! real-valued scalar type (`APyFloat` or `APyFixed`).
    template <typename REAL_SCALAR_TYPE>
    static REAL_SCALAR_TYPE
    real_nextafter(const REAL_SCALAR_TYPE& x1, const REAL_SCALAR_TYPE& x2)
    {
        if (x1 < x2) {
            return x1.next_up();
        } else if (x2 < x1) {
            return x1.next_down();
        } else if constexpr (std::is_same_v<REAL_SCALAR_TYPE, APyFloat>) {
            return x2.cast(x1.get_exp_bits(), x1.get_man_bits(), x1.get_bias());
        } else {
            return x1;
        }
    }

public:
    //! Compute the next representable value of `x1` in the direction of `x2`,
    //! element-wise, broadcasting `x1` and `x2` to a common shape.
    static ARRAY_TYPE nextafter(const ARRAY_TYPE& x1, const ARRAY_TYPE& x2)
    {
        using SCALAR_TYPE = scalar_variant_t<ARRAY_TYPE>;

        auto result
            = x1.create_array_for_overwrite(x1.binary_broadcast_shape(x2, "nextafter"));
        x1.broadcast_scalars(x2, result, real_nextafter<SCALAR_TYPE>);
        return result;
    }

    /* ****************************************************************************** *
     * *                        Array folding methods                               * *
     * ****************************************************************************** */

private:
    //! Work horse of `array_fold` using recursive descent.
    template <
        typename RANDOM_ACCESS_ITERATOR_IN,
        typename RANDOM_ACCESS_ITERATOR_INOUT,
        typename FOLD_OP>
    std::size_t array_fold_recursive_descent(
        RANDOM_ACCESS_ITERATOR_IN src_it,
        RANDOM_ACCESS_ITERATOR_INOUT dst_it,
        const std::vector<std::size_t>& axes,
        const std::vector<std::size_t>& strides,
        std::size_t dst_itemsize,
        FOLD_OP& bin_op,
        std::size_t dim = 0
    ) const
    {
        auto dim_it = std::find(std::begin(axes), std::end(axes), dim);
        if (dim == _ndim - 1) {
            /*
             * Final dimension, apply the binary operator.
             */
            if (dim_it != std::end(axes)) {
                // Fold (collapse) the final dimension
                for (std::size_t i = 0; i < _shape[dim]; i++) {
                    bin_op(dst_it, src_it + i * _itemsize);
                }
                return 1;
            } else {
                // Leave the final dimension be
                for (std::size_t i = 0; i < _shape[dim]; i++) {
                    bin_op(dst_it + i * dst_itemsize, src_it + i * _itemsize);
                }
                return _shape[dim];
            }

        } else {
            /*
             * More dimensions do discover. We need to go deeper...
             */
            if (dim_it != std::end(axes)) {
                // Fold (collapse) this dimension
                std::size_t items = 0;
                for (std::size_t i = 0; i < _shape[dim]; i++) {
                    auto src = src_it + i * strides[dim] * _itemsize;
                    items = array_fold_recursive_descent(
                        src, dst_it, axes, strides, dst_itemsize, bin_op, dim + 1
                    );
                }
                return items;
            } else {
                // Leave this dimension be
                std::size_t items = 0;
                for (std::size_t i = 0; i < _shape[dim]; i++) {
                    auto src = src_it + i * strides[dim] * _itemsize;
                    auto dst = dst_it + items * dst_itemsize;
                    items += array_fold_recursive_descent(
                        src, dst, axes, strides, dst_itemsize, bin_op, dim + 1
                    );
                }
                return items;
            }
        }
    }

    //! Work horse of `array_fold_cumulative` using recursive descent.
    template <
        typename RANDOM_ACCESS_ITERATOR_IN,
        typename RANDOM_ACCESS_ITERATOR_INOUT,
        typename FOLD_OP,
        typename POST_PROC_OP>
    void array_fold_cumulative_recursive_descent(
        RANDOM_ACCESS_ITERATOR_IN src_it,
        RANDOM_ACCESS_ITERATOR_INOUT dst_it,
        std::size_t axis,
        const std::vector<std::size_t>& strides,
        std::size_t dst_itemsize,
        FOLD_OP fold,
        POST_PROC_OP post_proc,
        std::size_t dim = 0
    ) const
    {
        if (dim == _ndim - 1) {
            /*
             * Final dimension, apply the binary operator.
             */
            if (dim == axis) {
                // Cumulative fold the final dimension
                if (_shape[dim]) {
                    fold(dst_it, src_it);
                }
                for (std::size_t i = 1; i < _shape[dim]; i++) {
                    // Apply the fold
                    auto prev_dst = dst_it + (i - 1) * dst_itemsize;
                    std::copy_n(prev_dst, dst_itemsize, dst_it + i * dst_itemsize);
                    fold(dst_it + i * dst_itemsize, src_it + i * _itemsize);
                }
                for (std::size_t i = 0; i < _shape[dim]; i++) {
                    // Apply post-processing
                    post_proc(dst_it + i * dst_itemsize, i);
                }
            } else {
                // Leave the final dimension be
                for (std::size_t i = 0; i < _shape[dim]; i++) {
                    fold(dst_it + i * dst_itemsize, src_it + i * _itemsize);
                }
            }
        } else {
            /*
             * More dimensions do discover. We need to go deeper...
             */
            std::size_t src_size = strides[dim] * _itemsize;
            std::size_t dst_size = strides[dim] * dst_itemsize;
            auto recursive_descent = [&](auto src, auto dst) {
                array_fold_cumulative_recursive_descent(
                    src, dst, axis, strides, dst_itemsize, fold, post_proc, dim + 1
                );
            };
            if (dim == axis) {
                // Cumulative fold this dimension
                recursive_descent(src_it, dst_it);
                for (std::size_t i = 1; i < _shape[dim]; i++) {
                    auto prev_dst = dst_it + (i - 1) * dst_size;
                    std::copy_n(prev_dst, dst_size, dst_it + i * dst_size);
                    recursive_descent(src_it + i * src_size, dst_it + i * dst_size);
                }
                for (std::size_t i = 0; i < _shape[dim]; i++) {
                    // Apply post-processing
                    for (std::size_t j = 0; j < strides[dim]; j++) {
                        post_proc(dst_it + i * dst_size + j * dst_itemsize, i);
                    }
                }
            } else {
                // Leave this dimension be
                for (std::size_t i = 0; i < _shape[dim]; i++) {
                    recursive_descent(src_it + i * src_size, dst_it + i * dst_size);
                }
            }
        }
    }

public:
    //! Fold an array over `axes` using some binary folding operation `fold`. The fold
    //! operation is applied from first element towards last, along each axis. An
    //! initial element `init` can conditionally be used as the first element in the
    //! fold. Any `args` will simply be passed along when constructing the
    //! result.
    template <typename FOLD_OP, typename... ARGS>
    std::variant<ARRAY_TYPE, scalar_variant_t<ARRAY_TYPE>> array_fold(
        const std::vector<std::size_t>& axes,
        FOLD_OP fold,
        std::optional<const scalar_variant_t<ARRAY_TYPE>> init,
        ARGS... args
    ) const
    {
        using SCALAR_TYPE = scalar_variant_t<ARRAY_TYPE>;
        using RESULT_TYPE = std::variant<ARRAY_TYPE, SCALAR_TYPE>;

        // Compute the resulting shape
        std::vector<std::size_t> result_shape = _shape;
        for (auto rev_it = std::crbegin(axes); rev_it != std::crend(axes); ++rev_it) {
            result_shape.erase(std::begin(result_shape) + *rev_it);
        }

        ARRAY_TYPE result(result_shape, args...);

        // Copy initialization element, if present
        if (init.has_value()) {
            for (std::size_t i = 0; i < result._nitems; i++) {
                auto dst = std::begin(result._data) + i * result._itemsize;
                init->copy_n_to(dst, _itemsize);
            }
        }

        // Perform the folding
        std::vector<std::size_t> strides = strides_from_shape(_shape);
        auto src = std::cbegin(_data);
        auto dst = std::begin(result._data);
        array_fold_recursive_descent(src, dst, axes, strides, result._itemsize, fold);

        if (result_shape.size()) {
            return RESULT_TYPE(std::in_place_type<ARRAY_TYPE>, result);
        } else {
            // Result is scalar
            SCALAR_TYPE scalar(args...);
            scalar.copy_n_from(std::begin(result._data), result._itemsize);
            return RESULT_TYPE(std::in_place_type<SCALAR_TYPE>, scalar);
        }
    }

    //! Fold an array cumulatively along a single `axis`. If `axis` is `std::nullopt`,
    //! the result is flattened before performing the cumulative fold. The initial
    //! element in the fold can be set with `init`, or left unset if none. Each element
    //! in the fold is post-processed using the unary operator `post_proc`.
    template <typename FOLD_OP, typename POST_PROC_OP, typename... ARGS>
    ARRAY_TYPE array_fold_cumulative(
        std::optional<std::size_t> axis,
        FOLD_OP fold,
        POST_PROC_OP post_proc,
        std::optional<const scalar_variant_t<ARRAY_TYPE>> init,
        ARGS... args
    ) const
    {
        // Flatten if no axis is provided
        if (!axis.has_value()) {
            return flatten().array_fold_cumulative(0, fold, post_proc, init, args...);
        }

        ARRAY_TYPE result(_shape, args...);

        // Copy initialization element, if present
        if (init.has_value()) {
            for (std::size_t i = 0; i < result._nitems; i++) {
                auto dst = std::begin(result._data) + i * result._itemsize;
                init->copy_n_to(dst, _itemsize);
            }
        }

        // Recursively perform the fold
        std::vector<std::size_t> strides = strides_from_shape(_shape);
        auto src = std::cbegin(_data);
        auto dst = std::begin(result._data);
        array_fold_cumulative_recursive_descent(
            src, dst, *axis, strides, result._itemsize, fold, post_proc
        );

        return result;
    }

    //! Reduce exact element truth values without converting numbers to binary64.
    template <bool ALL>
    nb::object logical_reduce(
        const std::optional<PyShapeParam_t>& axis,
        const nb::object& out,
        bool keepdims,
        const nb::object& where
    ) const
    {
        auto nonzero = [](auto begin, auto end) {
            if constexpr (std::is_same_v<T, apy_limb_t>) {
                return !limb_vector_is_zero(begin, end);
            } else {
                return std::any_of(begin, end, [](const APyFloatData& x) {
                    return x.exp != 0 || x.man != 0;
                });
            }
        };

        auto axes = axis ? get_normalized_axes(*axis, _ndim)
                         : cpp_axes_from_python(axis, _ndim);
        const bool scalar = axes.size() == _ndim && (!keepdims || _ndim == 0);

        // Let NumPy handle mask broadcasting and output dtype/aliasing rules.
        if (!out.is_none() || where.ptr() != Py_True) {
            nb::ndarray<nb::numpy, bool> mask(to_ndarray<bool>(nonzero));
            auto result = mask.cast().attr(ALL ? "all" : "any")(
                nb::arg("axis") = axis,
                nb::arg("out") = out,
                nb::arg("keepdims") = keepdims,
                nb::arg("where") = where
            );
            if (scalar && out.is_none()) {
                return nb::bool_(result);
            }
            return result;
        }

        if (scalar) {
            // Short-circuit a scalar reduction, including the empty-array identity.
            for (auto it = _data.cbegin(); it != _data.cend(); it += _itemsize) {
                if (nonzero(it, it + _itemsize) != ALL) {
                    return nb::bool_(!ALL);
                }
            }
            return nb::bool_(ALL);
        }

        std::vector<std::size_t> shape;
        for (std::size_t dim = 0; dim < _ndim; ++dim) {
            if (std::find(axes.begin(), axes.end(), dim) == axes.end()) {
                shape.push_back(_shape[dim]);
            } else if (keepdims) {
                shape.push_back(1);
            }
        }
        const auto size = fold_shape(shape);
        auto* data = new bool[size];
        nb::capsule owner(data, [](void* p) noexcept {
            delete[] static_cast<bool*>(p);
        });
        std::fill_n(data, size, ALL);
        auto fold = [&](bool* dst, auto src) {
            if (*dst == ALL) {
                *dst = nonzero(src, src + _itemsize);
            }
        };
        if (_nitems) {
            array_fold_recursive_descent(
                _data.cbegin(), data, axes, strides_from_shape(_shape), 1, fold
            );
        }
        nb::ndarray<bool> result(data, shape.size(), shape.data(), owner);
        return nb::cast(make_third_party_ndarray(result, get_array_library()));
    }

    // Return the number of elements folded when folding `*this` using `axes`
    std::size_t array_fold_get_elements(const std::vector<std::size_t>& axes) const
    {
        auto acc = [&](std::size_t p, std::size_t i) { return p * _shape[i]; };
        return std::accumulate(std::begin(axes), std::end(axes), 1, acc);
    }

    /* ****************************************************************************** *
     * *                       Array string-formatting functions                    * *
     * ****************************************************************************** */
public:
    //! Formatter function signature
    using formatter_t = std::function<std::string(
        typename vector_type::const_iterator, typename vector_type::const_iterator
    )>;

private:
    //! Return the padding needed to display the widest (in terms of number of `char`
    //! characters) in `*this` array.
    std::size_t _array_format_get_padding(formatter_t formatter) const
    {
        std::size_t padding = 0;
        for (std::size_t i = 0; i < _nitems; i++) {
            auto cbegin_it = std::cbegin(_data) + (i + 0) * _itemsize;
            auto cend_it = std::cbegin(_data) + (i + 1) * _itemsize;
            padding = std::max(padding, formatter(cbegin_it, cend_it).length());
        }
        return padding;
    }

    //! Return a `std::vector<std::string>` of all elements in this vector formatted
    //! using `formatter`. All elements are right-padded and are equally long
    std::vector<std::string>
    _array_format_apply_formatter(formatter_t formatter, std::size_t padding) const
    {
        // Apply formatter to each element
        std::vector<std::string> result(_nitems);
        for (std::size_t i = 0; i < _nitems; i++) {
            auto cbegin = std::cbegin(_data) + (i + 0) * _itemsize;
            auto cend = std::cbegin(_data) + (i + 1) * _itemsize;
            result[i] = fmt::format("{:>{}}", formatter(cbegin, cend), padding);
        }

        return result;
    }

    //! Array formatting heavy-lifting through recursive descending through the axes
    std::vector<std::string> _array_format_recursive_descent(
        typename std::vector<std::string>::const_iterator cbegin,
        formatter_t fmt_f,
        std::size_t axis,
        const std::string& indent,
        std::size_t n_cols,
        bool is_summary,
        std::size_t edge_items,
        std::string_view summary_sep = "..."
    ) const
    {
        APY_ASSERT(n_cols > 0);
        APY_ASSERT(axis < _shape.size());

        // Is this dimension going to be summarized?
        bool is_summary_dim = is_summary && (_shape[axis] > 2 * edge_items);
        std::size_t leading_items = is_summary_dim ? edge_items : 0;
        std::size_t trailing_items = is_summary_dim ? edge_items : _shape[axis];

        bool is_innermost_dim = (axis + 1 == _ndim);
        if (is_innermost_dim) {
            std::vector<std::string> result = { "[" };
            std::size_t col_cnt = 0;
            for (std::size_t i = 0; i < leading_items; i++, col_cnt++) {
                bool is_insert_newline = (col_cnt > 0) && (col_cnt % n_cols == 0);
                if (is_insert_newline) {
                    result.emplace_back(" ");
                }
                result.back() += cbegin[i] + ", ";
            }
            if (leading_items) {
                std::size_t ljust = cbegin[0].length();
                result.back() += fmt::format("{:>{}}, ", summary_sep, ljust);
                col_cnt++;
            }
            for (std::size_t i = 0; i < trailing_items; i++, col_cnt++) {
                bool is_insert_comma = (i != trailing_items - 1);
                bool is_insert_newline = (col_cnt > 0) && (col_cnt % n_cols == 0);
                if (is_insert_newline) {
                    result.emplace_back(" ");
                }
                result.back() += cbegin[i + _shape[axis] - trailing_items];
                if (is_insert_comma) {
                    result.back() += ", ";
                }
            }
            result.back() += "]";
            return result;
        } else { /* !is_innermost_dim */
            std::vector<std::string> result = {};
            auto axis_nitems
                = fold_shape(std::begin(_shape) + axis + 1, std::end(_shape));

            for (std::size_t i = 0; i < leading_items; i++) {
                auto cnext = cbegin + (i * axis_nitems);
                std::vector<std::string> lines = _array_format_recursive_descent(
                    cnext, fmt_f, axis + 1, indent + ' ', n_cols, is_summary, edge_items
                );
                for (std::size_t j = 0; j < lines.size(); j++) {
                    const char prefix_char = (i == 0 && j == 0) ? '[' : ' ';
                    result.emplace_back(prefix_char + std::move(lines[j]));
                }
                result.back() += ",";
                for (std::size_t i = 0; i < _ndim - axis - 2; i++) {
                    result.emplace_back("");
                }
                result.back() += indent;
            }
            if (leading_items) {
                result.emplace_back(' ' + std::string(summary_sep) + ",");
                for (std::size_t i = 0; i < _ndim - axis - 2; i++) {
                    result.emplace_back("");
                }
                result.back() += indent;
            }
            for (std::size_t i = 0; i < trailing_items; i++) {
                auto offset = (i + _shape[axis] - trailing_items) * axis_nitems;
                auto cnext = cbegin + offset;
                std::vector<std::string> lines = _array_format_recursive_descent(
                    cnext, fmt_f, axis + 1, indent + ' ', n_cols, is_summary, edge_items
                );
                for (std::size_t j = 0; j < lines.size(); j++) {
                    const char prefix_char = (offset == 0 && j == 0) ? '[' : ' ';
                    result.emplace_back(prefix_char + std::move(lines[j]));
                }

                bool is_last_element = (i == trailing_items - 1);
                if (!is_last_element) {
                    result.back() += ",";
                    for (std::size_t i = 0; i < _ndim - axis - 2; i++) {
                        result.emplace_back("");
                    }
                    result.back() += indent;
                }
            }
            result.back() += "]";
            return result;
        }
    }

public:
    //! Format the array content of `*this` using `formatter` on each element. Elements
    //! are formatted in aligned columns that spans at most `line_width` number of
    //! characters. Parameter `allow_summary` enables summary formatting which collapses
    //! the array format of huge arrays. Returns a `std::vector<std::string>` where each
    //! vector element is a new line, and a `std::size_t` containing the width of the
    //! longest line.
    std::tuple<std::vector<std::vector<std::string>>, std::size_t> array_format_vector(
        std::vector<formatter_t> formatters,
        std::size_t line_width,
        bool is_summary_allow = true,
        std::size_t summary_threshold_nitems = 1000,
        std::size_t summary_edge_items = 3
    ) const
    {
        APY_ASSERT(formatters.size());
        if (_nitems == 0) {
            using VEC_T = std::vector<std::vector<std::string>>;
            std::string brackets = std::string(_ndim, '[') + std::string(_ndim, ']');
            return std::make_tuple(VEC_T(formatters.size(), { brackets }), 2 * _ndim);
        }

        // Return necessary padding of elements
        std::size_t padding = 0;
        for (auto&& formatter : formatters) {
            padding = std::max(padding, _array_format_get_padding(formatter));
        }

        // Apply formatter to each element (each format has length `elements_formatted`)
        std::vector<std::vector<std::string>> formats {};
        for (auto&& formatter : formatters) {
            auto format = _array_format_apply_formatter(formatter, padding);
            APY_ASSERT(format.size() == _nitems);
            formats.emplace_back(std::move(format));
        }
        APY_ASSERT(formats.size() == formatters.size());

        // Determine number of elements to display on each line (number of columns)
        std::size_t element_width = formats[0][0].length();
        APY_ASSERT(element_width > 0);

        // Determine if summary view should be used
        bool is_summary = is_summary_allow && (_nitems > summary_threshold_nitems);

        // Determine number of columns in the formatted array string
        std::size_t n_cols = (line_width - (2 * _ndim) + 2) / (element_width + 2);
        if (n_cols == 0) {
            n_cols = 1;
        }

        // Format array using recursive decent along the axes
        std::size_t format_len = 0;
        std::vector<std::vector<std::string>> result;
        for (std::size_t i = 0; i < formatters.size(); i++) {
            auto&& formatter = formatters[i];
            std::vector<std::string> format_lines = _array_format_recursive_descent(
                std::cbegin(formats[i]),
                formatter,
                0,
                std::string(" "),
                n_cols,
                is_summary,
                summary_edge_items
            );

            // Trim any trailing whitespace in all lines
            const auto is_not_whitespace = [](char c) { return c != ' '; };
            for (auto&& l : format_lines) {
                auto it = std::find_if(std::rbegin(l), std::rend(l), is_not_whitespace);
                l.erase(it.base(), std::end(l));
            }

            // Return the length of the longest format line
            for (auto&& line : format_lines) {
                format_len = std::max(format_len, line.length());
            }

            result.emplace_back(std::move(format_lines));
        }

        return std::make_tuple(result, format_len);
    }

    //! Format the array content of `*this` using a single `formatter` on each element.
    //! Elements are formatted in aligned columns that spans at most `line_width` number
    //! of characters. Parameter `allow_summary` enables summary formatting which
    //! collapses the array format of huge arrays. Returns a `std::vector<std::string>`
    //! where each vector element is a new line, and a `std::size_t` containing the
    //! width of the longest line.
    std::tuple<std::vector<std::string>, std::size_t> array_format_vector(
        formatter_t formatter,
        std::size_t line_width,
        bool is_summary_allow = true,
        std::size_t summary_threshold_nitems = 1000,
        std::size_t summary_edge_items = 3
    ) const
    {
        auto [vectors, len] = array_format_vector(
            std::vector<formatter_t> { formatter },
            line_width,
            is_summary_allow,
            summary_threshold_nitems,
            summary_edge_items
        );
        return std::make_tuple(vectors[0], len);
    }

    //! Return an array format of `*this` in a `std::string`. Each element is
    //! formatted using the `formatter`
    std::string array_format(
        formatter_t formatter,
        std::size_t line_width,
        bool is_summary_allow = true,
        std::size_t summary_threshold_nitems = 1000,
        std::size_t summary_edge_items = 3
    ) const
    {
        auto [format_lines, max_line] = array_format_vector(
            formatter,
            line_width,
            is_summary_allow,
            summary_threshold_nitems,
            summary_edge_items
        );

        std::string res {};
        for (auto&& line : format_lines) {
            res.append(line += "\n");
        }

        return res.substr(0, res.length() - 1);
    }

    //! Base implementation for the Python representation function (`repr`).
    std::string array_repr(
        std::vector<formatter_t> formatters,
        std::vector<std::string> kw_args,
        bool allow_summary = true,
        std::optional<std::size_t> opt_line_width = std::nullopt
    ) const
    {
        // Maximum line width array `__repr__()`, default: 88
        const std::size_t line_width = opt_line_width.value_or(88);

        // Format array data using the provided formatter
        const std::string single_indent(4, ' ');
        auto&& [formats, format_len] = array_format_vector(
            formatters,                          // formatters
            line_width - single_indent.length(), // line_width
            allow_summary                        // allow_summary
        );

        // Compute width of appended key-word arguments when formatted on a single line
        std::size_t kw_len = 0;
        for (auto&& kw_arg : kw_args) {
            kw_len += 2 + kw_arg.length();
        }

        // The array name of `*this`
        constexpr std::string_view array_name = ARRAY_TYPE::ARRAY_NAME;

        // Produce appropriate final string
        std::string res {};
        const bool is_multi_format = formats.size() > 1;
        const bool is_format_multi_line = formats[0].size() > 1;
        const std::size_t total_format_len = formats.size() * (format_len + 2) - 2;
        if ((!is_multi_format || !is_format_multi_line)
            && 2 + array_name.length() + total_format_len + kw_len <= line_width) {
            /*
             *   array_name    format            kw_args
             * |-----------| |--------||-------------------------|
             * APyFixedArray([[1, 2, 3]
             *                [4, 5, 6], int_bits=10, frac_bits=10)
             */
            const std::string indent(array_name.length() + 1, ' ');
            res += std::string(array_name) + "(";
            for (std::size_t i = 0; i < formats.size(); i++) {
                auto&& format_lines = formats[i];
                res += format_lines[0];
                for (std::size_t i = 1; i < format_lines.size(); i++) {
                    auto&& line = format_lines[i];
                    res += "\n" + (line.size() ? indent + line : "");
                }
                bool is_last_format = (i == formats.size() - 1);
                if (!is_last_format) {
                    res += ", ";
                }
            }
            for (auto&& kw : kw_args) {
                res += ", " + kw;
            }
            res += ")";
        } else if (
            !is_format_multi_line && 4 + total_format_len + kw_len <= line_width
        ) {
            /*
             *   4               format                        kw_args
             * |--||--------------------------------||------------------------|
             * APyFloatArray(
             *     [  0,   1], [512, 512], [127,  35], exp_bits=10, man_bits=10
             * )
             */
            res += std::string(array_name) + "(\n" + single_indent;
            for (std::size_t i = 0; i < formats.size(); i++) {
                bool is_last_format = (i == formats.size() - 1);
                res += formats[i][0];
                res += !is_last_format ? ", " : "";
            }
            for (auto&& kw : kw_args) {
                res += ", " + kw;
            }
            res += "\n)";
        } else {
            /*
             *   4                        format
             * |--||------------------------------------------------|
             * APyFixedArray(
             *     [[ 1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12],
             *      [13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24]],
             *     int_bits=10,
             *     frac_bits=10
             * )
             */
            res += std::string(array_name) + "(";
            for (std::size_t i = 0; i < formats.size(); i++) {
                for (auto&& line : formats[i]) {
                    res += "\n" + (line.size() ? single_indent + line : "");
                }
                bool is_last_format = (i == formats.size() - 1);
                res += !is_last_format ? ("," + std::string(_ndim - 1, '\n')) : "";
            }

            for (auto&& kw : kw_args) {
                res += ",\n" + single_indent + kw;
            }
            res += "\n)";
        }

        return res;
    }

    /* ****************************************************************************** *
     * *                        Other APyArray methods                              * *
     * ****************************************************************************** */

    /*!
     * Test if `*this` is identical to another `APyArray` of the same type. Two array
     * objects are considered identical if, and only if:
     *   * They represent exactly the same tensor shape
     *   * They store the exact same values in their `_data` vector
     *   * They have the exact same specifiers (as decided by `is_same_spec`
     */
    bool is_identical(const nb::object& other) const
    {
        if (!nb::isinstance<ARRAY_TYPE>(other)) {
            return false;
        } else {
            auto&& other_array = nb::cast<ARRAY_TYPE>(other);
            return _shape == other_array._shape
                && static_cast<const ARRAY_TYPE*>(this)->is_same_spec(other_array)
                && _data == other_array._data;
        }
    }

    /*!
     * Convert array into a nanobind `ndarray`
     */
    template <typename CXX_TYPE, typename CONVERTER_FUNCTOR>
    nb::ndarray<CXX_TYPE> to_ndarray(
        CONVERTER_FUNCTOR converter,
        std::string_view raises_func_name = "to_ndarray",
        std::optional<bool> copy = std::nullopt
    ) const
    {
        if (!copy.value_or(true)) {
            std::string err_msg = fmt::format(
                "{}.{}: APyTypes arrays can only be copied",
                ARRAY_TYPE::ARRAY_NAME,
                raises_func_name
            );
            throw nb::value_error(err_msg.c_str());
        }

        // Dynamically allocate data to be passed to Python
        CXX_TYPE* data = new CXX_TYPE[_nitems];

        // Convert all internal data and copy to ndarray
        for (std::size_t i = 0; i < _nitems; i++) {
            auto it = std::begin(_data) + i * _itemsize;
            data[i] = converter(it, it + _itemsize);
        }

        // Delete `data` when the owner Python capsule expires
        nb::capsule owner(data, [](void* p) noexcept { delete[] (CXX_TYPE*)p; });

        return nb::ndarray<CXX_TYPE>(data, _ndim, _shape.data(), owner);
    }

    //! Copy array
    ARRAY_TYPE python_copy() const { return *static_cast<const ARRAY_TYPE*>(this); }

    //! Deepcopy array (same as copy here)
    ARRAY_TYPE python_deepcopy(const nb::typed<nb::dict, nb::int_, nb::any>&) const
    {
        return python_copy();
    }

}; // end class: `APyArray`

#endif
