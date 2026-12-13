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
#include <type_traits>

/* ********************************************************************************** *
 * *    Fixed-point iterator based in-place quantization with multi-limb support    * *
 * ********************************************************************************** */

template <typename RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_trn(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        limb_vector_asr(it_begin, it_end, -left_shift_amnt);
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_trn_inf(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned right_shift_amnt = -left_shift_amnt;
        if (right_shift_amnt < unsigned(bits)) {
            // Round after shifting so the increment cannot overflow a limb boundary
            bool inc = limb_vector_or_reduce(it_begin, it_end, right_shift_amnt);
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
            if (inc) {
                limb_vector_add_pow2(it_begin, it_end, 0);
            }
        } else { /* right_shift_amnt >= unsigned(bits) */
            if (!limb_vector_is_negative(it_begin, it_end)) {
                apy_limb_t add_one = limb_vector_or_reduce(it_begin, it_end, bits);
                std::fill(it_begin, it_end, 0);
                *it_begin = add_one;
            } else {
                std::fill(it_begin, it_end, 0);
            }
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_trn_zero(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned right_shift_amnt = -left_shift_amnt;
        if (!limb_vector_is_negative(it_begin, it_end)) {
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
        } else { /* limb_vector_is_negative(it_begin, it_end) */
            if (right_shift_amnt < unsigned(bits)) {
                // Round after shifting so the increment cannot overflow a limb boundary
                bool inc = limb_vector_or_reduce(it_begin, it_end, right_shift_amnt);
                limb_vector_asr(it_begin, it_end, right_shift_amnt);
                if (inc) {
                    limb_vector_add_pow2(it_begin, it_end, 0);
                }
            } else {
                std::fill(it_begin, it_end, 0);
            }
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_trn_mag(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned right_shift_amnt = -left_shift_amnt;
        if (!limb_vector_is_negative(it_begin, it_end)) {
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
        } else { /* limb_vector_is_negative(it_begin, it_end) */
            if (right_shift_amnt < unsigned(bits)) {
                // Round after shifting so the increment cannot overflow a limb boundary
                limb_vector_asr(it_begin, it_end, right_shift_amnt);
                limb_vector_add_pow2(it_begin, it_end, 0);
            } else {
                std::fill(it_begin, it_end, 0);
            }
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_trn_away(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned right_shift_amnt = -left_shift_amnt;
        if (limb_vector_is_negative(it_begin, it_end)) {
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
        } else {
            if (right_shift_amnt < unsigned(bits)) {
                // Round after shifting so the increment cannot overflow a limb boundary
                bool inc = limb_vector_or_reduce(it_begin, it_end, right_shift_amnt);
                limb_vector_asr(it_begin, it_end, right_shift_amnt);
                if (inc) {
                    limb_vector_add_pow2(it_begin, it_end, 0);
                }
            } else {
                apy_limb_t add_one = limb_vector_or_reduce(it_begin, it_end, bits);
                std::fill(it_begin, it_end, 0);
                *it_begin = add_one;
            }
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_rnd(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned right_shift_amnt = -left_shift_amnt;
        if (right_shift_amnt < unsigned(bits)) {
            // Round after shifting so the increment cannot overflow a limb boundary
            bool inc = limb_vector_test_bit(it_begin, it_end, right_shift_amnt - 1);
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
            if (inc) {
                limb_vector_add_pow2(it_begin, it_end, 0);
            }
        } else {
            std::fill(it_begin, it_end, 0);
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_rnd_zero(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned right_shift_amnt = -left_shift_amnt;
        if (right_shift_amnt < unsigned(bits)) {
            bool negative = limb_vector_is_negative(it_begin, it_end);
            bool sticky = limb_vector_or_reduce(it_begin, it_end, right_shift_amnt - 1);
            bool rnd_bit = limb_vector_test_bit(it_begin, it_end, right_shift_amnt - 1);

            // Round after shifting so the increment cannot overflow a limb boundary
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
            if (rnd_bit & (negative || sticky)) {
                limb_vector_add_pow2(it_begin, it_end, 0);
            }
        } else {
            std::fill(it_begin, it_end, 0);
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_rnd_inf(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned right_shift_amnt = -left_shift_amnt;
        if (right_shift_amnt < unsigned(bits)) {
            bool inc = limb_vector_test_bit(it_begin, it_end, right_shift_amnt - 1)
                && (!limb_vector_is_negative(it_begin, it_end)
                    || limb_vector_or_reduce(it_begin, it_end, right_shift_amnt - 1));

            // Round after shifting so the increment cannot overflow a limb boundary
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
            if (inc) {
                limb_vector_add_pow2(it_begin, it_end, 0);
            }
        } else if (right_shift_amnt == unsigned(bits)) {
            bool inc = limb_vector_test_bit(it_begin, it_end, right_shift_amnt - 1)
                && limb_vector_is_negative(it_begin, it_end)
                && limb_vector_or_reduce(it_begin, it_end, right_shift_amnt - 1);

            // Round after shifting so the increment cannot overflow a limb boundary
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
            if (inc) {
                limb_vector_add_pow2(it_begin, it_end, 0);
            }
        } else {
            std::fill(it_begin, it_end, 0);
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_rnd_min_inf(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned right_shift_amnt = -left_shift_amnt;
        if (right_shift_amnt < unsigned(bits)) {
            bool inc = limb_vector_test_bit(it_begin, it_end, right_shift_amnt - 1)
                && limb_vector_or_reduce(it_begin, it_end, right_shift_amnt - 1);

            // Round after shifting so the increment cannot overflow a limb boundary
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
            if (inc) {
                limb_vector_add_pow2(it_begin, it_end, 0);
            }
        } else if (right_shift_amnt == unsigned(bits)) {
            bool inc = limb_vector_test_bit(it_begin, it_end, right_shift_amnt - 1)
                && limb_vector_is_negative(it_begin, it_end)
                && limb_vector_or_reduce(it_begin, it_end, right_shift_amnt - 1);

            // Round after shifting so the increment cannot overflow a limb boundary
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
            if (inc) {
                limb_vector_add_pow2(it_begin, it_end, 0);
            }
        } else {
            std::fill(it_begin, it_end, 0);
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_rnd_conv(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned right_shift_amnt = -left_shift_amnt;
        if (right_shift_amnt < unsigned(bits)) {
            // Round after shifting so the increment cannot overflow a limb boundary
            bool inc = limb_vector_test_bit(it_begin, it_end, right_shift_amnt - 1)
                && (limb_vector_test_bit(it_begin, it_end, right_shift_amnt)
                    || limb_vector_or_reduce(it_begin, it_end, right_shift_amnt - 1));
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
            if (inc) {
                limb_vector_add_pow2(it_begin, it_end, 0);
            }
        } else {
            std::fill(it_begin, it_end, 0);
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_rnd_conv_odd(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned right_shift_amnt = -left_shift_amnt;
        if (right_shift_amnt < unsigned(bits)) {
            // Round after shifting so the increment cannot overflow a limb boundary
            bool inc = limb_vector_test_bit(it_begin, it_end, right_shift_amnt - 1)
                && (!limb_vector_test_bit(it_begin, it_end, right_shift_amnt)
                    || limb_vector_or_reduce(it_begin, it_end, right_shift_amnt - 1));
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
            if (inc) {
                limb_vector_add_pow2(it_begin, it_end, 0);
            }
        } else if (right_shift_amnt == unsigned(bits)) {
            bool fill_neg = limb_vector_is_negative(it_begin, it_end)
                && !limb_vector_or_reduce(it_begin, it_end, right_shift_amnt - 1);
            std::fill(it_begin, it_end, fill_neg ? -1 : 0);
        } else {
            std::fill(it_begin, it_end, 0);
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_jam(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        limb_vector_asr(it_begin, it_end, -left_shift_amnt);
    }
    limb_vector_set_bit(it_begin, it_end, 0, true);
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_jam_unbiased(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned right_shift_amnt = -left_shift_amnt;
        if (right_shift_amnt < unsigned(bits)) {
            if (limb_vector_or_reduce(it_begin, it_end, right_shift_amnt)) {
                limb_vector_set_bit(it_begin, it_end, right_shift_amnt, true);
            }
            limb_vector_asr(it_begin, it_end, right_shift_amnt);
        } else {
            bool jam = limb_vector_or_reduce(it_begin, it_end, bits);
            if (limb_vector_is_negative(it_begin, it_end)) {
                std::fill(it_begin, it_end, -1);
            } else {
                std::fill(it_begin, it_end, 0);
            }
            limb_vector_set_bit(it_begin, it_end, 0, jam);
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_stoch_equal(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits,
    Rnd64FuncPtr_t get_random_uint64
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    auto left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        /*
         * Proper 50/50 Bernoulli distribution if `GET_RANDOM_UINT64()` is uniformly
         * distributed with high entropy.
         */
        limb_vector_asr(it_begin, it_end, -left_shift_amnt);
        if (get_random_uint64() % 2) {
            limb_vector_add_pow2(it_begin, it_end, 0);
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void _quantize_stoch_weighted(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits,
    Rnd64FuncPtr_t get_random_uint64
)
{
    int frac_bits = bits - int_bits;
    int new_frac_bits = new_bits - new_int_bits;
    int left_shift_amnt = new_frac_bits - frac_bits;
    if (left_shift_amnt >= 0) {
        limb_vector_lsl(it_begin, it_end, left_shift_amnt);
    } else {
        unsigned bits_to_qntz = unsigned(-left_shift_amnt);
        unsigned limbs_to_qntz = (bits_to_qntz - 1) / APY_LIMB_SIZE_BITS + 1;
        unsigned qntz_bit_idx = bits_to_qntz % APY_LIMB_SIZE_BITS;
        if (limbs_to_qntz == 1) {
            // Fast path, only one limb to quantize
            bool inc;
            apy_limb_t rnd_word = get_random_uint64();
            apy_limb_t ls_limb = *it_begin;
            if (qntz_bit_idx) {
                rnd_word &= (apy_limb_t(1) << qntz_bit_idx) - 1;
                ls_limb &= (apy_limb_t(1) << qntz_bit_idx) - 1;
                inc = (rnd_word + ls_limb) >= (apy_limb_t(1) << qntz_bit_idx);
            } else {
                // Increment on carry (unsigned overflow)
                inc = (rnd_word + ls_limb) < rnd_word;
            }

            // Round after shifting so the increment cannot overflow a limb boundary
            limb_vector_asr(it_begin, it_end, bits_to_qntz);
            if (inc) {
                limb_vector_add_pow2(it_begin, it_end, 0);
            }
        } else {
            // General path, can quantize infinitely many limbs
            APY_ASSERT(limbs_to_qntz > 1);
            bool inc;
            ScratchVector<apy_limb_t> rnd_words(limbs_to_qntz);
            ScratchVector<apy_limb_t> ls_limbs(limbs_to_qntz);
            for (std::size_t i = 0; i < limbs_to_qntz; i++) {
                rnd_words[i] = get_random_uint64();
                ls_limbs[i] = *(it_begin + i);
            }
            if (qntz_bit_idx) {
                rnd_words.back() &= (apy_limb_t(1) << qntz_bit_idx) - 1;
                ls_limbs.back() &= (apy_limb_t(1) << qntz_bit_idx) - 1;
                apy_inplace_addition(
                    std::begin(ls_limbs), // dst_begin
                    std::end(ls_limbs),   // dst_end
                    rnd_words.begin(),    // src_begin
                    rnd_words.end()       // src_end
                );
                inc = ls_limbs.back() >= (apy_limb_t(1) << qntz_bit_idx);
            } else {
                // Increment on carry
                inc = apy_inplace_addition(
                    std::begin(ls_limbs), // dst_begin
                    std::end(ls_limbs),   // dst_end
                    rnd_words.begin(),    // src_begin
                    rnd_words.end()       // src_end
                );
            }

            // Round after shifting so the increment cannot overflow a limb boundary
            limb_vector_asr(it_begin, it_end, bits_to_qntz);
            if (inc) {
                limb_vector_add_pow2(it_begin, it_end, 0);
            }
        }
    }
}

template <typename RANDOM_ACCESS_ITERATOR_INOUT>
static void quantize(
    RANDOM_ACCESS_ITERATOR_INOUT it_begin,
    RANDOM_ACCESS_ITERATOR_INOUT it_end,
    int bits,
    int int_bits,
    int new_bits,
    int new_int_bits,
    QuantizationMode quantization,
    Rnd64FuncPtr_t get_random_uint64 = nullptr
)
{
    /*
     * Note to authors trying to implement quantization modes: All the quantization
     * methods (e.g., `_quantize_trn_zero()`) assumes that that the data being quantized
     * has already been copied into the iterator region pointed to by `it_begin` and
     * `it_end`. These set of functions simply shift the data in the iterator region
     * into the correct place and performs any necessary quantization bit-fiddling.
     */
    switch (quantization) {
    case QuantizationMode::TRN:
        _quantize_trn(it_begin, it_end, bits, int_bits, new_bits, new_int_bits);
        break;
    case QuantizationMode::TRN_INF:
        _quantize_trn_inf(it_begin, it_end, bits, int_bits, new_bits, new_int_bits);
        break;
    case QuantizationMode::TRN_ZERO:
        _quantize_trn_zero(it_begin, it_end, bits, int_bits, new_bits, new_int_bits);
        break;
    case QuantizationMode::TRN_MAG:
        _quantize_trn_mag(it_begin, it_end, bits, int_bits, new_bits, new_int_bits);
        break;
    case QuantizationMode::TRN_AWAY:
        _quantize_trn_away(it_begin, it_end, bits, int_bits, new_bits, new_int_bits);
        break;
    case QuantizationMode::RND:
        _quantize_rnd(it_begin, it_end, bits, int_bits, new_bits, new_int_bits);
        break;
    case QuantizationMode::RND_ZERO:
        _quantize_rnd_zero(it_begin, it_end, bits, int_bits, new_bits, new_int_bits);
        break;
    case QuantizationMode::RND_INF:
        _quantize_rnd_inf(it_begin, it_end, bits, int_bits, new_bits, new_int_bits);
        break;
    case QuantizationMode::RND_MIN_INF:
        _quantize_rnd_min_inf(it_begin, it_end, bits, int_bits, new_bits, new_int_bits);
        break;
    case QuantizationMode::RND_CONV:
        _quantize_rnd_conv(it_begin, it_end, bits, int_bits, new_bits, new_int_bits);
        break;
    case QuantizationMode::RND_CONV_ODD:
        _quantize_rnd_conv_odd(
            it_begin, it_end, bits, int_bits, new_bits, new_int_bits
        );
        break;
    case QuantizationMode::JAM:
        _quantize_jam(it_begin, it_end, bits, int_bits, new_bits, new_int_bits);
        break;
    case QuantizationMode::JAM_UNBIASED:
        _quantize_jam_unbiased(
            it_begin, it_end, bits, int_bits, new_bits, new_int_bits
        );
        break;
    case QuantizationMode::STOCH_EQUAL:
        _quantize_stoch_equal(
            it_begin, it_end, bits, int_bits, new_bits, new_int_bits, get_random_uint64
        );
        break;
    case QuantizationMode::STOCH_WEIGHTED:
        _quantize_stoch_weighted(
            it_begin, it_end, bits, int_bits, new_bits, new_int_bits, get_random_uint64
        );
        break;
    default:
        APYTYPES_UNREACHABLE();
    }
}

/* ********************************************************************************** *
 * *     Fixed-point iterator based in-place overflowing with multi-limb support    * *
 * ********************************************************************************** */

template <class RANDOM_ACCESS_ITERATOR>
static APY_INLINE void _overflow_twos_complement(
    RANDOM_ACCESS_ITERATOR it_begin,
    RANDOM_ACCESS_ITERATOR it_end,
    int bits,
    int int_bits
)
{
    (void)int_bits;
    (void)it_end;
    if (bits % APY_LIMB_SIZE_BITS) {
        RANDOM_ACCESS_ITERATOR ms_limb_it = it_begin + bits_to_limbs(bits) - 1;
        unsigned shift_amount = APY_LIMB_SIZE_BITS - (bits % APY_LIMB_SIZE_BITS);
        *ms_limb_it = apy_limb_signed_t(*ms_limb_it << shift_amount) >> shift_amount;
    }
}

template <class RANDOM_ACCESS_ITERATOR>
static APY_INLINE void _overflow_saturate(
    RANDOM_ACCESS_ITERATOR it_begin,
    RANDOM_ACCESS_ITERATOR it_end,
    int bits,
    int int_bits
)
{
    (void)int_bits;
    RANDOM_ACCESS_ITERATOR ms_limb_it = it_begin + bits_to_limbs(bits) - 1;
    std::size_t utilized_bits_last_limb = (bits - 1) % APY_LIMB_SIZE_BITS + 1;

    bool sign = apy_limb_signed_t(*std::prev(it_end)) < 0;
    if (sign) {
        if (!limb_vector_all_ones(ms_limb_it, it_end, utilized_bits_last_limb - 1)) {
            std::fill(it_begin, ms_limb_it, 0);
            *ms_limb_it = ~((apy_limb_t(1) << (utilized_bits_last_limb - 1)) - 1);
        }
    } else { /* !sign */
        if (!limb_vector_all_zeros(ms_limb_it, it_end, utilized_bits_last_limb - 1)) {
            std::fill(it_begin, ms_limb_it, apy_limb_t(-1));
            *ms_limb_it = (apy_limb_t(1) << (utilized_bits_last_limb - 1)) - 1;
        }
    }
}

template <class RANDOM_ACCESS_ITERATOR>
static APY_INLINE void _overflow_numeric_std(
    RANDOM_ACCESS_ITERATOR it_begin,
    RANDOM_ACCESS_ITERATOR it_end,
    int bits,
    int int_bits
)
{
    (void)int_bits;
    RANDOM_ACCESS_ITERATOR ms_limb_it = it_begin + bits_to_limbs(bits) - 1;
    std::size_t utilized_bits_last_limb = (bits - 1) % APY_LIMB_SIZE_BITS + 1;

    bool sign = apy_limb_signed_t(*std::prev(it_end)) < 0;
    if (sign) {
        // Force a `1` into the sign position (and above)
        *ms_limb_it |= ~((apy_limb_t(1) << (utilized_bits_last_limb - 1)) - 1);
    } else { /* !sign */
        // Force a `0` into the sign position (and above)
        *ms_limb_it &= ((apy_limb_t(1) << (utilized_bits_last_limb - 1)) - 1);
    }
}

template <class RANDOM_ACCESS_ITERATOR>
static void overflow(
    RANDOM_ACCESS_ITERATOR it_begin,
    RANDOM_ACCESS_ITERATOR it_end,
    int new_bits,
    int new_int_bits,
    OverflowMode overflow
)
{
    /*
     * All overflow methods (e.g., `_overflow_saturate()`) assume that data being
     * overflown has been copied to the iterator region [ `it_begin`, `it_end` ) and is
     * shifted so that the binary point location is correct. The overflowing methods
     * only manipulates bits in: [ `it_begin`, `it_begin + bits_to_limbs(new_bits)` ).
     */
    switch (overflow) {
    case OverflowMode::WRAP:
        _overflow_twos_complement(it_begin, it_end, new_bits, new_int_bits);
        break;
    case OverflowMode::SAT:
        _overflow_saturate(it_begin, it_end, new_bits, new_int_bits);
        break;
    case OverflowMode::NUMERIC_STD:
        _overflow_numeric_std(it_begin, it_end, new_bits, new_int_bits);
        break;
    default:
        throw NotImplementedException(
            fmt::format(
                "Not implemented: APyFixed::_overflow(): with mode: {}",
                "unknown (did you pass `int` as `OverflowMode`?)"
            )
        );
    }
}

/* ********************************************************************************** *
 * *    Fixed-point iterator based casting with quantization and overflowing        * *
 * ********************************************************************************** */

//! Temporary word length preserving the source before and after rescaling, so that
//! overflow handling sees the full quantized value, including its sign.
static APY_INLINE int
fixed_point_cast_bits(int src_bits, int src_int_bits, int dst_bits, int dst_int_bits)
{
    return std::max({ src_bits, dst_bits, src_int_bits + (dst_bits - dst_int_bits) });
}

/*!
 * General casting method for fixed-point numbers. General casting can perform both
 * quantization and overflowing. The size of the output region
 * (`std::distance(dst_begin, dst_end)`) must be greater than or equal to the size of
 * the input region (`std::distance(src_begin, src_end)`) and must hold the rescaled
 * source without overflow. `fixed_point_cast_bits()` gives a sufficient word length,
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

    // Copy data into the result region and sign extend
    limb_vector_copy_sign_extend(src_begin, src_end, dst_begin, dst_end);

    // First perform quantization
    quantize(
        dst_begin,
        dst_end,
        src_bits,
        src_int_bits,
        dst_bits,
        dst_int_bits,
        q_mode,
        rnd64_fx
    );

    // Then perform overflowing
    overflow(dst_begin, dst_end, dst_bits, dst_int_bits, v_mode);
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
        std::ptrdiff_t(bits_to_limbs(
            fixed_point_cast_bits(src_bits, src_int_bits, dst_bits, dst_int_bits)
        ))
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
            } else { /* src_limbs == dst_limbs > 1 */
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

template <
    bool src1_ge_src2,
    typename RANDOM_ACCESS_ITERATOR_IN1,
    typename RANDOM_ACCESS_ITERATOR_IN2,
    typename RANDOM_ACCESS_ITERATOR_OUT>
static APY_INLINE void fixed_point_product_unsigned(
    RANDOM_ACCESS_ITERATOR_IN1 src1_abs,
    RANDOM_ACCESS_ITERATOR_IN2 src2_abs,
    RANDOM_ACCESS_ITERATOR_OUT prod_abs,
    std::size_t src1_limbs,
    std::size_t src2_limbs
)
{
    if constexpr (src1_ge_src2) {
        apy_unsigned_multiplication(
            &*prod_abs, &*src1_abs, src1_limbs, &*src2_abs, src2_limbs
        );
    } else {
        apy_unsigned_multiplication(
            &*prod_abs, &*src2_abs, src2_limbs, &*src1_abs, src1_limbs
        );
    }
}

//! Iterator-based multi-limb two's complement fixed-point product. The scratch
//! vector `prod_abs` must have space for at least `src1_limbs + src2_limbs` limbs. The
//! scratch vectors `op1_abs` and `op2_abs` must have space for at least `src1_limbs`
//! and `src2_limbs` limbs, respectively. No overlap between `prod_abs` and `op[12]_abs`
//! allowed. Overlap between `prod_abs` and `dst` is allowed
//! if `dst_limbs >= src1_limbs + src2_limbs`.
//! Iterator-based multi-limb two's complement fixed-point product. The scratch
//! vector `prod_abs` must have space for at least `src1_limbs + src2_limbs` limbs. The
//! scratch vectors `op1_abs` and `op2_abs` must have space for at least `src1_limbs`
//! and `src2_limbs`, respectively. No overlap between `prod_abs` and `op[12]_abs`
//! allowed. Overlap between `prod_abs` and `dst` is allowed
//! if `dst_limbs >= src1_limbs + src2_limbs`.
template <
    bool src1_ge_src2,
    typename RANDOM_ACCESS_ITERATOR_IN1,
    typename RANDOM_ACCESS_ITERATOR_IN2,
    typename RANDOM_ACCESS_ITERATOR_OUT,
    typename RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void fixed_point_product(
    RANDOM_ACCESS_ITERATOR_IN1 src1,
    RANDOM_ACCESS_ITERATOR_IN2 src2,
    RANDOM_ACCESS_ITERATOR_OUT dst,
    std::size_t src1_limbs,
    std::size_t src2_limbs,
    std::size_t dst_limbs,
    RANDOM_ACCESS_ITERATOR_INOUT op1_abs,
    RANDOM_ACCESS_ITERATOR_INOUT op2_abs,
    RANDOM_ACCESS_ITERATOR_INOUT prod_abs
)
{
    // Return the absolute value of both operands
    bool sign1 = limb_vector_abs(src1, src1 + src1_limbs, op1_abs);
    bool sign2 = limb_vector_abs(src2, src2 + src2_limbs, op2_abs);

    // Resulting sign
    bool result_sign = sign1 ^ sign2;

    fixed_point_product_unsigned<src1_ge_src2>(
        op1_abs, op2_abs, prod_abs, src1_limbs, src2_limbs
    );

    // Possibly negate and copy the result back
    std::size_t prod_limbs = src1_limbs + src2_limbs;
    if (result_sign) {
        if (dst_limbs <= prod_limbs) {
            limb_vector_negate(prod_abs, prod_abs + dst_limbs, dst);
        } else {
            bool is_zero = limb_vector_negate(prod_abs, prod_abs + prod_limbs, dst);
            apy_limb_t fill_val = is_zero ? apy_limb_t(0) : apy_limb_t(-1);
            std::fill_n(prod_abs + prod_limbs, dst_limbs - prod_limbs, fill_val);
        }
    } else {
        if (dst_limbs <= prod_limbs) {
            std::copy(prod_abs, prod_abs + dst_limbs, dst);
        } else {
            std::copy(prod_abs, prod_abs + prod_limbs, dst);
            std::fill_n(prod_abs + prod_limbs, dst_limbs - prod_limbs, apy_limb_t(0));
        }
    }
}

//! Iterator-based multi-limb two's complement fixed-point squaring. The scratch
//! vector `prod_abs` must have space for at least `2 * src_limbs` limbs. The scratch
//! vector `op_abs` must have space for at least `src_limbs` limbs. No overlap
//! between `prod_abs` and `op_abs` allowed. Overlap between `prod_abs` and `dst` is
//! allowed if `dst_limbs >= 2 * src_limbs`.
template <
    typename RANDOM_ACCESS_ITERATOR_IN,
    typename RANDOM_ACCESS_ITERATOR_OUT,
    typename RANDOM_ACCESS_ITERATOR_INOUT>
static APY_INLINE void fixed_point_square(
    RANDOM_ACCESS_ITERATOR_IN src,
    RANDOM_ACCESS_ITERATOR_OUT dst,
    std::size_t src_limbs,
    std::size_t dst_limbs,
    RANDOM_ACCESS_ITERATOR_INOUT op_abs,
    RANDOM_ACCESS_ITERATOR_INOUT prod_abs
)
{
    limb_vector_abs(src, src + src_limbs, op_abs);
    apy_unsigned_square(&*prod_abs, &*op_abs, src_limbs);
    if (dst_limbs <= 2 * src_limbs) {
        std::copy_n(prod_abs, dst_limbs, dst);
    } else {
        std::copy_n(prod_abs, 2 * src_limbs, dst);
        std::fill_n(prod_abs + 2 * src_limbs, dst_limbs - 2 * src_limbs, apy_limb_t(0));
    }
}

//! Iterator-based multi-limb two's complement fixed-point division using a
//! precomputed absolute denominator. The scratch vector must have space for at least
//! `quotient_limbs` limbs, which are used for the absolute value of the shifted
//! numerator. Result is negated in place if the operand signs differ.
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
    bool denominator_negative,
    int denominator_bits,
    std::size_t quotient_limbs,
    ScratchVector<apy_limb_t, 16>& scratch
)
{
    APY_ASSERT(den_significant_limbs > 0);
    APY_ASSERT(quotient_limbs >= std::distance(numerator_begin, numerator_end));

    // Compute absolute value of numerator
    auto abs_num_begin = std::begin(scratch);
    auto abs_num_end = abs_num_begin + quotient_limbs;
    std::fill(abs_num_begin, abs_num_end, apy_limb_t(0));
    bool sign_num = limb_vector_abs(numerator_begin, numerator_end, abs_num_begin);

    // Left-shift numerator by denominator bits
    limb_vector_lsl(abs_num_begin, abs_num_end, denominator_bits);

    // Perform unsigned division using the precomputed absolute denominator
    apy_unsigned_division(
        quotient,
        abs_num_begin,
        abs_num_end,
        abs_den_begin,
        abs_den_begin + den_significant_limbs
    );

    // Negate result if signs differ
    if (sign_num ^ denominator_negative) {
        limb_vector_negate_inplace(quotient, quotient + quotient_limbs);
    }
}

//! Iterator-based multi-limb two's complement fixed-point division. Computes the
//! quotient of numerator by denominator using unsigned division after taking absolute
//! values. The scratch vector must have space for at least `quotient_limbs +
//! denominator_limbs` limbs. The arrangement is:
//! - [0, quotient_limbs): absolute value of shifted numerator
//! - [quotient_limbs, quotient_limbs + denominator_limbs): absolute value of
//! denominator Result is negated in place if the operand signs differ.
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

    auto abs_num_begin = std::begin(scratch);
    auto abs_num_end = abs_num_begin + quotient_limbs;
    auto abs_den_begin = abs_num_end;
    auto abs_den_end = abs_den_begin + denominator_limbs;
    std::fill(abs_num_begin, abs_den_end, apy_limb_t(0));

    // Compute absolute value of denominator
    bool sign_den = limb_vector_abs(denominator_begin, denominator_end, abs_den_begin);

    // Get significant limbs of denominator
    std::size_t den_significant_limbs = significant_limbs(abs_den_begin, abs_den_end);

    // Compute absolute value of numerator
    std::fill(abs_num_begin, abs_num_end, apy_limb_t(0));
    bool sign_num = limb_vector_abs(numerator_begin, numerator_end, abs_num_begin);

    // Left-shift numerator by denominator bits
    limb_vector_lsl(abs_num_begin, abs_num_end, denominator_bits);

    // Perform unsigned division using the precomputed absolute denominator
    apy_unsigned_division(
        quotient,
        abs_num_begin,
        abs_num_end,
        abs_den_begin,
        abs_den_begin + den_significant_limbs
    );

    // Negate result if signs differ
    if (sign_num ^ sign_den) {
        limb_vector_negate_inplace(quotient, quotient + quotient_limbs);
    }
}

//! Iterator-based multi-limb fixed-point hadamard product
template <typename RANDOM_ACCESS_ITERATOR_IN, typename RANDOM_ACCESS_ITERATOR_OUT>
static void fixed_point_hadamard_product(
    RANDOM_ACCESS_ITERATOR_IN src1,
    RANDOM_ACCESS_ITERATOR_IN src2,
    RANDOM_ACCESS_ITERATOR_OUT dst,
    std::size_t src1_limbs, // Number of limbs in one fixed-point of `src1`
    std::size_t src2_limbs, // Number of limbs in one fixed-point of `src2`
    std::size_t dst_limbs,  // `dst_limbs` <= `src1_limbs` + `src2_limbs`
    std::size_t n_items     // Number of elements to use in inner product
)
{
    ScratchVector<apy_limb_t, 8> op1_abs(src1_limbs);
    ScratchVector<apy_limb_t, 8> op2_abs(src2_limbs);
    ScratchVector<apy_limb_t, 16> prod_abs(src1_limbs + src2_limbs);
    if (src1_limbs >= src2_limbs) {
        for (std::size_t i = 0; i < n_items; i++) {
            fixed_point_product<true>(
                src1 + i * src1_limbs,
                src2 + i * src2_limbs,
                dst + i * dst_limbs,
                src1_limbs,
                src2_limbs,
                dst_limbs,
                std::begin(op1_abs),
                std::begin(op2_abs),
                std::begin(prod_abs)
            );
        }
    } else {
        for (std::size_t i = 0; i < n_items; i++) {
            fixed_point_product<false>(
                src1 + i * src1_limbs,
                src2 + i * src2_limbs,
                dst + i * dst_limbs,
                src1_limbs,
                src2_limbs,
                dst_limbs,
                std::begin(op1_abs),
                std::begin(op2_abs),
                std::begin(prod_abs)
            );
        }
    }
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
        }

        // Initialize scratch vectors
        product_limbs = src1_limbs + src2_limbs;
        product = ScratchVector<apy_limb_t, 16>(std::max(product_limbs, dst_limbs));
        op1_abs = ScratchVector<apy_limb_t, 8>(src1_limbs);
        op2_abs = ScratchVector<apy_limb_t, 8>(src2_limbs);

        if (acc_mode.has_value()) {
            APY_ASSERT(acc_mode->bits == dst_spec.bits);
            APY_ASSERT(acc_mode->int_bits == dst_spec.int_bits);
            product_bits = src1_spec.bits + src2_spec.bits;
            product_int_bits = src1_spec.int_bits + src2_spec.int_bits;
        }
        enum class InnerProductVariant : unsigned {
            no_acc_compact_src1_ge = 0,
            no_acc_compact_src1_lt = 1,
            no_acc_extended_src1_ge = 2,
            no_acc_extended_src1_lt = 3,
            acc_compact_src1_ge = 4,
            acc_compact_src1_lt = 5,
            acc_extended_src1_ge = 6,
            acc_extended_src1_lt = 7,
        };
        const auto variant = static_cast<InnerProductVariant>(
            (acc_mode.has_value() ? 4U : 0U) | (dst_limbs > product_limbs ? 2U : 0U)
            | (src1_limbs < src2_limbs ? 1U : 0U)
        );
        switch (variant) {
        case InnerProductVariant::no_acc_compact_src1_ge:
            f = &FixedPointInnerProduct::inner_product<false, false, true>;
            break;
        case InnerProductVariant::no_acc_compact_src1_lt:
            f = &FixedPointInnerProduct::inner_product<false, false, false>;
            break;
        case InnerProductVariant::no_acc_extended_src1_ge:
            f = &FixedPointInnerProduct::inner_product<false, true, true>;
            break;
        case InnerProductVariant::no_acc_extended_src1_lt:
            f = &FixedPointInnerProduct::inner_product<false, true, false>;
            break;
        case InnerProductVariant::acc_compact_src1_ge:
            f = &FixedPointInnerProduct::inner_product<true, false, true>;
            break;
        case InnerProductVariant::acc_compact_src1_lt:
            f = &FixedPointInnerProduct::inner_product<true, false, false>;
            break;
        case InnerProductVariant::acc_extended_src1_ge:
            f = &FixedPointInnerProduct::inner_product<true, true, true>;
            break;
        case InnerProductVariant::acc_extended_src1_lt:
            f = &FixedPointInnerProduct::inner_product<true, true, false>;
            break;
        default:
            APYTYPES_UNREACHABLE();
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
#if (COMPILER_LIMB_SIZE == 64)
#if defined(__SIZEOF_INT128__)
            /*
             * GNU C-compatible compiler, including Clang, MacOS Xcode, and Intel C++
             * compiler (ICC).
             */
            __int128 acc = 0;
            for (std::size_t n = 0; n < N; n++) {
                __int128 a = apy_limb_signed_t(A_it[n]);
                __int128 b = apy_limb_signed_t(src2[n]);
                acc += a * b;
            }
            dst[2 * m * DST_STEP + 0] = apy_limb_t(acc >> 0);
            dst[2 * m * DST_STEP + 1] = apy_limb_t(acc >> 64);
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
#elif (COMPILER_LIMB_SIZE == 32)
            std::int64_t acc = 0;
            for (std::size_t n = 0; n < N; n++) {
                std::int64_t a = apy_limb_signed_t(A_it[n]);
                std::int64_t b = apy_limb_signed_t(src2[n]);
                acc += a * b;
            }
            dst[2 * m * DST_STEP + 0] = apy_limb_t(acc >> 0);
            dst[2 * m * DST_STEP + 1] = apy_limb_t(acc >> 32);
#endif
        }
    }

    template <bool is_acc_context, bool support_sign_ext, bool src1_ge_src2>
    void inner_product(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const
    {
        for (std::size_t m = 0; m < M; m++) {
            auto A_it = src1 + src1_limbs * N * m;
            auto acc = dst + m * dst_limbs * DST_STEP;
            std::fill_n(acc, dst_limbs, 0);
            for (std::size_t n = 0; n < N; n++) {
                fixed_point_product<src1_ge_src2>(
                    A_it + n * src1_limbs, // src1
                    src2 + n * src2_limbs, // src2
                    std::begin(product),   // dst
                    src1_limbs,            // src1_limbs
                    src2_limbs,            // src2_limbs
                    product_limbs,         // dst_limbs
                    std::begin(op1_abs),   // op1_abs scratch vector
                    std::begin(op2_abs),   // op2_abs scratch vector
                    std::begin(product)    // product_abs scratch_vector
                );

                // *Constexpr*: conditionally sign extend product. This is needed when
                // the resulting accumulation adds one or more additional limbs compared
                // to the product, as adding fixed-point numbers increases integer bits.
                if constexpr (support_sign_ext) {
                    apy_limb_t msb_limb = product[product_limbs - 1];
                    apy_limb_t limb_ext = apy_limb_signed_t(msb_limb) < 0 ? -1 : 0;
                    auto&& start_it = std::begin(product) + product_limbs;
                    std::fill(start_it, std::end(product), limb_ext);
                }

                // *Constexpr*: conditionally quantize and overflow the product if this
                // inner product takes place within an accumulator context.
                if constexpr (is_acc_context) {
                    quantize(
                        std::begin(product),
                        std::end(product),
                        product_bits,
                        product_int_bits,
                        acc_mode->bits,
                        acc_mode->int_bits,
                        acc_mode->quantization
                    );
                    overflow(
                        std::begin(product),
                        std::end(product),
                        acc_mode->bits,
                        acc_mode->int_bits,
                        acc_mode->overflow
                    );
                }

                // Accumulate the data
                apy_inplace_iterator_addition_same_length(
                    acc, acc + dst_limbs, std::begin(product)
                );
            }
        }
    }

    // Pointer `f` to the correct function based on the limb lengths
    void (FixedPointInnerProduct::*f)(
        CIt src1, CIt src2, It dst, std::size_t N, std::size_t M, std::size_t DST_STEP
    ) const;

    std::size_t src1_limbs, src2_limbs, dst_limbs, product_limbs;
    std::optional<APyFixedAccumulatorOption> acc_mode;
    int product_bits, product_int_bits;
    mutable ScratchVector<apy_limb_t, 8> op1_abs;
    mutable ScratchVector<apy_limb_t, 8> op2_abs;
    mutable ScratchVector<apy_limb_t, 16> product;
};

/* ********************************************************************************** *
 * *                       Fixed-point to and from other types                      * *
 * ********************************************************************************** */

[[maybe_unused]] static APY_INLINE apy_limb_t
fixed_point_from_double_single_limb(double value, int frac_bits, unsigned shift_amount)
{
    if (std::isnan(value) || std::isinf(value)) {
        throw std::domain_error(fmt::format("Cannot convert {} to fixed-point", value));
    }

    int exp = exp_of_double(value);
    std::uint64_t man = man_of_double(value);

    // Left-shift amount needed to align floating binary point with fixed binary point
    int left_shift_amnt = exp + frac_bits - 52 - 1023 + 1;
    if (exp) {
        // Append mantissa hidden one
        man |= std::uint64_t(1) << 52;
        left_shift_amnt--;
    }

    if (left_shift_amnt >= 0) {
        if (left_shift_amnt < 64) {
            man <<= left_shift_amnt;
        } else {
            man = 0;
        }
    } else {
        unsigned right_shift_amount = -left_shift_amnt;
        if (right_shift_amount < 64) {
            // Round the mantissa value
            man += std::uint64_t(1) << (right_shift_amount - 1);
            man >>= right_shift_amount;
        } else {
            man = 0;
        }
    }

    apy_limb_signed_t sman = apy_limb_signed_t(man);
    if (sign_of_double(value)) {
        sman = -sman;
    }

    // Two's complement overflow
    return apy_limb_t((sman << shift_amount) >> shift_amount);
}

template <typename RANDOM_ACCESS_IT>
void fixed_point_from_double(
    double value,
    RANDOM_ACCESS_IT begin_it,
    RANDOM_ACCESS_IT end_it,
    int bits,
    int int_bits
)
{
    // RANDOM_ACCESS_ITERATOR is `apy_limb_t` iterator (32-bit or 64-bit)
    using IT_VALUE_TYPE = typename std::remove_const_t<RANDOM_ACCESS_IT>::value_type;
    static_assert(std::is_same_v<apy_limb_t, IT_VALUE_TYPE>);
    static_assert(APY_LIMB_SIZE_BITS == 64 || APY_LIMB_SIZE_BITS == 32);

    if (std::isnan(value) || std::isinf(value)) {
        throw std::domain_error(fmt::format("Cannot convert {} to fixed-point", value));
    }

    // Zero limb vector data
    std::fill(begin_it, end_it, 0);

    int frac_bits = bits - int_bits;
    int exp = exp_of_double(value);
    std::uint64_t man = man_of_double(value);

    // Left-shift amount needed to align floating binary point with fixed binary point
    int left_shift_amnt = exp + frac_bits - 52 - 1023 + 1;
    if (exp) {
        // Append mantissa hidden one
        man |= std::uint64_t(1) << 52;
        left_shift_amnt--;
    }

    if constexpr (APY_LIMB_SIZE_BITS == 64) {
        /*
         * Limb vector size is wide enough to accommodate the full mantissa of a
         * double-precision floating point number
         */
        if (left_shift_amnt >= 0) {
            *begin_it = man;
            limb_vector_lsl(begin_it, end_it, left_shift_amnt);
        } else {
            auto right_shift_amount = -left_shift_amnt;
            if (right_shift_amount < 64) {
                // Round the mantissa value
                man += std::uint64_t(1) << (right_shift_amount - 1);
            }
            *begin_it = man;
            limb_vector_lsr(begin_it, end_it, right_shift_amount);
        }

    } else { /* APY_LIMB_SIZE_BITS == 32 */
        /*
         * Limb vector size is *NOT* wide enough to accommodate the full mantissa of a
         * double-precision floating point number.
         */
        APY_ASSERT(std::distance(begin_it, end_it) >= 2);
        if (left_shift_amnt >= 0) {
            *(begin_it + 0) = (man & 0xFFFFFFFF);
            *(begin_it + 1) = (man >> 32);
            limb_vector_lsl(begin_it, end_it, left_shift_amnt);
        } else {
            auto right_shift_amount = -left_shift_amnt;
            if (right_shift_amount < 64) {
                // Round the mantissa value
                man += std::uint64_t(1) << (right_shift_amount - 1);
            }
            *(begin_it + 0) = (man & 0xFFFFFFFF);
            *(begin_it + 1) = (man >> 32);
            limb_vector_lsr(begin_it, end_it, right_shift_amount);
        }
    }

    // Adjust result from sign
    if (sign_of_double(value)) {
        limb_vector_negate_inplace(begin_it, end_it);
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
void fixed_point_from_py_integer(
    const nb::int_& value,
    RANDOM_ACCESS_IT begin_it,
    RANDOM_ACCESS_IT end_it,
    int bits,
    int int_bits
)
{
    // Zero limb vector data
    std::fill(begin_it, end_it, 0);

    const auto int_limb_vec
        = python_long_to_limb_vec(value, std::distance(begin_it, end_it));
    std::copy(int_limb_vec.begin(), int_limb_vec.end(), begin_it);

    // Adjust the number
    const int frac_bits = bits - int_bits;
    if (frac_bits > 0) { // frac_bits > 0
        limb_vector_lsl(begin_it, end_it, frac_bits);
    } else {
        limb_vector_asr(begin_it, end_it, -frac_bits);
    }

    _overflow_twos_complement(begin_it, end_it, bits, int_bits);
}

template <typename INT_TYPE, typename RANDOM_ACCESS_IT>
void fixed_point_from_integer(
    const INT_TYPE value,
    RANDOM_ACCESS_IT begin_it,
    RANDOM_ACCESS_IT end_it,
    int bits,
    int int_bits
)
{
    static_assert(std::is_integral_v<INT_TYPE>, "`INT_TYPE` must be of integer type");
    APY_ASSERT(begin_it < end_it);

    const int frac_bits = bits - int_bits;
    constexpr bool INT_IS_SIGNED = std::is_signed_v<INT_TYPE>;
    apy_limb_t limb_fill_val = value < 0 ? -1 : 0;

    if constexpr (APY_LIMB_SIZE_BYTES >= sizeof(INT_TYPE)) {
        begin_it[0] = INT_TYPE(value);
        std::fill(begin_it + 1, end_it, limb_fill_val);
        if (frac_bits >= 0) {
            limb_vector_lsl(begin_it, end_it, frac_bits);
        } else {
            if constexpr (INT_IS_SIGNED) {
                limb_vector_asr(begin_it, end_it, -frac_bits);
            } else {
                limb_vector_lsr(begin_it, end_it, -frac_bits);
            }
        }
    } else {
        static_assert(2 * APY_LIMB_SIZE_BYTES == sizeof(INT_TYPE));
        std::array<apy_limb_t, 2> tmp_arr { UINT64_TO_LIMB(value) };
        if (std::distance(begin_it, end_it) * APY_LIMB_SIZE_BYTES < sizeof(INT_TYPE)) {
            // The whole integer *does not* fit into the destination limb vector. Shift
            // the data in the temporary array and then copy the result.
            APY_ASSERT(std::distance(begin_it, end_it) == 1);
            if (frac_bits >= 0) {
                limb_vector_lsl(std::begin(tmp_arr), std::end(tmp_arr), frac_bits);
            } else {
                if constexpr (INT_IS_SIGNED) {
                    limb_vector_asr(std::begin(tmp_arr), std::end(tmp_arr), -frac_bits);
                } else {
                    limb_vector_lsr(std::begin(tmp_arr), std::end(tmp_arr), -frac_bits);
                }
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
                if constexpr (INT_IS_SIGNED) {
                    limb_vector_asr(begin_it, end_it, -frac_bits);
                } else {
                    limb_vector_lsr(begin_it, end_it, -frac_bits);
                }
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
        auto make_fold = [&](auto order) {
            return [src_limbs, acc_limbs, &scratch](auto acc_it, auto src_it) {
                auto op1_abs = std::begin(scratch);
                auto op2_abs = op1_abs + acc_limbs;
                auto prod_abs = op2_abs + src_limbs;
                fixed_point_product<decltype(order)::value>(
                    acc_it,
                    src_it,
                    acc_it,
                    acc_limbs,
                    src_limbs,
                    acc_limbs,
                    op1_abs,
                    op2_abs,
                    prod_abs
                );
            };
        };
        if (acc_limbs >= src_limbs) {
            return make_fold(std::true_type {});
        }
        return make_fold(std::false_type {});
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
