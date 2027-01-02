/*
 * APyFixed utility functions
 */

#ifndef _APYFIXED_UTIL_H
#define _APYFIXED_UTIL_H

#include "apytypes_common.h"
#include "apytypes_fwd.h"
#include "apytypes_intrinsics.h"
#include "apytypes_mp.h"
#include "apytypes_scratch_vector.h"
#include "apytypes_simd.h"
#include "apytypes_util.h"
#include "ieee754.h"
#include "python_util.h"
#include "simd_hints.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>    // std::int64_t
#include <functional> // std::bind, std::function, std::placeholders
#include <iterator>   // std::begin
#include <optional>   // std::optional
#include <stdexcept>  // std::overflow_error
#include <type_traits>

/* ********************************************************************************** *
 * *    Fixed-point iterator based in-place quantization with multi-limb support    * *
 * ********************************************************************************** */

//! Combine two aligned limb vectors in place, carrying only for arithmetic.
template <class Op>
static APY_INLINE void
combine_fixed_limbs(apy_limb_t* dst, const apy_limb_t* rhs, std::size_t limbs)
{
    if constexpr (std::is_same_v<Op, std::plus<>>) {
        apy_addition_same_length(dst, dst, rhs, limbs);
    } else if constexpr (std::is_same_v<Op, std::minus<>>) {
        apy_subtraction_same_length(dst, dst, rhs, limbs);
    } else {
        std::transform(dst, dst + limbs, rhs, dst, Op {});
    }
}

//! Sign-extension limb of a nonempty two's-complement value.
template <class It> static APY_INLINE apy_limb_t fixed_sign_extension(It end)
{
    return apy_limb_signed_t(*std::prev(end)) >> (APY_LIMB_SIZE_BITS - 1);
}

//! Select an in-place quantizer once per batch. The input is sign-extended to
//! the working width; overflow is applied separately, after rounding.
template <LimbWidth WIDTH, typename Apply>
static APY_INLINE void with_fixed_quantizer(
    int bits,
    int left_shift,
    QuantizationMode mode,
    Rnd64FuncPtr_t get_random_uint64,
    Apply apply
)
{
    if (left_shift >= 0) {
        // Only JAM modifies an exact result. Stochastic modes draw nothing.
        if (mode == QuantizationMode::JAM) {
            return apply([=](auto begin, auto end) {
                limb_vector_lsl<WIDTH>(begin, end, left_shift);
                *begin |= 1;
            });
        }
        return apply([=](auto begin, auto end) {
            limb_vector_lsl<WIDTH>(begin, end, left_shift);
        });
    }

    const unsigned shift = unsigned(-left_shift);
    const auto discarded = [=](auto begin, auto end) {
        return limb_vector_or_reduce<WIDTH>(
            begin, end, std::min(shift, unsigned(bits))
        );
    };

    // Decide from the unshifted value, but increment only after shifting so
    // rounding cannot overflow the working width.
    const auto round_up_if = [&](auto increment) {
        apply([=](auto begin, auto end) {
            const bool inc = increment(begin, end);
            limb_vector_asr<WIDTH>(begin, end, shift);
            if (inc) {
                limb_vector_increment<WIDTH>(begin, end);
            }
        });
    };
    const auto nearest = [&](auto tie_up) {
        if (shift > unsigned(bits)) {
            return apply([](auto begin, auto end) { std::fill(begin, end, 0); });
        }
        return round_up_if([=](auto begin, auto end) {
            return limb_vector_test_bit<WIDTH>(begin, end, shift - 1)
                && (tie_up(begin, end)
                    || limb_vector_or_reduce<WIDTH>(begin, end, shift - 1));
        });
    };

    // At shift == bits the retained bit is a copy of the sign bit.
    const auto odd = [=](auto begin, auto end) {
        return limb_vector_test_bit<WIDTH>(
            begin, end, std::min(shift, unsigned(bits - 1))
        );
    };
    const auto negative
        = [](auto begin, auto end) { return limb_vector_is_negative(begin, end); };

    switch (mode) {
    case QuantizationMode::TRN:
        return apply([=](auto begin, auto end) {
            limb_vector_asr<WIDTH>(begin, end, shift);
        });
    case QuantizationMode::TRN_INF:
        return round_up_if(discarded);
    case QuantizationMode::TRN_ZERO:
        return round_up_if([=](auto begin, auto end) {
            return negative(begin, end) && discarded(begin, end);
        });
    case QuantizationMode::TRN_MAG:
        return round_up_if(negative);
    case QuantizationMode::TRN_AWAY:
        return round_up_if([=](auto begin, auto end) {
            return !negative(begin, end) && discarded(begin, end);
        });
    case QuantizationMode::RND:
        return nearest([](auto, auto) { return true; });
    case QuantizationMode::RND_ZERO:
        return nearest(negative);
    case QuantizationMode::RND_INF:
        return nearest([=](auto begin, auto end) { return !negative(begin, end); });
    case QuantizationMode::RND_MIN_INF:
        return nearest([](auto, auto) { return false; });
    case QuantizationMode::RND_CONV:
        if constexpr (WIDTH == LimbWidth::SINGLE_LIMB) {
            if (shift < unsigned(bits)) {
                const apy_limb_t half = apy_limb_t(1) << (shift - 1);
                const apy_limb_t mask = (apy_limb_t(1) << shift) - 1;
                return apply([=](auto begin, auto) {
                    const apy_limb_t retained = apy_limb_signed_t(*begin) >> shift;
                    const apy_limb_t low = *begin & mask;
                    // Bias an exact tie upward only when the retained bit is odd.
                    const auto bias = (half - 1) + (retained & 1);
                    *begin = retained + ((low + bias) >> shift);
                });
            }
        }
        return nearest(odd);
    case QuantizationMode::RND_CONV_ODD:
        return nearest([=](auto begin, auto end) { return !odd(begin, end); });
    case QuantizationMode::JAM:
        return apply([=](auto begin, auto end) {
            limb_vector_asr<WIDTH>(begin, end, shift);
            *begin |= 1;
        });
    case QuantizationMode::JAM_UNBIASED:
        return apply([=](auto begin, auto end) {
            const bool jam = discarded(begin, end);
            limb_vector_asr<WIDTH>(begin, end, shift);
            *begin |= apy_limb_t(jam);
        });
    case QuantizationMode::STOCH_EQUAL:
        return round_up_if([=](auto, auto) { return get_random_uint64() & 1; });
    case QuantizationMode::STOCH_WEIGHTED: {
        // For k-bit words, remainder + random carries iff remainder > ~random.
        // Compare low to high to preserve RNG order. The most significant
        // unequal pair decides, without temporary vectors.
        const unsigned last = (shift - 1) / APY_LIMB_SIZE_BITS;
        const unsigned top_bits = (shift - 1) % APY_LIMB_SIZE_BITS + 1;
        const apy_limb_t mask = ~apy_limb_t(0) >> (APY_LIMB_SIZE_BITS - top_bits);
        return round_up_if([=](auto begin, auto end) {
            const auto size = std::size_t(std::distance(begin, end));
            const auto sign = fixed_sign_extension(end);
            bool carry = false;
            for (unsigned i = 0; i <= last; ++i) {
                const apy_limb_t used = i == last ? mask : ~apy_limb_t(0);
                const apy_limb_t low = (i < size ? begin[i] : sign) & used;
                const apy_limb_t threshold = ~get_random_uint64() & used;
                if (low != threshold) {
                    carry = low > threshold;
                }
            }
            return carry;
        });
    }
    default:
        APYTYPES_UNREACHABLE();
    }
}

template <LimbWidth WIDTH = LimbWidth::MULTI_LIMB, class It>
static APY_INLINE void quantize(
    It begin,
    It end,
    int bits,
    int left_shift,
    QuantizationMode mode,
    Rnd64FuncPtr_t get_random_uint64
)
{
    APY_ASSERT(
        WIDTH == LimbWidth::MULTI_LIMB
        || std::distance(begin, end) == std::ptrdiff_t(WIDTH)
    );
    with_fixed_quantizer<WIDTH>(
        bits, left_shift, mode, get_random_uint64, [&](auto quantizer) {
            quantizer(begin, end);
        }
    );
}

/* ********************************************************************************** *
 * *     Fixed-point iterator based in-place overflowing with multi-limb support    * *
 * ********************************************************************************** */

// All overflow operations read the quantized working range but only have to
// normalize the destination limbs. Select the operation and its constants once.
static constexpr auto no_fixed_overflow = [](auto, auto) { };

template <LimbWidth WIDTH = LimbWidth::MULTI_LIMB, typename Apply>
static APY_INLINE void with_fixed_wrap(int bits, Apply apply)
{
    const unsigned used = bits % APY_LIMB_SIZE_BITS;
    if (!used) {
        return apply(no_fixed_overflow);
    }
    const auto ms = WIDTH == LimbWidth::SINGLE_LIMB ? 0 : bits_to_limbs(bits) - 1;
    const unsigned shift = APY_LIMB_SIZE_BITS - used;
    apply([=](auto begin, auto) {
        begin[ms] = apy_limb_signed_t(begin[ms] << shift) >> shift;
    });
}

// One-off conversions use the same wrap operation as batched casts.
template <class It>
static APY_INLINE void _overflow_twos_complement(It begin, It end, int bits, int)
{
    with_fixed_wrap(bits, [&](auto wrap) { wrap(begin, end); });
}

template <OverflowMode MODE>
static constexpr std::integral_constant<OverflowMode, MODE> fixed_overflow_tag {};

//! Supply both the cast operation and its mode so a MAC can specialize the sum too.
template <LimbWidth WIDTH, typename Apply>
static APY_INLINE void
with_fixed_nonwrap_overflow(int bits, OverflowMode mode, Apply apply)
{
    const auto ms = WIDTH == LimbWidth::SINGLE_LIMB ? 0 : bits_to_limbs(bits) - 1;
    const unsigned sign_bit = (bits - 1) % APY_LIMB_SIZE_BITS;
    const apy_limb_t mask = (apy_limb_t(1) << sign_bit) - 1;
    if (mode == OverflowMode::NUMERIC_STD) {
        return apply(
            fixed_overflow_tag<OverflowMode::NUMERIC_STD>, [=](auto begin, auto end) {
                begin[ms] = (begin[ms] & mask) | (fixed_sign_extension(end) & ~mask);
            }
        );
    }
    // Complement negative values so both signs use the same bound. All
    // limbs above the destination must be copies of the original sign.
    const auto exceeds_range = [=](auto begin, auto end, std::size_t top) {
        const auto sign = fixed_sign_extension(end);
        const auto matches_sign = [=](apy_limb_t v) { return v == sign; };
        return (begin[top] ^ sign) > mask
            || !std::all_of(begin + top + 1, end, matches_sign);
    };
    if (mode == OverflowMode::ERROR) {
        return apply(
            fixed_overflow_tag<OverflowMode::ERROR>, [=](auto begin, auto end) {
                if (exceeds_range(begin, end, ms)) {
                    throw std::overflow_error("Fixed-point overflow during cast");
                }
            }
        );
    }
    if (mode != OverflowMode::SAT) {
        throw NotImplementedException("Unknown fixed-point overflow mode");
    }

    constexpr auto sat = fixed_overflow_tag<OverflowMode::SAT>;
    if constexpr (WIDTH == LimbWidth::SINGLE_LIMB) {
        const auto limit = apy_limb_signed_t(mask);
        return apply(sat, [=](auto begin, auto) {
            *begin = std::clamp(apy_limb_signed_t(*begin), ~limit, limit);
        });
    } else {
        const auto saturate = [=](auto begin, auto end, std::size_t top) {
            if (exceeds_range(begin, end, top)) {
                const auto sign = fixed_sign_extension(end);
                std::fill_n(begin, top, ~sign);
                begin[top] = mask ^ sign;
            }
        };
        if constexpr (WIDTH == LimbWidth::DOUBLE_LIMB) {
            // Constant bounds eliminate the scan and fill loops in both cases.
            if (ms == 1) {
                return apply(sat, [=](auto begin, auto) {
                    saturate(begin, begin + 2, 1);
                });
            }
            return apply(sat, [=](auto begin, auto) { saturate(begin, begin + 2, 0); });
        } else {
            return apply(sat, [=](auto begin, auto end) { saturate(begin, end, ms); });
        }
    }
}

/* ********************************************************************************** *
 * *    Fixed-point iterator based casting with quantization and overflowing        * *
 * ********************************************************************************** */

//! Test saturation in the source scale, before shifting can discard the sign.
static APY_INLINE auto
saturating_word_left_shift(int bits, unsigned shift, QuantizationMode mode)
{
    const auto max_value = apy_limb_signed_t((apy_limb_t(1) << (bits - 1)) - 1);
    // At or beyond the destination width only zero fits. Capping the shift
    // then has no effect on that value, and avoids a shift by the limb width.
    const unsigned word_shift = std::min(shift, unsigned(bits - 1));
    const auto max_input = max_value >> word_shift;
    const auto min_input = shift >= unsigned(bits) ? 0 : ~max_input;
    // JAM sets bit zero even on a left shift. In a one-bit format +1 saturates to 0.
    const apy_limb_t jam = mode == QuantizationMode::JAM && bits > 1;
    return [=](apy_limb_t word) -> apy_limb_t {
        const auto value = apy_limb_signed_t(word);
        const auto shifted = (word << word_shift) | jam;
        const auto lower_clamped = value < min_input ? ~max_value : shifted;
        return value > max_input ? max_value : lower_clamped;
    };
}

//! Reserve a carry bit when rounding right. Even a shift past the sign
//! bit may produce +1 (e.g. JAM), which needs two signed bits.
static APY_INLINE bool fixed_cast_fits(int src_bits, int left_shift, int dst_bits)
{
    const int growth = left_shift + int(left_shift < 0);
    return dst_bits >= 2 && dst_bits - src_bits >= growth;
}

//! Select overflow once per batch. Batched casts also specialize the loop
//! on the quantizer; one-off conversions can dispatch at the point of use.
template <LimbWidth WIDTH, bool SPECIALIZE_QUANTIZATION = false, typename Apply>
static APY_INLINE void with_fixed_cast(
    int src_bits,
    int left_shift,
    int dst_bits,
    QuantizationMode q_mode,
    OverflowMode v_mode,
    Apply apply
)
{
    const auto use = [&](auto overflow_value) {
        if (left_shift == 0 && q_mode != QuantizationMode::JAM) {
            return apply(overflow_value);
        }
        if constexpr (SPECIALIZE_QUANTIZATION) {
            with_fixed_quantizer<WIDTH>(
                src_bits, left_shift, q_mode, rnd64_fx, [&](auto quantizer) {
                    apply([=](auto begin, auto end) {
                        quantizer(begin, end);
                        overflow_value(begin, end);
                    });
                }
            );
        } else {
            apply([=](auto begin, auto end) {
                quantize<WIDTH>(begin, end, src_bits, left_shift, q_mode, rnd64_fx);
                overflow_value(begin, end);
            });
        }
    };

    if (fixed_cast_fits(src_bits, left_shift, dst_bits)) {
        return use(no_fixed_overflow);
    }
    if constexpr (WIDTH == LimbWidth::SINGLE_LIMB) {
        if (v_mode == OverflowMode::SAT && left_shift > 0) {
            const auto sat = saturating_word_left_shift(dst_bits, left_shift, q_mode);
            return apply([=](auto begin, auto) { *begin = sat(*begin); });
        }
    }
    if (v_mode == OverflowMode::WRAP) {
        return with_fixed_wrap<WIDTH>(dst_bits, use);
    }
    with_fixed_nonwrap_overflow<WIDTH>(dst_bits, v_mode, [&](auto, auto overflow) {
        use(overflow);
    });
}

//! Cast contiguous real values (or the interleaved components of complex values).
//! The destination has working_limbs - dst_limbs extra limbs after its last item.
static inline void fixed_point_cast_array(
    const apy_limb_t* src,
    apy_limb_t* dst,
    std::size_t n,
    std::size_t src_limbs,
    std::size_t dst_limbs,
    std::size_t working_limbs,
    int src_bits,
    int src_int_bits,
    int dst_bits,
    int dst_int_bits,
    QuantizationMode q_mode,
    OverflowMode v_mode
)
{
    const int left_shift = (dst_bits - dst_int_bits) - (src_bits - src_int_bits);
    with_limb_width(working_limbs, [&](auto width) {
        using Width = decltype(width);
        with_fixed_cast<Width::value, true>(
            src_bits, left_shift, dst_bits, q_mode, v_mode, [&](auto cast) {
                for (std::size_t i = 0; i < n; ++i) {
                    if constexpr (Width::value == LimbWidth::SINGLE_LIMB) {
                        apy_limb_t word = src[i];
                        cast(&word, &word + 1);
                        dst[i] = word;
                    } else {
                        const auto limbs = Width::value == LimbWidth::DOUBLE_LIMB
                            ? 2
                            : working_limbs;
                        if constexpr (Width::value == LimbWidth::DOUBLE_LIMB) {
                            dst[0] = src[0];
                            dst[1] = src_limbs == 2
                                ? src[1]
                                : apy_limb_signed_t(src[0]) >> (APY_LIMB_SIZE_BITS - 1);
                        } else {
                            limb_vector_copy_n_sign_extend(src, src_limbs, dst, limbs);
                        }
                        cast(dst, dst + limbs);
                        src += src_limbs;
                        dst += dst_limbs;
                    }
                }
            }
        );
    });
}

//! Working width for a cast. WRAP discards high bits; one-word SAT checks
//! bounds before left shifting. Other cases preserve the full rescaled value.
static APY_INLINE int fixed_point_cast_bits(
    int src_bits, int src_int_bits, int dst_bits, int dst_int_bits, OverflowMode mode
)
{
    const int bits = std::max(src_bits, dst_bits);
    if (mode == OverflowMode::WRAP
        || (mode == OverflowMode::SAT && unsigned(bits) <= APY_LIMB_SIZE_BITS)) {
        return bits;
    }
    return std::max({ src_bits, dst_bits, src_int_bits + (dst_bits - dst_int_bits) });
}

/*!
 * General casting method for fixed-point numbers. General casting can perform both
 * quantization and overflowing. The size of the output region
 * (`std::distance(dst_begin, dst_end)`) must be greater than or equal to the size of
 * the input region (`std::distance(src_begin, src_end)`) and must have the working
 * width required by `fixed_point_cast_bits()` for the chosen overflow mode,
 * even when the output bit-specifiers are smaller than the input bit-specifiers
 * (hence the name unsafe).
 */
template <typename RANDOM_ACCESS_ITERATOR_IN, typename RANDOM_ACCESS_ITERATOR_OUT>
static APY_INLINE void fixed_point_cast_unsafe(
    RANDOM_ACCESS_ITERATOR_IN src_begin,
    RANDOM_ACCESS_ITERATOR_IN src_end,
    RANDOM_ACCESS_ITERATOR_OUT dst_begin,
    RANDOM_ACCESS_ITERATOR_OUT dst_end,
    int src_bits,
    int src_int_bits,
    int dst_bits,
    int dst_int_bits,
    QuantizationMode q_mode,
    OverflowMode v_mode
)
{
    APY_ASSERT(std::distance(src_begin, src_end) <= std::distance(dst_begin, dst_end));

    const int left_shift = (dst_bits - dst_int_bits) - (src_bits - src_int_bits);
    // Test the working width, not just dst_bits: a left shift may need extra
    // limbs to preserve the sign and magnitude until overflow is applied.
    with_limb_width(std::distance(dst_begin, dst_end), [&](auto width) {
        if constexpr (decltype(width)::value == LimbWidth::SINGLE_LIMB) {
            *dst_begin = *src_begin;
        } else {
            limb_vector_copy_sign_extend(src_begin, src_end, dst_begin, dst_end);
        }
        with_fixed_cast<decltype(width)::value>(
            src_bits, left_shift, dst_bits, q_mode, v_mode, [&](auto cast) {
                cast(dst_begin, dst_end);
            }
        );
    });
}

template <typename RANDOM_ACCESS_ITERATOR_IN, typename RANDOM_ACCESS_ITERATOR_OUT>
static APY_INLINE void fixed_point_cast(
    RANDOM_ACCESS_ITERATOR_IN src_begin,
    RANDOM_ACCESS_ITERATOR_IN src_end,
    RANDOM_ACCESS_ITERATOR_OUT dst_begin,
    RANDOM_ACCESS_ITERATOR_OUT dst_end,
    int src_bits,
    int src_int_bits,
    int dst_bits,
    int dst_int_bits,
    QuantizationMode q_mode,
    OverflowMode v_mode
)
{
    const auto FX_CAST_UNSAFE = [&](auto begin, auto end, auto d_begin, auto d_end) {
        fixed_point_cast_unsafe(
            begin,
            end,
            d_begin,
            d_end,
            src_bits,
            src_int_bits,
            dst_bits,
            dst_int_bits,
            q_mode,
            v_mode
        );
    };

    const auto tmp_limbs = std::max(
        std::distance(src_begin, src_end),
        std::ptrdiff_t(bits_to_limbs(fixed_point_cast_bits(
            src_bits, src_int_bits, dst_bits, dst_int_bits, v_mode
        )))
    );
    if (tmp_limbs <= std::distance(dst_begin, dst_end)) {
        FX_CAST_UNSAFE(src_begin, src_end, dst_begin, dst_end);
    } else {
        ScratchVector<apy_limb_t, 8> res(tmp_limbs);
        FX_CAST_UNSAFE(src_begin, src_end, std::begin(res), std::end(res));
        std::copy_n(std::begin(res), bits_to_limbs(dst_bits), dst_begin);
    }
}

/*!
 * Casting when there is known before hand that no quantization or overflowing will
 * occur. Takes `left_shift_amount` which is the destination fractional bits minus the
 * source fractional bits.
 */
template <typename RANDOM_ACCESS_ITERATOR_IN, typename RANDOM_ACCESS_ITERATOR_OUT>
static APY_INLINE void _cast_no_quantize_no_overflow(
    RANDOM_ACCESS_ITERATOR_IN src_begin,
    RANDOM_ACCESS_ITERATOR_IN src_end,
    RANDOM_ACCESS_ITERATOR_OUT dst_begin,
    RANDOM_ACCESS_ITERATOR_OUT dst_end,
    unsigned int left_shift_amount
)
{
    // Copy data into the result region and sign extend
    limb_vector_copy_sign_extend(src_begin, src_end, dst_begin, dst_end);

    // Shift data into position
    limb_vector_lsl(dst_begin, dst_end, left_shift_amount);
}

/*!
 * Casting when there is known before hand that no quantization or overflowing will
 * occur. Takes `left_shift_amount` which is the destination fractional bits minus the
 * source fractional bits.
 */
template <typename RANDOM_ACCESS_ITERATOR_IN, typename RANDOM_ACCESS_ITERATOR_OUT>
static APY_INLINE void _cast_no_quantize_no_overflow(
    RANDOM_ACCESS_ITERATOR_IN src,
    RANDOM_ACCESS_ITERATOR_OUT dst,
    std::size_t src_limbs,
    std::size_t dst_limbs,
    std::size_t n_items,
    unsigned int left_shift_amount
)
{

    /*
     * Specialization #1: `src` and `dst` have equally many limbs
     */
    if (src_limbs == dst_limbs) {
        if (left_shift_amount > 0) {
            if (src_limbs == 1) { /* src_limbs == dst_limbs == 1 */
                VECTORIZE_LOOP
                for (std::size_t i = 0; i < n_items; i++) {
                    dst[i] = src[i] << left_shift_amount;
                }
            } else if (src_limbs == 2) {
                for (std::size_t i = 0; i < n_items; ++i) {
                    auto term = dst + 2 * i;
                    std::copy_n(src + 2 * i, 2, term);
                    limb_vector_lsl<LimbWidth::DOUBLE_LIMB>(
                        term, term + 2, left_shift_amount
                    );
                }
            } else {
                // Copy data into the result
                std::copy_n(src, src_limbs * n_items, dst);
                unsigned limb_skip = left_shift_amount / APY_LIMB_SIZE_BITS;
                unsigned limb_shift = left_shift_amount % APY_LIMB_SIZE_BITS;
                for (std::size_t i = 0; i < n_items; i++) {
                    limb_vector_lsl_inner(
                        dst + (i + 0) * dst_limbs,
                        dst + (i + 1) * dst_limbs,
                        limb_skip,
                        limb_shift
                    );
                }
            }
        } else {
            // Copy data into the result
            std::copy_n(src, src_limbs * n_items, dst);
        }

        return; // early return specialization #1
    }

    /*
     * General case: `dst_limbs > src_limbs`
     */
    if (left_shift_amount > 0) {
        for (std::size_t i = 0; i < n_items; i++) {
            _cast_no_quantize_no_overflow(
                src + (i + 0) * src_limbs, // src_begin
                src + (i + 1) * src_limbs, // src_end
                dst + (i + 0) * dst_limbs, // dst_begin,
                dst + (i + 1) * dst_limbs, // dst_end
                left_shift_amount          // left_shift_amount
            );
        }
    } else {
        for (std::size_t i = 0; i < n_items; i++) {
            limb_vector_copy_sign_extend(
                src + (i + 0) * src_limbs, // src_begin
                src + (i + 1) * src_limbs, // src_end
                dst + (i + 0) * dst_limbs, // dst_begin,
                dst + (i + 1) * dst_limbs  // dst_end
            );
        }
    }
}

/* ********************************************************************************** *
 * *     Fixed-point iterator based arithmetic functions with multi-limb support    * *
 * ********************************************************************************** */

#ifdef APY_HAVE_WIDE_LIMB
//! Sign-extend a one- or two-limb fixed-point value.
static APY_INLINE apy_wide_limb_signed_t
fixed_load_wide(const apy_limb_t* src, std::size_t limbs)
{
    APY_ASSERT(limbs == 1 || limbs == 2);
    return limbs == 1 ? apy_limb_signed_t(src[0])
                      : apy_wide_limb_signed_t(apy_load_two(src));
}

//! Shift unsigned bits, then divide as signed integers to truncate toward zero.
static APY_INLINE apy_wide_limb_signed_t
fixed_divide_wide(apy_wide_limb_signed_t num, apy_wide_limb_signed_t den, int shift)
{
    return apy_wide_limb_signed_t(apy_wide_limb_t(num) << shift) / den;
}

//! Divide consecutive real components by a common nonzero denominator.
static APY_INLINE void fixed_divide_wide_by_scalar(
    apy_limb_t* dst,
    const apy_limb_t* src,
    std::size_t src_limbs,
    std::size_t count,
    apy_wide_limb_signed_t den,
    int shift
)
{
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < count; ++i) {
        const auto num = fixed_load_wide(src + i * src_limbs, src_limbs);
        apy_store_two(dst + 2 * i, fixed_divide_wide(num, den, shift));
    }
}
#endif

//! Write a full-width fixed-point quotient from unsigned magnitudes.
template <typename Out, typename NumIt, typename DenIt>
static APY_INLINE void write_fixed_quotient(
    Out dst,
    std::size_t limbs,
    NumIt numerator,
    DenIt denominator,
    std::size_t den_limbs,
    const APyDivInverse& inv,
    bool negative
)
{
    apy_unsigned_division_preinverted(
        dst, numerator, numerator + limbs, denominator, denominator + den_limbs, &inv
    );
    // Unsigned division writes only limbs - den_limbs + 1 low limbs.
    std::fill(dst + (limbs - den_limbs + 1), dst + limbs, apy_limb_t(0));
    if (negative) {
        limb_vector_negate_inplace(dst, dst + limbs);
    }
}

//! Iterator-based multi-limb two's complement fixed-point division using a
//! divisor prepared by APyDivInverse::prepare_inplace. The first `quotient_limbs`
//! limbs of scratch hold the shifted absolute numerator, disjoint from the divisor.
template <
    typename RANDOM_ACCESS_ITERATOR_IN1,
    typename RANDOM_ACCESS_ITERATOR_IN2,
    typename RANDOM_ACCESS_ITERATOR_OUT>
static APY_INLINE void fixed_point_division_precomputed_denominator(
    RANDOM_ACCESS_ITERATOR_OUT quotient,
    RANDOM_ACCESS_ITERATOR_IN1 numerator_begin,
    RANDOM_ACCESS_ITERATOR_IN1 numerator_end,
    RANDOM_ACCESS_ITERATOR_IN2 abs_den_begin,
    std::size_t den_significant_limbs,
    const APyDivInverse& inv,
    bool denominator_negative,
    int denominator_bits,
    std::size_t quotient_limbs,
    ScratchVector<apy_limb_t, 16>& scratch
)
{
    const std::size_t numerator_limbs = std::distance(numerator_begin, numerator_end);
    APY_ASSERT(den_significant_limbs > 0);
    APY_ASSERT(quotient_limbs >= numerator_limbs);

    // Compute absolute value of numerator
    auto abs_num_begin = std::begin(scratch);
    auto abs_num_end = abs_num_begin + quotient_limbs;
    bool sign_num = limb_vector_abs(numerator_begin, numerator_end, abs_num_begin);
    // The absolute-value copy overwrote the low limbs; only the padding needs clearing.
    std::fill(abs_num_begin + numerator_limbs, abs_num_end, apy_limb_t(0));

    // Left-shift numerator by denominator bits
    limb_vector_lsl(abs_num_begin, abs_num_end, denominator_bits);

    write_fixed_quotient(
        quotient,
        quotient_limbs,
        abs_num_begin,
        abs_den_begin,
        den_significant_limbs,
        inv,
        sign_num != denominator_negative
    );
}

//! Iterator-based multi-limb two's complement fixed-point division. Computes the
//! quotient of numerator by denominator using unsigned division after taking absolute
//! values. The scratch vector must have space for at least `quotient_limbs +
//! denominator_limbs` limbs. The first `quotient_limbs` hold the shifted absolute
//! numerator and may be overwritten by division. The rest hold the absolute
//! denominator, which can be normalized in place without modifying the input.
template <
    typename RANDOM_ACCESS_ITERATOR_IN1,
    typename RANDOM_ACCESS_ITERATOR_IN2,
    typename RANDOM_ACCESS_ITERATOR_OUT>
static APY_INLINE void fixed_point_division_generic(
    RANDOM_ACCESS_ITERATOR_OUT quotient,
    RANDOM_ACCESS_ITERATOR_IN1 numerator_begin,
    RANDOM_ACCESS_ITERATOR_IN1 numerator_end,
    RANDOM_ACCESS_ITERATOR_IN2 denominator_begin,
    RANDOM_ACCESS_ITERATOR_IN2 denominator_end,
    int denominator_bits,
    std::size_t quotient_limbs,
    ScratchVector<apy_limb_t, 16>& scratch
)
{
    std::size_t denominator_limbs = std::distance(denominator_begin, denominator_end);

    auto abs_den_begin = std::begin(scratch) + quotient_limbs;
    auto abs_den_end = abs_den_begin + denominator_limbs;

    // Compute absolute value of denominator
    bool sign_den = limb_vector_abs(denominator_begin, denominator_end, abs_den_begin);

    // Prepare the divisor from its significant limbs, not its storage width.
    std::size_t den_significant_limbs = significant_limbs(abs_den_begin, abs_den_end);
    const auto inv
        = APyDivInverse::prepare_inplace(&*abs_den_begin, den_significant_limbs);

    fixed_point_division_precomputed_denominator(
        quotient,
        numerator_begin,
        numerator_end,
        abs_den_begin,
        den_significant_limbs,
        inv,
        sign_den,
        denominator_bits,
        quotient_limbs,
        scratch
    );
}

//! Multiply a wide two's-complement value by a signed single limb.
static APY_INLINE void signed_product_single_limb(
    apy_limb_t* dst,
    std::size_t dst_limbs,
    const apy_limb_t* wide,
    std::size_t wide_limbs,
    apy_limb_t narrow
)
{
    APY_ASSERT(dst_limbs == wide_limbs || dst_limbs == wide_limbs + 1);
    const auto multiplier = apy_limb_signed_t(narrow);
    apy_limb_t carry = 0;
    for (std::size_t j = 0; j < wide_limbs; ++j) {
        const auto [high, low] = long_signed_unsigned_mult(multiplier, wide[j]);
        dst[j] = low + carry;
        // The incoming carry is signed; include its sign extension in the high limb.
        carry = high - (carry >> (APY_LIMB_SIZE_BITS - 1)) + (dst[j] < low);
    }
    if (dst_limbs > wide_limbs) {
        const bool negative = apy_limb_signed_t(wide[wide_limbs - 1]) < 0;
        dst[wide_limbs] = carry - (negative ? narrow : 0);
    }
}

//! Write a full-precision fixed-point product directly to non-aliasing storage.
static APY_INLINE void signed_fixed_point_product(
    apy_limb_t* dst,
    std::size_t dst_limbs,
    const apy_limb_t* lhs,
    std::size_t lhs_limbs,
    const apy_limb_t* rhs,
    std::size_t rhs_limbs
)
{
    if (lhs_limbs < rhs_limbs) {
        std::swap(lhs, rhs);
        std::swap(lhs_limbs, rhs_limbs);
    }
    if (rhs_limbs == 1) {
        signed_product_single_limb(dst, dst_limbs, lhs, lhs_limbs, *rhs);
    } else {
        apy_signed_multiplication(dst, dst_limbs, lhs, lhs_limbs, rhs, rhs_limbs);
    }
}

// The sum or difference of two products may need one more limb than either
// product. Sign-extend each term before combining them in that wider format.
static APY_INLINE void signed_component_product(
    apy_limb_t* dst,
    std::size_t dst_limbs,
    const apy_limb_t* lhs,
    std::size_t lhs_limbs,
    const apy_limb_t* rhs,
    std::size_t rhs_limbs
)
{
    const auto full = lhs_limbs + rhs_limbs;
    APY_ASSERT(dst_limbs >= full - 1);
    signed_fixed_point_product(
        dst, std::min(dst_limbs, full), lhs, lhs_limbs, rhs, rhs_limbs
    );
    if (dst_limbs > full) {
        const auto extension
            = apy_limb_signed_t(dst[full - 1]) < 0 ? ~apy_limb_t(0) : 0;
        std::fill(dst + full, dst + dst_limbs, extension);
    }
}

//! Add an already cast product to the accumulator, without rounding it again.
template <OverflowMode MODE>
static APY_INLINE void accumulate_fixed_product(
    apy_limb_t* acc, const apy_limb_t* term, std::size_t limbs, apy_limb_t sign_bit
)
{
    static_assert(MODE != OverflowMode::WRAP);
    const auto top = limbs - 1;
    const auto previous = acc[top];
    apy_inplace_addition_same_length(acc, term, limbs);

    // Equal-sign operands overflow when the sum changes sign at the configured
    // width. This also works when there is no spare bit in the top limb.
    if ((previous ^ acc[top]) & (term[top] ^ acc[top]) & sign_bit) {
        if constexpr (MODE == OverflowMode::ERROR) {
            throw std::overflow_error("Fixed-point overflow during accumulation");
        } else {
            const auto sign = fixed_sign_extension(term + limbs);
            const auto mask = sign_bit - 1;
            if constexpr (MODE == OverflowMode::NUMERIC_STD) {
                // Restore the exact sum's sign without changing its low bits.
                acc[top] = (acc[top] & mask) | (sign & ~mask);
            } else {
                std::fill_n(acc, top, ~sign);
                acc[top] = mask ^ sign;
            }
        }
    }
}

//! Select both modes before the MAC loop. Each component is rounded once, then
//! added at the accumulator width, which can be narrower than the product.
template <LimbWidth WIDTH, OverflowMode MODE, typename Overflow, typename Apply>
static APY_INLINE void with_fixed_product_accumulator(
    int bits,
    int left_shift,
    const APyFixedAccumulatorOption& mode,
    Overflow overflow,
    Apply apply
)
{
    const bool exact = left_shift == 0 && mode.quantization != QuantizationMode::JAM;
    const bool check = !fixed_cast_fits(bits, left_shift, mode.bits);
    const auto sign_bit = apy_limb_t(1) << ((mode.bits - 1) % APY_LIMB_SIZE_BITS);

    const auto use = [&](auto cast) {
        if constexpr (MODE == OverflowMode::WRAP) {
            // Addition modulo 2^bits only needs wrapping at the end.
            apply(
                [&](auto acc, auto term, auto width, auto limbs) {
                    cast(term, term + width);
                    apy_inplace_addition_same_length(acc, term, limbs);
                },
                [&](auto begin, auto end) {
                    with_fixed_wrap<WIDTH>(mode.bits, [&](auto wrap) {
                        wrap(begin, end);
                    });
                }
            );
        } else {
            apply(
                [&](auto acc, auto term, auto width, auto limbs) {
                    cast(term, term + width);
                    accumulate_fixed_product<MODE>(acc, term, limbs, sign_bit);
                },
                no_fixed_overflow
            );
        }
    };

    if (exact) {
        if constexpr (MODE == OverflowMode::SAT) {
            // With a spare sign bit the sum fits the working limbs. Clamp it
            // directly, after saturating the product if it can exceed the range.
            if (mode.bits % APY_LIMB_SIZE_BITS
                && bits_to_limbs(bits) <= bits_to_limbs(mode.bits)) {
                const auto clamp = [&](auto value, auto width) {
                    if constexpr (WIDTH == LimbWidth::SINGLE_LIMB) {
                        overflow(value, value + width);
                    } else {
                        // The top limb alone determines whether the value
                        // lies outside [-sign_bit, sign_bit).
                        if (value[width - 1] + sign_bit >= 2 * sign_bit) {
                            const auto sign = fixed_sign_extension(value + width);
                            std::fill_n(value, width - 1, ~sign);
                            value[width - 1] = (sign_bit - 1) ^ sign;
                        }
                    }
                };
                const auto saturating_add = [&](auto cast) {
                    apply(
                        [&](auto acc, auto term, auto width, auto) {
                            cast(term, width);
                            apy_inplace_addition_same_length(acc, term, width);
                            clamp(acc, width);
                        },
                        no_fixed_overflow
                    );
                };
                if (check) {
                    return saturating_add(clamp);
                }
                return saturating_add(no_fixed_overflow);
            }
        }
        if (!check) {
            return use(no_fixed_overflow);
        }
        return use(overflow);
    }
    if constexpr (WIDTH == LimbWidth::SINGLE_LIMB && MODE == OverflowMode::SAT) {
        if (left_shift > 0 && check) {
            const auto sat
                = saturating_word_left_shift(mode.bits, left_shift, mode.quantization);
            return use([=](auto begin, auto) { *begin = sat(*begin); });
        }
    }
    with_fixed_quantizer<WIDTH>(
        bits, left_shift, mode.quantization, rnd64_fx, [&](auto quantizer) {
            use([&](auto begin, auto end) {
                quantizer(begin, end);
                if (check) {
                    overflow(begin, end);
                }
            });
        }
    );
}

template <LimbWidth WIDTH, typename Apply>
static APY_INLINE void with_fixed_product_accumulator(
    int bits, int left_shift, const APyFixedAccumulatorOption& mode, Apply apply
)
{
    const auto select = [&](auto tag, auto overflow) {
        with_fixed_product_accumulator<WIDTH, decltype(tag)::value>(
            bits, left_shift, mode, overflow, apply
        );
    };
    if (mode.overflow == OverflowMode::WRAP) {
        return select(fixed_overflow_tag<OverflowMode::WRAP>, no_fixed_overflow);
    }
    with_fixed_nonwrap_overflow<WIDTH>(mode.bits, mode.overflow, select);
}

template <typename Task>
static inline void run_fixed_matmul_tasks(
    std::size_t columns,
    const std::optional<APyFixedAccumulatorOption>& mode,
    Task& task
)
{
    auto& thread_pool = get_thread_pool();
#ifndef __EMSCRIPTEN__
    if (mode && mode->overflow == OverflowMode::ERROR) {
        // Detached tasks discard exceptions. Wait for all users of the column
        // caches before rethrowing a worker's exception on the calling thread.
        auto tasks = thread_pool.submit_loop(0, columns, task);
        tasks.wait();
        return tasks.get();
    }
#endif
    thread_pool.detach_loop(0, columns, task);
    thread_pool.wait();
}

struct FixedPointInnerProduct {
    explicit FixedPointInnerProduct(
        const APyFixedSpec& src1_spec,
        const APyFixedSpec& src2_spec,
        const APyFixedSpec& dst_spec,
        const std::optional<APyFixedAccumulatorOption> acc_mode
    )
        : src1_limbs { bits_to_limbs(src1_spec.bits) }
        , src2_limbs { bits_to_limbs(src2_spec.bits) }
        , dst_limbs { bits_to_limbs(dst_spec.bits) }
        , acc_mode { acc_mode }
    {
        if (!acc_mode.has_value()) {
            if (dst_limbs == 1) {
                // Specialization #1: the resulting number of limbs is exactly one and
                // no accumulator mode has been set. Use the SIMD inner product.
                APY_ASSERT(src1_limbs == 1);
                APY_ASSERT(src2_limbs == 1);
                f = &FixedPointInnerProduct::inner_product_simd;
                return;
            } else if (dst_limbs == 2 && src1_limbs == 1 && src2_limbs == 1) {
                // Special case #2: resulting elements fit into two limbs, and
                // each argument element fits into a single limb.
                f = &FixedPointInnerProduct::inner_product_one_limb_src_two_limb_dst;
                return;
            }
            if (dst_limbs == 2) {
                // Two wide inputs already need more than two limbs for an exact
                // product.
                APY_ASSERT(src1_limbs + src2_limbs == 3);
                f = src1_limbs == 2
                    ? &FixedPointInnerProduct::inner_product_mixed_two_limbs<true>
                    : &FixedPointInnerProduct::inner_product_mixed_two_limbs<false>;
                return;
            }
            f = &FixedPointInnerProduct::inner_product_mac;
            return;
        }

        // Only a configured accumulator needs the product separately for casting.
        APY_ASSERT(acc_mode->bits == dst_spec.bits);
        APY_ASSERT(acc_mode->int_bits == dst_spec.int_bits);
        product_bits = src1_spec.bits + src2_spec.bits;
        const int product_int_bits = src1_spec.int_bits + src2_spec.int_bits;
        product_left_shift
            = (dst_spec.bits - dst_spec.int_bits) - (product_bits - product_int_bits);
        product_limbs = bits_to_limbs(fixed_point_cast_bits(
            product_bits,
            product_int_bits,
            dst_spec.bits,
            dst_spec.int_bits,
            acc_mode->overflow
        ));
        if (product_limbs == 1) {
            f = &FixedPointInnerProduct::inner_product_one_limb_quantized;
        } else if (product_limbs == 2) {
            // Two wide operands would already require at least three limbs.
            f = src1_limbs == src2_limbs
                ? &FixedPointInnerProduct::inner_product_two_limb_quantized<false>
                : &FixedPointInnerProduct::inner_product_two_limb_quantized<true>;
        } else if (
            acc_mode->overflow == OverflowMode::SAT && product_left_shift == 0
            && acc_mode->quantization != QuantizationMode::JAM
            && product_bits <= dst_spec.bits && src1_limbs == 2 && src2_limbs == 2
            && dst_limbs <= 4
        ) {
            // Short exact products need no cast or scratch buffer. Only the
            // partial sum can saturate, even when it fills the top limb.
            f = dst_limbs == 3 ? &FixedPointInnerProduct::inner_product_saturating<3>
                               : &FixedPointInnerProduct::inner_product_saturating<4>;
        } else {
            product = ScratchVector<apy_limb_t, 16>(product_limbs);
            f = &FixedPointInnerProduct::inner_product_quantized;
        }
    }

    using It = APyBuffer<apy_limb_t>::vector_type::iterator;
    using CIt = APyBuffer<apy_limb_t>::vector_type::const_iterator;

    void operator()(
        CIt src1,
        CIt src2,
        It dst,
        std::size_t N,
        std::size_t M = 1,
        std::size_t DST_STEP = 1
    ) const
    {
        // Matrix-vector multiplication $`A \times b`$, where
        // * A (src1): [ `M` x `N` ]
        // * b (src2): [ `N` x `1` ]
        if (M == 1 && dst_limbs == 1 && !acc_mode) {
            // Convolution requests one dot product per output sample.
            *dst = simd::vector_multiply_accumulate(src1, src2, N);
            return;
        }
        std::invoke(f, this, src1, src2, dst, N, M, DST_STEP);
    }

private:
    void inner_product_simd(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        APY_ASSERT(src1_limbs == 1);
        APY_ASSERT(src2_limbs == 1);
        APY_ASSERT(dst_limbs == 1);
        for (std::size_t m = 0; m < M; m++) {
            dst[m * DST_STEP] = simd::vector_multiply_accumulate(src1 + m * N, src2, N);
        }
    }

    void inner_product_one_limb_src_two_limb_dst(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        APY_ASSERT(src1_limbs == 1);
        APY_ASSERT(src2_limbs == 1);
        APY_ASSERT(dst_limbs == 2);
        for (std::size_t m = 0; m < M; m++) {
            auto A_it = src1 + src1_limbs * N * m;
#ifdef APY_HAVE_WIDE_LIMB
            apy_wide_limb_t acc = 0;
            for (std::size_t n = 0; n < N; n++) {
                const apy_wide_limb_signed_t a = apy_limb_signed_t(A_it[n]);
                const apy_wide_limb_signed_t b = apy_limb_signed_t(src2[n]);
                acc += a * b;
            }
            apy_store_two(&dst[2 * m * DST_STEP], acc);
#else
            /*
             * Microsoft Visual C/C++ compiler (or other unknown compiler)
             */
            auto acc = dst + 2 * m * DST_STEP;
            std::fill_n(acc, 2, 0);
            for (std::size_t n = 0; n < N; n++) {
                auto&& [prod_hi, prod_lo] = long_signed_mult(A_it[n], src2[n]);
                acc[0] += prod_lo;
                acc[1] += prod_hi + (acc[0] < prod_lo);
            }
#endif
        }
    }

    template <bool lhs_wide>
    void inner_product_mixed_two_limbs(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        for (std::size_t m = 0; m < M; ++m) {
            const auto row = src1 + m * N * src1_limbs;
            const auto wide = lhs_wide ? row : src2;
            const auto narrow = lhs_wide ? src2 : row;
            apy_limb_t hi = 0, lo = 0;
            for (std::size_t i = 0; i < N; ++i) {
                const auto [p_hi, p_lo]
                    = apy_mixed_product_low_two(&wide[2 * i], narrow[i]);
                lo += p_lo;
                hi += p_hi + (lo < p_lo);
            }
            auto acc = dst + m * 2 * DST_STEP;
            acc[0] = lo;
            acc[1] = hi;
        }
    }

    void inner_product_mac(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        for (std::size_t m = 0; m < M; ++m) {
            auto row = src1 + m * N * src1_limbs;
            auto acc = dst + m * dst_limbs * DST_STEP;
            std::fill_n(acc, dst_limbs, 0);
            for (std::size_t i = 0; i < N; ++i) {
                apy_signed_multiply_add(
                    &*acc,
                    dst_limbs,
                    &row[i * src1_limbs],
                    src1_limbs,
                    &src2[i * src2_limbs],
                    src2_limbs
                );
            }
        }
    }

    template <std::size_t DST>
    void inner_product_saturating(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        const auto sign_bit = apy_limb_t(1)
            << ((acc_mode->bits - 1) % APY_LIMB_SIZE_BITS);
        for (std::size_t m = 0; m < M; ++m) {
            const auto row = src1 + m * N * 2;
            apy_limb_t acc[DST] {};
            for (std::size_t i = 0; i < N; ++i) {
                apy_limb_t term[DST];
                apy_signed_multiplication(term, DST, &row[2 * i], 2, &src2[2 * i], 2);
                accumulate_fixed_product<OverflowMode::SAT>(acc, term, DST, sign_bit);
            }
            std::copy_n(acc, DST, dst + m * DST * DST_STEP);
        }
    }

    void inner_product_one_limb_quantized(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        with_fixed_product_accumulator<LimbWidth::SINGLE_LIMB>(
            product_bits,
            product_left_shift,
            *acc_mode,
            [&](auto accumulate, auto finish) {
                for (std::size_t m = 0; m < M; ++m) {
                    auto row = src1 + m * N;
                    apy_limb_t acc = 0;
                    for (std::size_t i = 0; i < N; ++i) {
                        apy_limb_t term = row[i] * src2[i];
                        accumulate(&acc, &term, 1, 1);
                    }
                    finish(&acc, &acc + 1);
                    dst[m * DST_STEP] = acc;
                }
            }
        );
    }

    template <bool MIXED>
    void inner_product_two_limb_quantized(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        // Put the two-limb operand first once per row. The product always
        // needs two working limbs, even when the accumulator uses only one.
        const bool swap = MIXED && src2_limbs == 2;
        with_fixed_product_accumulator<LimbWidth::DOUBLE_LIMB>(
            product_bits,
            product_left_shift,
            *acc_mode,
            [&](auto accumulate, auto finish) {
                for (std::size_t m = 0; m < M; ++m) {
                    const auto row = src1 + m * N * src1_limbs;
                    const auto x = swap ? src2 : row;
                    const auto y = swap ? row : src2;
                    apy_limb_t acc[2] {};
                    for (std::size_t i = 0; i < N; ++i) {
                        const auto [hi, lo] = MIXED
                            ? apy_mixed_product_low_two(&x[2 * i], y[i])
                            : long_signed_mult(x[i], y[i]);
                        apy_limb_t term[] = { lo, hi };
                        accumulate(acc, term, 2, dst_limbs);
                    }
                    finish(acc, acc + dst_limbs);
                    std::copy_n(acc, dst_limbs, dst + m * dst_limbs * DST_STEP);
                }
            }
        );
    }

    void inner_product_quantized(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        with_fixed_product_accumulator<LimbWidth::MULTI_LIMB>(
            product_bits,
            product_left_shift,
            *acc_mode,
            [&](auto accumulate, auto finish) {
                for (std::size_t m = 0; m < M; m++) {
                    auto A_it = src1 + src1_limbs * N * m;
                    auto acc = dst + m * dst_limbs * DST_STEP;
                    std::fill_n(acc, dst_limbs, 0);
                    for (std::size_t n = 0; n < N; n++) {
                        signed_component_product(
                            product.data(),
                            product_limbs,
                            &A_it[n * src1_limbs],
                            src1_limbs,
                            &src2[n * src2_limbs],
                            src2_limbs
                        );

                        accumulate(&*acc, product.data(), product_limbs, dst_limbs);
                    }
                    finish(acc, acc + dst_limbs);
                }
            }
        );
    }

    // Pointer `f` to the correct function based on the limb lengths
    void (FixedPointInnerProduct::*f)(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const;

    std::size_t src1_limbs, src2_limbs, dst_limbs, product_limbs = 0;
    std::optional<APyFixedAccumulatorOption> acc_mode;
    int product_bits = 0, product_left_shift = 0;
    mutable ScratchVector<apy_limb_t, 16> product;
};

/* ********************************************************************************** *
 * *                       Fixed-point to and from other types                      * *
 * ********************************************************************************** */

// Non-wrapping conversions must retain the sign and all high bits until after
// rounding. A signed 65-bit source covers every native integer, including uint64.
// Bound the shift to avoid allocating scratch space proportional to the exponent:
// beyond the destination width only the original sign and zero/nonzero matter.
template <typename It>
static inline void fixed_point_from_scaled_word(
    std::uint64_t word,
    bool negative,
    std::int64_t shift,
    It begin,
    It end,
    int bits,
    OverflowMode mode
)
{
    const apy_limb_t src[] = { UINT64_TO_LIMB(word), apy_limb_t(0) - negative };
    const int scale = int(std::clamp<std::int64_t>(shift, -65, bits));
    fixed_point_cast(
        std::begin(src),
        std::end(src),
        begin,
        end,
        65,
        65,
        bits,
        bits - scale,
        QuantizationMode::RND_INF,
        mode
    );
}

// Round the magnitude before applying the sign, leaving only an exact left shift.
// The signed significand fits in 64 bits even when the destination is much wider.
struct FixedDoubleParts {
    std::int64_t significand;
    unsigned left_shift;
};

[[maybe_unused]] static APY_FORCE_INLINE FixedDoubleParts
fixed_double_parts(double value, int frac_bits)
{
    auto [sign, exp, man] = fields_of_double(value);
    if (exp == 2047) {
        throw std::domain_error(fmt::format("Cannot convert {} to fixed-point", value));
    }
    if (exp) {
        man |= std::uint64_t(1) << 52;
    } else {
        exp = 1; // Subnormal: minimum exponent, no hidden bit.
    }

    auto shift = std::int64_t(frac_bits) + exp - 1023 - 52;
    if (shift < 0) {
        // Keep one guard bit for rounding to nearest, ties away from zero.
        man = shift < -53 ? 0 : ((man >> (-shift - 1)) + 1) >> 1;
        shift = 0;
    }
    return { sign ? -std::int64_t(man) : std::int64_t(man), unsigned(shift) };
}

[[maybe_unused]] static APY_FORCE_INLINE apy_limb_t
fixed_point_from_double_single_limb(double value, int frac_bits, unsigned shift_amount)
{
    const auto [man, shift] = fixed_double_parts(value, frac_bits);
    if (shift >= APY_LIMB_SIZE_BITS) {
        return 0;
    }
    const auto aligned = apy_limb_t(man) << shift;
    return apy_limb_signed_t(aligned << shift_amount) >> shift_amount;
}

template <typename RANDOM_ACCESS_IT>
APY_FORCE_INLINE void fixed_point_from_double(
    double value,
    RANDOM_ACCESS_IT begin_it,
    RANDOM_ACCESS_IT end_it,
    int bits,
    int int_bits,
    OverflowMode mode = OverflowMode::WRAP
)
{
    const auto [man, shift] = fixed_double_parts(value, bits - int_bits);
    if (mode != OverflowMode::WRAP) {
        return fixed_point_from_scaled_word(
            std::uint64_t(man), man < 0, shift, begin_it, end_it, bits, mode
        );
    }
    if (shift >= unsigned(bits)) {
        std::fill(begin_it, end_it, 0);
        return;
    }

    // Write the shifted significand directly, with zeros below and sign extension
    // above. Only two limbs (three for 32-bit limbs) can contain significant bits.
    auto dst = begin_it + shift / APY_LIMB_SIZE_BITS;
    if (dst != begin_it) {
        std::fill(begin_it, dst, 0);
    }
    const unsigned offset = shift % APY_LIMB_SIZE_BITS;
    const auto low = std::uint64_t(man) << offset;
    *dst++ = apy_limb_t(low);
    if constexpr (APY_LIMB_SIZE_BITS == 32) {
        if (dst != end_it) {
            *dst++ = apy_limb_t(low >> 32);
        }
    }
    if (dst != end_it) {
        const auto extension = man >> 63;
        *dst++ = apy_limb_t(offset ? man >> (64 - offset) : extension);
        if (dst != end_it) {
            std::fill(dst, end_it, apy_limb_t(extension));
        }
    }
    _overflow_twos_complement(begin_it, end_it, bits, int_bits);
}

template <typename RANDOM_ACCESS_IT> struct FixedPointToDouble {

    FixedPointToDouble(const APyFixedSpec& spec)
        : frac_bits { spec.bits - spec.int_bits }
        , n_limbs { bits_to_limbs(spec.bits) }
    {
        if (n_limbs == 1) {
            // Direct single limb specialization
            f = &FixedPointToDouble::template to_double_direct</*CONSTEXPR_N_LIMBS=*/1>;
#if (COMPILER_LIMB_SIZE == 32)
        } else if (n_limbs == 2) {
            // 32-bit double-limb specialization
            static_assert(APY_LIMB_SIZE_BITS == 32);
            f = &FixedPointToDouble::template to_double_direct</*CONSTEXPR_N_LIMBS=*/2>;
#endif
        } else {
            // General case: initialization of scratch vector is required
            man_vec = ScratchVector<apy_limb_t, 8>(n_limbs);
            f = &FixedPointToDouble::to_double_general;
        }
    }

    double operator()(RANDOM_ACCESS_IT begin, RANDOM_ACCESS_IT end) const
    {
        // Invoke function through pointer to correct variation
        return std::invoke(f, this, begin, end);
    }

private:
    int frac_bits;
    std::size_t n_limbs;
    mutable ScratchVector<apy_limb_t, 8> man_vec;

    // Pointer `f` to the correct function based on the limb lengths
    double (FixedPointToDouble::*f)(RANDOM_ACCESS_IT src1, RANDOM_ACCESS_IT src2) const;

    // Specialization #1: The limb vector can be stored in a single 64-bit unsigned
    // integer, so that we can directly manipulate the mantissa bits without needing to
    // use the limb vector functions. This optimization is for the common case where the
    // total number of bits is less than or equal to 64.
    template <std::size_t CONSTEXPR_N_LIMBS>
    double to_double_direct(RANDOM_ACCESS_IT begin_it, RANDOM_ACCESS_IT end_it) const
    {
        APY_ASSERT(std::distance(begin_it, end_it) == CONSTEXPR_N_LIMBS);

        // Unused argument...
        (void)end_it;

        std::uint64_t man {};
        int exp {};
        bool sign;

        if constexpr (APY_LIMB_SIZE_BITS == 32) {
            man = std::uint64_t(*begin_it);
            if constexpr (CONSTEXPR_N_LIMBS == 1) {
                // Single limb case, need to determine the sign from the single limb and
                // set the upper bits of the mantissa accordingly
                if (man == 0) {
                    return 0.0;
                }
                sign = apy_limb_signed_t(*begin_it) < 0;
                man |= std::uint64_t((-std::int64_t(sign))) << 32;
            } else {
                // Double limb case, concatenate the second limb to the upper bits of
                // the mantissa and determine the sign from the full 64-bit value
                static_assert(CONSTEXPR_N_LIMBS == 2);
                man |= std::uint64_t((*(begin_it + 1))) << 32;
                if (man == 0) {
                    return 0.0;
                }
                sign = std::int64_t(man) < 0;
            }
        } else {
            man = *begin_it;
            if (man == 0) {
                return 0.0;
            }
            sign = std::int64_t(man) < 0;
        }
        // Unsigned negation also handles the minimum signed 64-bit value.
        man = sign ? -man : man;
        unsigned man_leading_zeros = leading_zeros(man);

        // Compute the shift amount and exponent value
        int left_shift_n = 53 - 64 + man_leading_zeros;
        exp = 1023 + 52 - left_shift_n - frac_bits;
        if (exp < 1) {
            // Handle IEEE subnormals
            left_shift_n += exp - 1;
            exp = 0;
        }

        // Shift the mantissa into position and set the mantissa and exponent part
        if (left_shift_n >= 0) {
            man <<= left_shift_n;
        } else {
            int right_shift_n = -left_shift_n;
            int rnd_pow2 = right_shift_n - 1;
            man += std::uint64_t(1) << rnd_pow2;
            int pow2 = right_shift_n + 53;

            if (pow2 < 64 && man >= (std::uint64_t(1) << pow2)) {
                exp++;
                man >>= rnd_pow2;
            } else {
                man >>= right_shift_n;
            }
        }

        // Check for overflow to infinity
        if (exp >= 2047) {
            exp = 2047;
            man = 0;
        }

        // Return the result
        double result {};
        set_sign_of_double(result, sign);
        set_exp_of_double(result, exp);
        set_man_of_double(result, man);
        return result;
    }

    // General case: This to_double conversion function works for any length fixed-point
    // number, but is significantly slower compared to the special cases.
    double to_double_general(RANDOM_ACCESS_IT begin_it, RANDOM_ACCESS_IT end_it) const
    {
        // General case using the full limb vector.
        if (limb_vector_is_zero(begin_it, end_it)) {
            return 0.0;
        }

        bool sign = limb_vector_is_negative(begin_it, end_it);

        limb_vector_abs(begin_it, end_it, std::begin(man_vec));
        unsigned man_leading_zeros
            = limb_vector_leading_zeros(man_vec.begin(), man_vec.end());

        // Compute the shift amount and exponent value
        int left_shift_n = 53 - APY_LIMB_SIZE_BITS * n_limbs + man_leading_zeros;
        int exp = 1023 + 52 - left_shift_n - frac_bits;
        if (exp < 1) {
            // Handle IEEE subnormals
            left_shift_n += exp - 1;
            exp = 0;
        }

        // Shift the mantissa into position and set the mantissa and exponent part
        if (left_shift_n >= 0) {
            limb_vector_lsl(std::begin(man_vec), std::end(man_vec), left_shift_n);
        } else {
            int right_shift_n = -left_shift_n;
            int rnd_pow2 = right_shift_n - 1;
            limb_vector_add_pow2(std::begin(man_vec), std::end(man_vec), rnd_pow2);

            int pow2 = right_shift_n + 53;
            if (limb_vector_gte_pow2(std::begin(man_vec), std::end(man_vec), pow2)) {
                exp++;
                limb_vector_lsr(std::begin(man_vec), std::end(man_vec), rnd_pow2);
            } else {
                limb_vector_lsr(std::begin(man_vec), std::end(man_vec), right_shift_n);
            }
        }
        std::uint64_t man {};
        if constexpr (APY_LIMB_SIZE_BITS == 32) {
            man = std::uint64_t(man_vec[0]);
            man |= std::uint64_t(man_vec[1]) << 32;
        } else {
            man = man_vec[0];
        }

        // Check for overflow to infinity
        if (exp >= 2047) {
            exp = 2047;
            man = 0;
        }

        // Return the result
        double result {};
        set_sign_of_double(result, sign);
        set_exp_of_double(result, exp);
        set_man_of_double(result, man);
        return result;
    }
};

template <typename RANDOM_ACCESS_IT>
static APY_INLINE void fixed_point_round_integer(
    RANDOM_ACCESS_IT begin_it,
    RANDOM_ACCESS_IT end_it,
    unsigned right_shift_amount,
    bool is_negative
)
{
    APY_ASSERT(right_shift_amount > 0);
    const std::size_t bit_capacity
        = std::distance(begin_it, end_it) * APY_LIMB_SIZE_BITS;
    if (right_shift_amount > bit_capacity) {
        std::fill(begin_it, end_it, 0);
        return;
    }

    // Round to nearest with ties away from zero, incrementing after the shift to
    // avoid overflowing the integer before its discarded bits have been removed.
    const bool increment
        = limb_vector_test_bit(begin_it, end_it, right_shift_amount - 1)
        && (!is_negative
            || limb_vector_or_reduce(begin_it, end_it, right_shift_amount - 1));
    if (is_negative) {
        limb_vector_asr(begin_it, end_it, right_shift_amount);
    } else {
        limb_vector_lsr(begin_it, end_it, right_shift_amount);
    }
    if (increment) {
        limb_vector_add_pow2(begin_it, end_it, 0);
    }
}

template <typename RANDOM_ACCESS_IT>
void fixed_point_from_py_integer(
    const nb::int_& value,
    RANDOM_ACCESS_IT begin_it,
    RANDOM_ACCESS_IT end_it,
    int bits,
    int int_bits,
    OverflowMode mode = OverflowMode::WRAP
)
{
    if (mode != OverflowMode::WRAP) {
        // Do not truncate a Python integer to the destination limb count.
        auto src = python_long_to_limb_vec(value);
        src.push_back(apy_limb_t(0) - python_long_is_negative(value));
        const int width = int(src.size() * APY_LIMB_SIZE_BITS);
        fixed_point_cast(
            src.begin(),
            src.end(),
            begin_it,
            end_it,
            width,
            width,
            bits,
            std::max(int_bits, 0),
            QuantizationMode::RND_INF,
            mode
        );
        return;
    }
    // Zero limb vector data
    std::fill(begin_it, end_it, 0);

    const int frac_bits = bits - int_bits;
    // Keep the bits that will be discarded until rounding has been performed.
    auto int_limb_vec
        = python_long_to_limb_vec(value, bits_to_limbs(std::max(bits, int_bits)));
    if (frac_bits < 0) {
        fixed_point_round_integer(
            int_limb_vec.begin(),
            int_limb_vec.end(),
            -frac_bits,
            python_long_is_negative(value)
        );
    }
    std::copy_n(int_limb_vec.begin(), std::distance(begin_it, end_it), begin_it);

    if (frac_bits > 0) {
        limb_vector_lsl(begin_it, end_it, frac_bits);
    }

    _overflow_twos_complement(begin_it, end_it, bits, int_bits);
}

template <typename INT_TYPE, typename RANDOM_ACCESS_IT>
void fixed_point_from_integer(
    const INT_TYPE value,
    RANDOM_ACCESS_IT begin_it,
    RANDOM_ACCESS_IT end_it,
    int bits,
    int int_bits,
    OverflowMode mode = OverflowMode::WRAP
)
{
    static_assert(std::is_integral_v<INT_TYPE>, "`INT_TYPE` must be of integer type");
    APY_ASSERT(begin_it < end_it);

    const int frac_bits = bits - int_bits;
    if (mode != OverflowMode::WRAP) {
        return fixed_point_from_scaled_word(
            std::uint64_t(value), value < 0, frac_bits, begin_it, end_it, bits, mode
        );
    }
    apy_limb_t limb_fill_val = value < 0 ? -1 : 0;

    if constexpr (APY_LIMB_SIZE_BYTES >= sizeof(INT_TYPE)) {
        begin_it[0] = INT_TYPE(value);
        std::fill(begin_it + 1, end_it, limb_fill_val);
        if (frac_bits >= 0) {
            limb_vector_lsl(begin_it, end_it, frac_bits);
        } else {
            fixed_point_round_integer(begin_it, end_it, -frac_bits, value < 0);
        }
    } else {
        static_assert(2 * APY_LIMB_SIZE_BYTES == sizeof(INT_TYPE));
        std::array<apy_limb_t, 2> tmp_arr { UINT64_TO_LIMB(value) };
        if (std::distance(begin_it, end_it) * APY_LIMB_SIZE_BYTES < sizeof(INT_TYPE)) {
            // The whole integer *does not* fit into the destination limb vector. Shift
            // the data in the temporary array and then copy the result.
            APY_ASSERT(std::distance(begin_it, end_it) == 1);
            if (frac_bits >= 0) {
                limb_vector_lsl<LimbWidth::DOUBLE_LIMB>(
                    std::begin(tmp_arr), std::end(tmp_arr), frac_bits
                );
            } else {
                fixed_point_round_integer(
                    std::begin(tmp_arr), std::end(tmp_arr), -frac_bits, value < 0
                );
            }
            std::copy_n(std::begin(tmp_arr), 1, begin_it);
        } else {
            // The whole integer fits into the destination limb vector. Copy the data
            // and perform shift on destination limb vector
            APY_ASSERT(std::distance(begin_it, end_it) >= 2);
            std::copy_n(std::begin(tmp_arr), 2, begin_it);
            std::fill(begin_it + 2, end_it, limb_fill_val);
            if (frac_bits >= 0) {
                limb_vector_lsl(begin_it, end_it, frac_bits);
            } else {
                fixed_point_round_integer(begin_it, end_it, -frac_bits, value < 0);
            }
        }
    }
    _overflow_twos_complement(begin_it, end_it, bits, int_bits);
}

template <typename RANDOM_ACCESS_IT>
std::string fixed_point_to_string_dec(
    RANDOM_ACCESS_IT begin_it, RANDOM_ACCESS_IT end_it, int bits, int int_bits
)
{
    // Construct a string from the absolute value of number, and conditionally append a
    // minus sign to the string if negative
    std::vector<apy_limb_t> abs_val(std::distance(begin_it, end_it));
    bool is_negative = limb_vector_abs(begin_it, end_it, std::begin(abs_val));

    // Convert this number to BCD with the double-dabble algorithm
    std::vector<apy_limb_t> bcd_limb_list = double_dabble(abs_val);
    std::size_t bcd_limb_list_start_size = bcd_limb_list.size();

    // Divide BCD limb list by two, one time per fractional bit (if any)
    long decimal_point = 0;
    const int frac_bits = bits - int_bits;
    for (int i = 0; i < frac_bits; i++) {
        bcd_limb_vec_div2(bcd_limb_list);
        decimal_point += bcd_limb_list.size() > bcd_limb_list_start_size ? 1 : 0;
    }
    long rjust = ((APY_LIMB_SIZE_BITS / 4) - decimal_point) % (APY_LIMB_SIZE_BITS / 4);

    // Multiply BCD list by two, one time per for each missing fractional bit (if any)
    for (int i = 0; i < -frac_bits; i++) {
        bcd_limb_vec_mul2(bcd_limb_list);
    }

    // Convert BCD limb list to regular BCD list (`std::vector<std::uint8_t>`)
    auto bcd_list = to_nibble_list(bcd_limb_list, decimal_point + rjust + 1);

    // Convert BCDs to ASCII
    std::string result = is_negative ? "-" : "";
    for (long i = bcd_list.size() - 1; i >= rjust; i--) {
        result.push_back(bcd_list[i] + 0x30);
        if (decimal_point && i == rjust + long(decimal_point)) {
            result.push_back('.');
        }
    }

    return result;
}

/* ********************************************************************************** *
 * *                        Fixed-point folding functions                           * *
 * ********************************************************************************** */

//! Return an accumulative fixed-point fold function
template <typename VECTOR_TYPE>
static APY_INLINE std::function<
    void(typename VECTOR_TYPE::iterator, typename VECTOR_TYPE::const_iterator)>
fold_accumulate(std::size_t src_limbs, std::size_t acc_limbs)
{
    APY_ASSERT(src_limbs >= 1 && acc_limbs >= 1 && acc_limbs >= src_limbs);
    if (acc_limbs == 1) {
        /* single limb specialization */
        return [](auto acc_it, auto src_it) { *acc_it += *src_it; };
    } else if (src_limbs == acc_limbs) {
        return [acc_limbs](auto acc_it, auto src_it) {
            apy_inplace_iterator_addition_same_length(
                acc_it, acc_it + acc_limbs, src_it
            );
        };
    } else { /* acc_limbs > src_limbs */
        return [src_limbs, acc_limbs](auto acc_it, auto src_it) {
            apy_inplace_addition(
                acc_it, acc_it + acc_limbs, src_it, src_it + src_limbs
            );
            if (limb_vector_is_negative(src_it, src_it + src_limbs)) {
                apy_limb_t carry = 0;
                for (std::size_t i = 0; i < acc_limbs - src_limbs; i++) {
                    apy_limb_t tmp_res = *(acc_it + src_limbs + i) + carry;
                    carry = (tmp_res < carry);
                    tmp_res += apy_limb_t(-1);
                    carry += (tmp_res < apy_limb_t(-1));
                    *(acc_it + src_limbs + i) = tmp_res;
                }
            }
        };
    }
}

//! Return a multiplicative fold function
template <typename VECTOR_TYPE, typename SCRATCH_VEC>
static APY_INLINE std::function<
    void(typename VECTOR_TYPE::iterator, typename VECTOR_TYPE::const_iterator)>
fold_multiply(std::size_t src_limbs, std::size_t acc_limbs, SCRATCH_VEC& scratch)
{
    if (acc_limbs <= 1) {
        /* single limb specialization */
        return [](auto acc_it, auto src_it) { *acc_it *= *src_it; };
    } else {
        return [src_limbs, acc_limbs, &scratch](auto acc_it, auto src_it) {
            signed_fixed_point_product(
                scratch.data(),
                acc_limbs + src_limbs,
                &*acc_it,
                acc_limbs,
                &*src_it,
                src_limbs
            );
            std::copy_n(scratch.data(), acc_limbs, acc_it);
        };
    }
}

//! Return a complex-valued accumulative fixed-point fold function
template <typename VECTOR_TYPE>
static APY_INLINE std::function<
    void(typename VECTOR_TYPE::iterator, typename VECTOR_TYPE::const_iterator)>
fold_complex_accumulate(std::size_t src_limbs, std::size_t acc_limbs)
{
    APY_ASSERT(src_limbs >= 1 && acc_limbs >= 1 && acc_limbs >= src_limbs);
    if (acc_limbs == 1) {
        /* single limb (one real, one imag) specialization */
        return [](auto acc_it, auto src_it) {
            *(acc_it + 0) += *(src_it + 0); // real part
            *(acc_it + 1) += *(src_it + 1); // imag part
        };
    } else if (src_limbs == acc_limbs) {
        return [acc_limbs](auto acc_it, auto src_it) {
            std::size_t limbs = acc_limbs;
            apy_inplace_iterator_addition_same_length(acc_it, acc_it + limbs, src_it);
            apy_inplace_iterator_addition_same_length(
                acc_it + limbs, acc_it + 2 * limbs, src_it + limbs
            );
        };
    } else { /* acc_limbs > src_limbs */
        return [src_limbs, acc_limbs](auto acc_it, auto src_it) {
            apy_inplace_addition(
                acc_it, acc_it + acc_limbs, src_it, src_it + src_limbs
            );
            apy_inplace_addition(
                acc_it + acc_limbs,
                acc_it + 2 * acc_limbs,
                src_it + src_limbs,
                src_it + 2 * src_limbs
            );

            // Real part
            if (limb_vector_is_negative(src_it, src_it + src_limbs)) {
                apy_limb_t carry = 0;
                for (std::size_t i = 0; i < acc_limbs - src_limbs; i++) {
                    apy_limb_t tmp_res = *(acc_it + src_limbs + i) + carry;
                    carry = (tmp_res < carry);
                    tmp_res += apy_limb_t(-1);
                    carry += (tmp_res < apy_limb_t(-1));
                    *(acc_it + src_limbs + i) = tmp_res;
                }
            }

            // Imag part
            if (limb_vector_is_negative(src_it + src_limbs, src_it + 2 * src_limbs)) {
                apy_limb_t carry = 0;
                for (std::size_t i = 0; i < acc_limbs - src_limbs; i++) {
                    apy_limb_t tmp_res = *(acc_it + acc_limbs + src_limbs + i) + carry;
                    carry = (tmp_res < carry);
                    tmp_res += apy_limb_t(-1);
                    carry += (tmp_res < apy_limb_t(-1));
                    *(acc_it + acc_limbs + src_limbs + i) = tmp_res;
                }
            }
        };
    }
}

#endif // _APYFIXED_UTIL_H
