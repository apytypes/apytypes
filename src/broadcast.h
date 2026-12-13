/*
 * Common general broadcasting functionality for APyTypes
 *
 * NumPy fundamental broadcasting:
 * https://numpy.org/doc/stable/user/basics.broadcasting.html
 */

#ifndef _BROADCAST_H
#define _BROADCAST_H

#include "apytypes_util.h"

#include <algorithm> // std::copy_n, std::equal, std::find, std::max
#include <iterator>  // std::make_reverse_iterator
#include <vector>    // std::vector

//! Test if `src_shape` can be broadcast to `dst_shape`
template <typename RANDOM_ACCESS_IT_SRC, typename RANDOM_ACCESS_IT_DST>
static APY_INLINE bool is_broadcastable(
    RANDOM_ACCESS_IT_SRC src_shape_begin,
    RANDOM_ACCESS_IT_SRC src_shape_end,
    RANDOM_ACCESS_IT_DST dst_shape_begin,
    RANDOM_ACCESS_IT_DST dst_shape_end
)
{
    if (src_shape_begin == src_shape_end
        || src_shape_end - src_shape_begin > dst_shape_end - dst_shape_begin) {
        return false;
    }

    if (std::find(dst_shape_begin, dst_shape_end, 0) != dst_shape_end) {
        return false;
    }

    return std::equal(
        std::make_reverse_iterator(src_shape_end),
        std::make_reverse_iterator(src_shape_begin),
        std::make_reverse_iterator(dst_shape_end),
        [](auto src, auto dst) { return src == 1 || src == dst; }
    );
}

//! Test if `src_shape` can be broadcast to `dst_shape`
static APY_INLINE bool is_broadcastable(
    const std::vector<std::size_t>& src_shape, const std::vector<std::size_t>& dst_shape
)
{
    return is_broadcastable(
        src_shape.begin(), src_shape.end(), dst_shape.begin(), dst_shape.end()
    );
}

//! Get the smallest broadcastable shape from `shape1` and `shape2`. Return an empty
//! vector `_.size() == 0` if the shapes cannot be broadcast together.
static APY_INLINE std::vector<std::size_t> smallest_broadcastable_shape(
    const std::vector<std::size_t>& shape1, const std::vector<std::size_t>& shape2
)
{
    if (shape1.empty() || shape2.empty()) {
        return {};
    }
    std::vector<std::size_t> result(std::max(shape1.size(), shape2.size()));
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto a = i < shape1.size() ? shape1[shape1.size() - 1 - i] : 1;
        const auto b = i < shape2.size() ? shape2[shape2.size() - 1 - i] : 1;
        if (!a || !b || (a != b && a != 1 && b != 1)) {
            return {};
        }
        result[result.size() - 1 - i] = std::max(a, b);
    }
    return result;
}

//! Map a row of a broadcast result back to its source, in units of array items.
//! Missing and singleton axes have stride zero, so their data is reused.
class BroadcastStrides {
public:
    BroadcastStrides(const std::vector<std::size_t>& src_shape, std::size_t ndim)
        : strides(ndim, 0)
    {
        std::size_t stride = 1;
        const auto padding = ndim - src_shape.size();
        for (std::size_t i = src_shape.size(); i--;) {
            if (src_shape[i] != 1) {
                strides[padding + i] = stride;
                stride *= src_shape[i];
            }
        }
    }

    std::size_t inner() const { return strides.back(); }

    std::size_t
    row_offset(std::size_t row, const std::vector<std::size_t>& dst_shape) const
    {
        std::size_t offset = 0;
        for (std::size_t i = dst_shape.size() - 1; i-- && row != 0;) {
            offset += (row % dst_shape[i]) * strides[i];
            row /= dst_shape[i];
        }
        return offset;
    }

private:
    std::vector<std::size_t> strides;
};

//! Perform a broadcast by copying data. This function assumes that `src_shape` can be
//! broadcast to `dst_shape`, i.e., `is_broadcastable(src_shape, dst_shape) == true`. It
//! further assumes that the data in `src` is stored in C-style order and that `dst` has
//! enough space to store the broadcast result.
template <typename RANDOM_ACCESS_CONST_ITERATOR, typename RANDOM_ACCESS_ITERATOR>
static APY_INLINE void broadcast_data_copy(
    RANDOM_ACCESS_CONST_ITERATOR src,
    RANDOM_ACCESS_ITERATOR dst,
    const std::vector<std::size_t>& src_shape,
    const std::vector<std::size_t>& dst_shape,
    std::size_t itemsize = 1
)
{
    std::size_t src_elements = fold_shape(src_shape);
    std::size_t dst_elements = fold_shape(dst_shape);

    if (src_elements == dst_elements) {
        std::copy_n(src, src_elements * itemsize, dst);
        return; // early exit
    }

    BroadcastStrides strides(src_shape, dst_shape.size());
    const auto cols = dst_shape.back();
    for (std::size_t row = 0; row < dst_elements / cols; ++row) {
        auto first = src + strides.row_offset(row, dst_shape) * itemsize;
        if (strides.inner()) {
            dst = std::copy_n(first, cols * itemsize, dst);
        } else {
            for (std::size_t i = 0; i < cols; ++i) {
                dst = std::copy_n(first, itemsize, dst);
            }
        }
    }
}

#endif // _BROADCAST_H
