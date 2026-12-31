#ifndef APYTYPES_FLOAT_PRODUCT_H
#define APYTYPES_FLOAT_PRODUCT_H

#include "apyfloat_util.h"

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
    const auto strides = strides_from_shape(src._shape);
    std::vector<std::size_t> kept;
    std::size_t groups = 1;
    for (std::size_t i = 0; i < src._ndim; ++i) {
        if (std::find(axes.begin(), axes.end(), i) == axes.end()) {
            kept.push_back(i);
            groups *= src._shape[i];
        }
    }
    std::vector<bool> started(groups);
    auto step = [&](auto acc, auto term) {
        if (skip_nan && std::any_of(term, term + src._itemsize, [&](const auto& v) {
                return is_nan(v, spec);
            })) {
            return;
        }
        const auto index = (term - src._data.cbegin()) / src._itemsize;
        std::size_t group = 0;
        for (auto dim : kept) {
            group = group * src._shape[dim] + index / strides[dim] % src._shape[dim];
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
        return src.array_fold(axes, step, one, spec.exp_bits, spec.man_bits, spec.bias);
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
