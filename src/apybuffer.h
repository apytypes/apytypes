/*
 * APyTypes buffer array, for using arrays and exposing its Python Buffer Protocol.
 * Buffer Protocol documentation: https://docs.python.org/3/c-api/buffer.html
 */

#ifndef _APYBUFFER_H
#define _APYBUFFER_H

// Python details. These should be included before standard header files:
// https://docs.python.org/3/c-api/intro.html#include-files
#include <Python.h>

#include "apytypes_util.h"

// Python object access through Nanobind
#include <nanobind/nanobind.h>
#include <nanobind/stl/variant.h> // std::variant (with nanobind support)
namespace nb = nanobind;

#include <cstddef>     // std::ptrdiff_t
#include <memory>      // std::allocator
#include <new>         // placement new
#include <type_traits> // std::is_trivially_default_constructible_v
#include <utility>     // std::move
#include <vector>      // std::vector

struct APyBufferForOverwrite { };

// std::vector normally value-initializes elements on construction. For a buffer
// that will be completely overwritten, start their lifetimes without zeroing them.
template <typename T> struct APyBufferAllocator {
    using value_type = T;
    using is_always_equal = std::true_type;

    APyBufferAllocator() noexcept = default;
    explicit APyBufferAllocator(APyBufferForOverwrite) noexcept
        : for_overwrite(true)
    {
    }
    template <typename U>
    APyBufferAllocator(const APyBufferAllocator<U>& other) noexcept
        : for_overwrite(other.for_overwrite)
    {
    }

    T* allocate(std::size_t n) { return std::allocator<T> {}.allocate(n); }
    void deallocate(T* p, std::size_t n) noexcept
    {
        std::allocator<T> {}.deallocate(p, n);
    }

    void construct(T* p)
    {
        if (for_overwrite) {
            ::new (static_cast<void*>(p)) T;
        } else {
            ::new (static_cast<void*>(p)) T();
        }
    }

    template <typename U> bool operator==(const APyBufferAllocator<U>&) const noexcept
    {
        return true;
    }
    template <typename U> bool operator!=(const APyBufferAllocator<U>&) const noexcept
    {
        return false;
    }

    bool for_overwrite = false;
};

template <typename T, typename Allocator = APyBufferAllocator<T>> class APyBuffer {

public:
    // The underlying vector type
    using vector_type = std::vector<T, Allocator>;

    //! APyBuffers are to be inherited from. All fields and constructors are protected.
protected:
    //! Base constructor for creating a new `APyBuffer`
    APyBuffer(const std::vector<std::size_t>& shape, std::size_t itemsize = 1)
        : _itemsize { itemsize }
        , _shape { shape }
        , _nitems { fold_shape(shape) }
        , _data(checked_size_mul(itemsize, _nitems))
        , _ndim { shape.size() }
        , _strides {} // uninitialized on construction (is initialized on demand)
    {
    }

    //! Start element lifetimes without zeroing. Write each element before reading
    //! it, including in Python when the caller explicitly requests empty().
    static vector_type make_vector_for_overwrite(std::size_t count)
    {
        static_assert(std::is_trivially_default_constructible_v<T>);
        // Move into the normal allocator so later resize() still zero-fills.
        return vector_type(
            vector_type(count, Allocator(APyBufferForOverwrite {})), Allocator {}
        );
    }

    APyBuffer(
        APyBufferForOverwrite,
        const std::vector<std::size_t>& shape,
        std::size_t itemsize = 1
    )
        : _itemsize { itemsize }
        , _shape { shape }
        , _nitems { fold_shape(shape) }
        , _data(make_vector_for_overwrite(checked_size_mul(itemsize, _nitems)))
        , _ndim { shape.size() }
        , _strides {}
    {
    }

    //! Base constructor for creating new `APyBuffer` stealing data from another vector
    APyBuffer(
        const std::vector<std::size_t>& shape, std::size_t itemsize, vector_type&& v
    )
        : _itemsize { itemsize }
        , _shape { shape }
        , _nitems { fold_shape(shape) }
        , _data(std::move(v))
        , _ndim { shape.size() }
        , _strides {} // uninitialized on construction (is initialized on demand)
    {
    }

    //! Return a Python Buffer structure compatible with the Buffer Protocol
    Py_buffer get_py_buffer()
    {
        _strides = strides_from_shape(_shape, _itemsize * sizeof(T));
        return Py_buffer {
            (void*)_data.data(),             // void       *buf
            nullptr,                         // PyObject   *obj
            _nitems * _itemsize * sizeof(T), // Py_ssize_t len
            _itemsize * sizeof(T),           // Py_ssize_t itemsize
            0,                               // int        readonly
            _ndim,                           // int        ndim
            nullptr,                         // char       *format
            (Py_ssize_t*)_shape.data(),      // Py_ssize_t *shape
            (Py_ssize_t*)_strides.data(),    // Py_ssize_t *strides
            nullptr,                         // Py_ssize_t suboffsets
            nullptr                          // void       *internal
        };
    }

    //! Resize the underlying buffer without touching its data. Narrowing the buffer
    //! will result in loss of data.
    void buffer_resize(const std::vector<std::size_t> shape, std::size_t itemsize)
    {
        if ((_itemsize != itemsize) || (_shape != shape)) {
            _itemsize = itemsize;
            _shape = shape;
            _nitems = fold_shape(shape);
            _data.resize(checked_size_mul(itemsize, _nitems));
            _ndim = shape.size();
            /* `_strides` are updated on demand */
        }
    }

    std::size_t _itemsize;             // Size of a single item (in number of `T`)
    std::vector<std::size_t> _shape;   // Shape, number of items along each dimension
    std::size_t _nitems;               // Total number of items in buffer
    vector_type _data;                 // Underlying data vector
    std::size_t _ndim;                 // Number of dimensions
    std::vector<std::size_t> _strides; // Byte-strides (uninitialized until the member
                                       // function `get_py_buffer()` is called)

public:
    //! Return number of array dimensions
    std::size_t ndim() const noexcept { return _shape.size(); }

    //! Return array size
    std::size_t size() const noexcept { return _shape.size() ? _shape[0] : 0; }

    //! Return array shape
    const std::vector<std::size_t>& shape() const noexcept { return _shape; }

    //! Return array shape (exported to Python)
    nb::typed<nb::tuple, std::size_t, nb::ellipsis> python_get_shape() const
    {
        nb::list result_list;
        for (std::size_t i = 0; i < _shape.size(); i++) {
            result_list.append(_shape[i]);
        }
        return nb::typed<nb::tuple, std::size_t, nb::ellipsis>(nb::tuple(result_list));
    }

    //! Return a pointer to the underlying data vector
    T* data() noexcept { return _data.data(); }
    const T* data() const noexcept { return _data.data(); }
};

#endif // _APYBUFFER_H
