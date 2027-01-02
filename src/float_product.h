#ifndef APYTYPES_FLOAT_PRODUCT_H
#define APYTYPES_FLOAT_PRODUCT_H

#include "apyfloat_util.h"
#include "array_utils.h"

// A product cannot start from a rounded identity (e.g. +inf at bias 15 in
// E4M3). Track which groups have seen a value independently of the output:
// empty groups and leading NaNs in a scan still return the rounded identity.
static inline bool float_has_one(const APyFloatSpec& spec)
{
    return spec.bias < (1ULL << spec.exp_bits) - 1
        && (spec.bias != 0 || spec.man_bits != 0);
}

template <bool Scan, class Array, class Scalar, class Multiply>
static auto unseeded_product(
    const Array& src,
    const std::vector<std::size_t>& axes,
    const Scalar& one,
    bool skip_nan,
    const Multiply& mul
)
{
    const auto spec = src.spec();
    // Both folds visit terms in row-major order. Count from the innermost
    // dimension out, with zero group stride along each reduced axis.
    struct Dimension {
        std::size_t extent, group_stride, rewind;
        std::size_t index = 0;
    };
    std::vector<Dimension> dims;
    const auto reduced = reduction_mask(src._ndim, axes);
    std::size_t groups = 1;
    for (std::size_t i = src._ndim; i-- > 0;) {
        const auto extent = src._shape[i];
        if (extent > 1) {
            const auto stride = reduced[i] ? 0 : groups;
            dims.push_back({ extent, stride, (extent - 1) * stride });
        }
        if (!reduced[i]) {
            groups *= extent;
        }
    }
    // Outer reduced axes just repeat the same sequence of groups. A full
    // reduction therefore needs no counters at all.
    while (!dims.empty() && !dims.back().group_stride) {
        dims.pop_back();
    }
    std::vector<bool> started(groups);
    std::size_t next_group = 0;
    auto step = [&](auto acc, auto term) {
        // Even a skipped NaN occupies a position in the traversal.
        const auto group = next_group;
        for (auto& dim : dims) {
            if (++dim.index < dim.extent) {
                next_group += dim.group_stride;
                break;
            }
            dim.index = 0;
            next_group -= dim.rewind;
        }
        if (skip_nan && std::any_of(term, term + src._itemsize, [&](const auto& v) {
                return is_nan(v, spec);
            })) {
            return;
        }
        if (!started[group]) {
            std::copy_n(term, src._itemsize, acc);
            started[group] = true;
        } else {
            mul(&*acc, &*term, &*acc);
        }
    };
    if constexpr (Scan) {
        return src.array_fold_cumulative(
            axes.front(),
            step,
            [](auto, auto) { },
            one,
            spec.exp_bits,
            spec.man_bits,
            spec.bias
        );
    } else {
        return src.array_fold_masked(
            reduced, step, one, spec.exp_bits, spec.man_bits, spec.bias
        );
    }
}

template <class Array, class Scalar, class Multiply>
static Array unseeded_cumprod(
    const Array& src,
    std::optional<std::size_t> axis,
    const Scalar& one,
    bool skip_nan,
    const Multiply& mul
)
{
    if (!src._nitems) {
        return axis ? src : src.flatten();
    }
    if (!axis) {
        return unseeded_product<true>(src.flatten(), { 0 }, one, skip_nan, mul);
    }
    return unseeded_product<true>(src, { *axis }, one, skip_nan, mul);
}

#endif
