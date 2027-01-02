#ifndef APYTYPES_FIXED_BROADCAST_H
#define APYTYPES_FIXED_BROADCAST_H

#include "apyarray.h"
#include "apycfixed_util.h"

// Broadcast directly between limb buffers. The layout, result width and
// scratch space are common to every row, including singleton rows.
template <typename T, typename Array>
template <typename Op, typename RHS>
Array APyArray<T, Array>::broadcast_fixed(
    const RHS& rhs, std::string_view name, int bits, int int_bits
) const
{
    const auto& lhs = *static_cast<const Array*>(this);
    Array result(
        APyBufferForOverwrite {}, binary_broadcast_shape(rhs, name), { bits, int_bits }
    );
    constexpr std::size_t components = std::is_same_v<Array, APyCFixedArray> ? 2 : 1;
    constexpr bool complex_rhs = std::is_same_v<RHS, APyCFixedArray>;
    const auto m = _itemsize / components;
    const auto n = rhs._itemsize / (complex_rhs ? 2 : 1);
    const auto width = result._itemsize / components;

    // Row increments are in elements. Pass component storage strides to the kernels.
    auto rows = [&](auto run) {
        broadcast_rows(
            rhs, result, [&](auto x, auto y, auto out, auto count, auto xi, auto yi) {
                run(x, y, out, count, xi * _itemsize, yi * rhs._itemsize);
            }
        );
    };
    if constexpr (std::is_same_v<Op, std::divides<>>) {
        const auto shift = rhs.bits();
        // All numerators in a zero-stride row share the same divisor.
        auto divide = [&](auto prepare, auto apply) {
            rows([&](auto x, auto y, auto out, auto count, auto dx, auto dy) {
                for (std::size_t i = 0; i < count;) {
                    if (limb_vector_is_zero(y, y + rhs._itemsize)) {
                        PyErr_SetString(
                            PyExc_ZeroDivisionError, "fixed-point division by zero"
                        );
                        throw nb::python_error();
                    }
                    const auto denominator = prepare(y);
                    const auto end = dy ? i + 1 : count;
                    for (; i < end; ++i) {
                        apply(x + i * dx, y, out + i * result._itemsize, denominator);
                    }
                    y += dy;
                }
            });
        };
        if constexpr (complex_rhs) {
            const int div_bits = bits + shift;
            if (unsigned(div_bits) <= APY_LIMB_SIZE_BITS) {
                divide(
                    [](auto y) { return apy_limb_signed_t(y[0] * y[0] + y[1] * y[1]); },
                    [&](auto x, auto y, auto out, auto den) {
                        out[0] = apy_limb_signed_t((x[0] * y[0] + x[1] * y[1]) << shift)
                            / den;
                        out[1] = apy_limb_signed_t((x[1] * y[0] - x[0] * y[1]) << shift)
                            / den;
                    }
                );
                return result;
            }
#ifdef APY_HAVE_WIDE_LIMB
            if (unsigned(div_bits) <= 2 * APY_LIMB_SIZE_BITS) {
                divide(
                    [&](auto y) { return WideComplexDenominator(y, shift); },
                    [&](auto x, auto, auto out, const auto& den) {
                        complex_divide_wide(
                            out,
                            width,
                            fixed_load_wide(x, m),
                            fixed_load_wide(x + m, m),
                            den
                        );
                    }
                );
                return result;
            }
#endif
            const auto div_limbs = bits_to_limbs(div_bits);
            ScratchVector<apy_limb_t, 64> scratch(2 + 2 * m + 4 * n + 2 * div_limbs);
            auto prod = scratch.begin();
            auto num = prod + 2 + 2 * m + 2 * n;
            auto den = num + div_limbs;
            auto quotient = den + 2 * n;
            divide(
                [&](auto y) { return prepare_complex_denominator(y, n, den, prod); },
                [&](auto x, auto y, auto out, const auto& prepared) {
                    complex_fixed_point_division(
                        x,
                        y,
                        out,
                        m,
                        n,
                        width,
                        shift,
                        div_limbs,
                        prod,
                        den,
                        num,
                        quotient,
                        &prepared
                    );
                }
            );
        } else {
            if (width == 1) {
                divide(
                    [](auto y) { return apy_limb_signed_t(*y); },
                    [&](auto x, auto, auto out, auto den) {
                        for (std::size_t c = 0; c < components; ++c) {
                            out[c] = apy_limb_signed_t(x[c] << shift) / den;
                        }
                    }
                );
                return result;
            }
#ifdef APY_HAVE_WIDE_LIMB
            if (width == 2) {
                divide(
                    [&](auto y) { return fixed_load_wide(y, n); },
                    [&](auto x, auto, auto out, auto den) {
                        fixed_divide_wide_by_scalar(out, x, m, components, den, shift);
                    }
                );
                return result;
            }
#endif
            ScratchVector<apy_limb_t, 16> scratch(width), den(n);
            divide(
                [&](auto y) {
                    const bool negative = limb_vector_abs(y, y + n, den.begin());
                    const auto size = significant_limbs(den.begin(), den.end());
                    return std::make_tuple(
                        negative, size, APyDivInverse::prepare_inplace(den.data(), size)
                    );
                },
                [&](auto x, auto, auto out, const auto& prepared) {
                    const auto& [negative, size, inverse] = prepared;
                    for (std::size_t c = 0; c < components; ++c) {
                        fixed_point_division_precomputed_denominator(
                            out + c * width,
                            x + c * m,
                            x + (c + 1) * m,
                            den.begin(),
                            size,
                            inverse,
                            negative,
                            shift,
                            width,
                            scratch
                        );
                    }
                }
            );
        }
    } else if constexpr (std::is_same_v<Op, std::multiplies<>>) {
        auto multiply = [&](auto product) {
            rows([&](auto x, auto y, auto out, auto count, auto dx, auto dy) {
                for (std::size_t i = 0; i < count; ++i) {
                    product(x + i * dx, y + i * dy, out + i * result._itemsize);
                }
            });
        };
        if constexpr (!complex_rhs) {
            if (width == 1) {
                multiply([](auto x, auto y, auto out) {
                    for (std::size_t c = 0; c < components; ++c) {
                        out[c] = x[c] * *y;
                    }
                });
                return result;
            }
            multiply([&](auto x, auto y, auto out) {
                for (std::size_t c = 0; c < components; ++c) {
                    signed_fixed_point_product(
                        out + c * width, width, x + c * m, m, y, n
                    );
                }
            });
        } else if (width == 1) {
            multiply([](auto x, auto y, auto out) {
                out[0] = x[0] * y[0] - x[1] * y[1];
                out[1] = x[0] * y[1] + x[1] * y[0];
            });
        } else if (width == 2) {
            if (m == 2) {
                multiply([](auto x, auto y, auto out) {
                    complex_product_two_limbs<2, 1, true>(x, y).store(out);
                });
            } else if (n == 2) {
                multiply([](auto x, auto y, auto out) {
                    complex_product_two_limbs<1, 2, true>(x, y).store(out);
                });
            } else {
                multiply([](auto x, auto y, auto out) {
                    complex_product_two_limbs<1, 1, true>(x, y).store(out);
                });
            }
        } else {
            multiply([&](auto x, auto y, auto out) {
                complex_fixed_point_product(x, y, out, m, n, width);
            });
        }
    } else {
        const auto x_shift = result.frac_bits() - lhs.frac_bits();
        const auto y_shift = result.frac_bits() - rhs.frac_bits();
        if (width == 1) {
            rows([&](auto x, auto y, auto out, auto count, auto dx, auto dy) {
                for (std::size_t i = 0; i < count; ++i) {
                    for (std::size_t c = 0; c < components; ++c) {
                        out[i * components + c]
                            = Op {}(x[i * dx + c] << x_shift, y[i * dy + c] << y_shift);
                    }
                }
            });
            return result;
        }
        ScratchVector<apy_limb_t, 16> left(result._itemsize), right(result._itemsize);
        rows([&](auto x, auto y, auto out, auto count, auto dx, auto dy) {
            if (!dx) {
                _cast_no_quantize_no_overflow(
                    x, left.data(), m, width, components, x_shift
                );
            }
            for (std::size_t i = 0; i < count; ++i, out += result._itemsize) {
                if (dx) {
                    _cast_no_quantize_no_overflow(
                        x + i * dx, out, m, width, components, x_shift
                    );
                } else {
                    std::copy_n(left.data(), result._itemsize, out);
                }
                if (dy || !i) {
                    _cast_no_quantize_no_overflow(
                        y + i * dy, right.data(), n, width, components, y_shift
                    );
                }
                for (std::size_t c = 0; c < components; ++c) {
                    combine_fixed_limbs<Op>(
                        out + c * width, right.data() + c * width, width
                    );
                }
            }
        });
    }
    return result;
}

#endif
