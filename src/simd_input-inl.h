// Included once per Highway target by the fixed- and floating-point import kernels.
#if defined(APYTYPES_SIMD_INPUT_INL_H) == defined(HWY_TARGET_TOGGLE)
#ifdef APYTYPES_SIMD_INPUT_INL_H
#undef APYTYPES_SIMD_INPUT_INL_H
#else
#define APYTYPES_SIMD_INPUT_INL_H
#endif

#include "apytypes_simd.h"
#include <hwy/highway.h>
#include <type_traits>

#if HWY_TARGET != HWY_SCALAR && HWY_HAVE_INTEGER64
HWY_BEFORE_NAMESPACE();
namespace simd {
namespace HWY_NAMESPACE {
    namespace hn = hwy::HWY_NAMESPACE;

    // NumPy buffers need not be aligned. Read the object representation, even
    // for IEEE input, and only sign extend signed integer dtypes.
    template <class T, class D>
    HWY_INLINE hn::Vec<D> load_words(D d, const unsigned char* src)
    {
        const hn::Rebind<T, D> small;
        const hn::Repartition<unsigned char, decltype(small)> bytes;
        const auto v = hn::BitCast(small, hn::LoadU(bytes, src));
        if constexpr (sizeof(T) == sizeof(hn::TFromD<D>)) {
            return hn::BitCast(d, v);
        } else if constexpr (std::is_signed_v<T>) {
            return hn::BitCast(d, hn::PromoteTo(hn::RebindToSigned<D>(), v));
        } else {
            return hn::PromoteTo(d, v);
        }
    }

    template <class D>
    HWY_INLINE hn::Vec<D> load_words(D d, const unsigned char* src, FloatInput input)
    {
        switch (input.bytes) {
        case 1:
            return input.is_signed ? load_words<std::int8_t>(d, src)
                                   : load_words<std::uint8_t>(d, src);
        case 2:
            return input.is_signed ? load_words<std::int16_t>(d, src)
                                   : load_words<std::uint16_t>(d, src);
        case 4:
            return input.is_signed ? load_words<std::int32_t>(d, src)
                                   : load_words<std::uint32_t>(d, src);
        default:
            return load_words<hn::TFromD<D>>(d, src);
        }
    }
} // namespace HWY_NAMESPACE
} // namespace simd
HWY_AFTER_NAMESPACE();
#endif
#endif
