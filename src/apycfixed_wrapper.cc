#include "apycfixed.h"
#include "apycfixedarray.h" // Needed by: APyCFixed::is_identical
#include "apyfixed.h"
#include "nanobind_util.h"

#include <nanobind/nanobind.h>
#include <nanobind/operators.h>
#include <nanobind/stl/complex.h>
#include <nanobind/stl/optional.h>

namespace nb = nanobind;

#include <new>
#include <type_traits>

/*
 * Binding function of a custom R-operator (e.g., `__rmul__`) with non APyCFixed type
 */
template <typename OP, typename L_TYPE>
static auto R_OP(const APyCFixed& rhs, const L_TYPE& lhs) -> decltype(OP()(rhs, rhs))
{
    if constexpr (std::is_same_v<std::complex<double>, L_TYPE>) {
        return OP()(APyCFixed::from_complex(lhs, rhs.int_bits(), rhs.frac_bits()), rhs);
    } else if constexpr (std::is_floating_point_v<L_TYPE>) {
        return OP()(APyCFixed::from_double(lhs, rhs.int_bits(), rhs.frac_bits()), rhs);
    } else if constexpr (std::is_same_v<APyFixed, L_TYPE>) {
        return OP()(
            APyCFixed::from_apyfixed(lhs, lhs.int_bits(), lhs.frac_bits()), rhs
        );
    } else if constexpr (std::is_same_v<L_TYPE, nb::int_>) {
        return OP()(APyCFixed::from_integer(lhs, rhs.int_bits(), rhs.frac_bits()), rhs);
    } else {
        return OP()(lhs, rhs);
    }
}

/*
 * Binding function of a custom L-operator (e.g., `__sub__`) with non APyCFixed type
 */
template <typename OP, typename R_TYPE>
static auto L_OP(const APyCFixed& lhs, const R_TYPE& rhs) -> decltype(OP()(lhs, lhs))
{
    if constexpr (std::is_same_v<std::complex<double>, R_TYPE>) {
        return OP()(lhs, APyCFixed::from_complex(rhs, lhs.int_bits(), lhs.frac_bits()));
    } else if constexpr (std::is_floating_point_v<R_TYPE>) {
        return OP()(lhs, APyFixed::from_double(rhs, lhs.int_bits(), lhs.frac_bits()));
    } else if constexpr (std::is_same_v<nb::int_, R_TYPE>) {
        return OP()(lhs, APyFixed::from_integer(rhs, lhs.int_bits(), lhs.frac_bits()));
    } else if constexpr (std::is_same_v<APyFixed, R_TYPE>) {
        return OP()(
            lhs, APyCFixed::from_apyfixed(rhs, rhs.int_bits(), rhs.frac_bits())
        );
    } else {
        return OP()(lhs, rhs);
    }
}

void bind_cfixed(nb::module_& m)
{
    auto cls = bind_scalar_class<APyCFixed>(m, "APyCFixed");
    cls
        /*
         * Constructor: construct from a Python arbitrary long integer object
         */
        .def(
            "__init__",
            [](APyCFixed* self,
               const nb::int_& bit_pattern,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                new (self) APyCFixed(bit_pattern, int_bits, frac_bits, bits);
            },
            nb::arg("bit_pattern"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Construct an :class:`APyCFixed` from a bit pattern.

            `spec` may be any real or complex fixed-point scalar or array. Only its
            bit-specifiers are used, and it cannot be combined with explicit
            bit-specifiers.

            .. versionadded:: 0.6
            )pbdoc"
        )

        .def(
            "__init__",
            [](APyCFixed* self,
               const nb::typed<nb::tuple, nb::int_, nb::int_>& bit_pattern,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                new (self) APyCFixed(bit_pattern, int_bits, frac_bits, bits);
            },
            nb::arg("bit_pattern"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Construct an :class:`APyCFixed` from real and imaginary bit patterns.

            `spec` may be any real or complex fixed-point scalar or array. Only its
            bit-specifiers are used, and it cannot be combined with explicit
            bit-specifiers.

            .. versionadded:: 0.6
            )pbdoc"
        )

        /*
         * Copy
         */
        .def("copy", &APyCFixed::python_copy, R"pbdoc(
            Create a copy of the object.

            .. versionadded:: 0.3
            )pbdoc")
        .def("__copy__", &APyCFixed::python_copy)
        .def("__deepcopy__", &APyCFixed::python_deepcopy, nb::arg("memo"))

        /*
         * Pickling support
         */
        .def("__getstate__", &APyCFixed::python_pickle)
        .def("__setstate__", &APyCFixed::python_unpickle)

        /*
         * Arithmetic operations
         */
        .def(nb::self == nb::self)
        .def(nb::self != nb::self)

        .def(nb::self + nb::self, NB_NARG())
        .def(nb::self - nb::self, NB_NARG())
        .def(nb::self * nb::self, NB_NARG())
        .def(nb::self / nb::self, NB_NARG())
        .def(-nb::self)
        .def(+nb::self)
        .def(nb::self <<= int(), nb::rv_policy::none)
        .def(nb::self >>= int(), nb::rv_policy::none)

        /*
         * Arithmetic operations with integers
         */
        .def(nb::self == nb::int_())
        .def(nb::self != nb::int_())

        .def("__add__", L_OP<STD_ADD<>, nb::int_>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, nb::int_>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, nb::int_>, NB_OP())
        .def(
            "__truediv__",
            [](const APyCFixed& self, const nb::int_& rhs) {
                auto rhs_fx
                    = APyFixed::from_integer(rhs, self.int_bits(), self.frac_bits());
                return self / rhs_fx;
            },
            NB_OP()
        )
        .def("__radd__", R_OP<STD_ADD<>, nb::int_>, NB_OP())
        .def("__rsub__", R_OP<STD_SUB<>, nb::int_>, NB_OP())
        .def(
            "__rmul__",
            [](const APyCFixed& self, const nb::int_& lhs) {
                auto lhs_fx
                    = APyFixed::from_integer(lhs, self.int_bits(), self.frac_bits());
                return self * lhs_fx;
            },
            NB_OP()
        )
        .def(
            "__rtruediv__",
            [](const APyCFixed& self, const nb::int_& lhs) {
                auto lhs_fx
                    = APyFixed::from_integer(lhs, self.int_bits(), self.frac_bits());
                return self.rdiv(lhs_fx);
            },
            NB_OP()
        )

        /*
         * Arithmetic operations with floats
         */
        .def(nb::self == double())
        .def(nb::self != double())

        .def("__add__", L_OP<STD_ADD<>, double>, NB_OP())
        .def("__radd__", R_OP<STD_ADD<>, double>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, double>, NB_OP())
        .def("__rsub__", R_OP<STD_SUB<>, double>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, double>, NB_OP())
        .def(
            "__rmul__",
            [](const APyCFixed& self, double lhs) {
                auto lhs_fx
                    = APyFixed::from_double(lhs, self.int_bits(), self.frac_bits());
                return self * lhs_fx;
            },
            NB_OP()
        )
        .def(
            "__truediv__",
            [](const APyCFixed& self, double rhs) {
                auto rhs_fx
                    = APyFixed::from_double(rhs, self.int_bits(), self.frac_bits());
                return self / rhs_fx;
            },
            NB_OP()
        )
        .def(
            "__rtruediv__",
            [](const APyCFixed& self, double lhs) {
                auto lhs_fx
                    = APyFixed::from_double(lhs, self.int_bits(), self.frac_bits());
                return self.rdiv(lhs_fx);
            },
            NB_OP()
        )

        /*
         * Arithmetic operations with Python complex
         */
        .def(nb::self == std::complex<double>())
        .def(nb::self != std::complex<double>())

        .def("__add__", L_OP<STD_ADD<>, std::complex<double>>, NB_OP())
        .def("__radd__", R_OP<STD_ADD<>, std::complex<double>>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, std::complex<double>>, NB_OP())
        .def("__rsub__", R_OP<STD_SUB<>, std::complex<double>>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, std::complex<double>>, NB_OP())
        .def("__rmul__", R_OP<STD_MUL<>, std::complex<double>>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, std::complex<double>>, NB_OP())
        .def("__rtruediv__", R_OP<STD_DIV<>, std::complex<double>>, NB_OP())

        /*
         * Arithmetic operations with `APyFixed`
         */
        .def("__eq__", L_OP<std::equal_to<>, APyFixed>, NB_OP())
        .def("__ne__", L_OP<std::not_equal_to<>, APyFixed>, NB_OP())

        .def("__add__", L_OP<STD_ADD<>, APyFixed>, NB_OP())
        .def("__radd__", R_OP<STD_ADD<>, APyFixed>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, APyFixed>, NB_OP())
        .def("__rsub__", R_OP<STD_SUB<>, APyFixed>, NB_OP())
        .def(
            "__mul__",
            [](const APyCFixed& a, const APyFixed& b) { return a * b; },
            nb::is_operator()
        )
        .def(
            "__rmul__",
            [](const APyCFixed& a, const APyFixed& b) { return a * b; },
            nb::is_operator()
        )
        .def(
            "__truediv__",
            [](const APyCFixed& self, const APyFixed& rhs) { return self / rhs; },
            NB_OP()
        )
        .def(
            "__rtruediv__",
            [](const APyCFixed& self, const APyFixed& lhs) { return self.rdiv(lhs); },
            NB_OP()
        )

        /*
         * Logic operations
         */
        .def(nb::self & nb::self, bitwise_and_doc)
        .def(nb::self | nb::self, bitwise_or_doc)
        .def(nb::self ^ nb::self, bitwise_xor_doc)
        .def(~nb::self)

        /*
         * Get real and imaginary part
         */
        .def_prop_ro("real", &APyCFixed::get_real, R"pbdoc(
            Real part.

            Returns
            -------
            :class:`APyFixed`
            )pbdoc")
        .def_prop_ro("imag", &APyCFixed::get_imag, R"pbdoc(
            Imaginary part.

            Returns
            -------
            :class:`APyFixed`
            )pbdoc")

        /*
         * Methods
         */
        .def(
            "to_bits",
            [](const APyCFixed& self) -> nb::typed<nb::tuple, nb::int_, nb::int_> {
                return nb::typed<nb::tuple, nb::int_, nb::int_>(self.to_bits());
            },
            R"pbdoc(
            Return underlying bit-pattern in a :class:`tuple` of :class:`int`.

            Examples
            --------
            Create complex-valued fixed-point number `fx_a` of value -5.75 + 2j and
            show its bit pattern (real, imag)

            >>> import apytypes as apy
            >>> fx_a = apy.fx(-5.75 + 2j, int_bits=4, frac_bits=4)
            >>> fx_a.to_bits()
            (164, 32)

            Returns
            -------
            :class:`tuple` of :class:`int`
            )pbdoc"
        )
        .def_prop_ro("bits", &APyCFixed::bits, R"pbdoc(
             Total number of bits.

             Returns
             -------
             :class:`int`
             )pbdoc")
        .def_prop_ro("frac_bits", &APyCFixed::frac_bits, R"pbdoc(
             Number of fractional bits.

             Returns
             -------
             :class:`int`
             )pbdoc")
        .def_prop_ro("int_bits", &APyCFixed::int_bits, R"pbdoc(
             Number of integer bits.

             Returns
             -------
             :class:`int`
             )pbdoc")
        .def("is_identical", &APyCFixed::is_identical, nb::arg("other"), R"pbdoc(
            Test if two fixed-point objects are exactly identical.

            Two `APyCFixed` objects are considered exactly identical if, and only if,
            they represent the same fixed-point value, and have the exact same
            bit-specification (`bits`, `int_bits`, and `frac_bits`). This is a more
            restrictive test than ``==``,  that only tests equality of the numerical
            fixed-point value.

            Parameters
            ----------
            other : :class:`APyCFixed`
                The fixed-point number to test identicality against

            Examples
            --------
            Complex-valued fixed-point `fx_a` and `fx_b`. They are equal, as they store
            the same value, but they are *not* identical as the differ in the `int_bits`
            specifier.

            >>> import apytypes as apy
            >>> fx_a = apy.fx(2.0 + 3.0j, int_bits=3, frac_bits=3)
            >>> fx_b = apy.fx(2.0 + 3.0j, int_bits=4, frac_bits=3)
            >>> fx_a == fx_b
            True
            >>> fx_a.is_identical(fx_b)
            False

            Returns
            -------
            :class:`bool`
            )pbdoc")
        .def_prop_ro(
            "leading_ones",
            &APyCFixed::leading_ones,
            R"pbdoc(
            Number of leading ones.

            Minimum of real and imaginary parts.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`int`
            )pbdoc"
        )
        .def_prop_ro(
            "leading_zeros",
            &APyCFixed::leading_zeros,
            R"pbdoc(
            Number of leading zeros.

            Minimum of real and imaginary parts.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`int`
            )pbdoc"
        )
        /*.def_prop_ro(
            "leading_fractional_zeros",
            &APyCFixed::leading_fractional_zeros,
            R"pbdoc(
            Number of leading zeros after the binary fixed-point.

            Minimum of real and imaginary parts.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`int`
            )pbdoc"
        )*/
        .def_prop_ro(
            "leading_signs",
            &APyCFixed::leading_signs,
            R"pbdoc(
            Number of leading sign-bits.

            That is, the number of bits that is identical to the most significant bit.

            Minimum of real and imaginary parts.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`int`
            )pbdoc"
        )
        .def_prop_ro(
            "trailing_zeros",
            &APyCFixed::trailing_zeros,
            R"pbdoc(
            Number of trailing zeros.

            Minimum of real and imaginary parts.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`int`
            )pbdoc"
        )
        .def_prop_ro("is_zero", &APyCFixed::is_zero, R"pbdoc(
            True if the value equals zero, false otherwise.
            )pbdoc")
        .def(
            "cast",
            [](const APyCFixed& self,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<QuantizationMode> quantization,
               std::optional<OverflowMode> overflow,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return self.cast(int_bits, frac_bits, quantization, overflow, bits);
            },
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("quantization") = nb::none(),
            nb::arg("overflow") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Change format of the complex-valued fixed-point number.

            This is the primary method for performing quantization and
            overflowing/saturation when dealing with APyTypes fixed-point numbers.
            The specified quantization and overflow are applied piecewise to the real and
            imaginary part.

            Specify only `int_bits` to keep the current `frac_bits`, or only
            `frac_bits` to keep the current `int_bits`. You can also specify any
            two of `bits`, `int_bits`, and `frac_bits`. `bits` alone is not enough.

            Parameters
            ----------
            int_bits : :class:`int`, optional
                Number of integer bits in the result.
            frac_bits : :class:`int`, optional
                Number of fractional bits in the result.
            quantization : :class:`QuantizationMode`, optional
                Quantization mode to use in this cast.
            overflow : :class:`OverflowMode`, optional
                Overflowing mode to use in this cast.
            bits : :class:`int`, optional
                Total number of bits in the result.
            spec : fixed-point scalar or array, optional
                Use its bit-specifiers as the result format. Real and complex types are
                both accepted; only bit-specifiers are used. Cannot be combined with
                explicit bit-specifiers.

                .. versionadded:: 0.6

            Examples
            --------
            >>> import apytypes as apy
            >>> fx = apy.fx(2.125 + 1.625j, int_bits=3, frac_bits=3)

            Truncation: 2.0 + 1.5j

            >>> fx.cast(frac_bits=2, quantization=apy.QuantizationMode.TRN)
            APyCFixed((8, 6), int_bits=3, frac_bits=2)

            Fixed-point rounding: 2.25 + 1.75j

            >>> fx.cast(frac_bits=2, quantization=apy.QuantizationMode.RND)
            APyCFixed((9, 7), int_bits=3, frac_bits=2)

            Two's complement overflowing: -1.875 + 1.625j

            >>> fx.cast(int_bits=2, overflow=apy.OverflowMode.WRAP)
            APyCFixed((17, 13), int_bits=2, frac_bits=3)

            Returns
            -------
            :class:`APyCFixed`
            )pbdoc"
        )
        .def(
            "conj",
            &APyCFixed::conj,
            R"pbdoc(
            Return complex conjugate.

            The complex conjugate has one additional integer bit so that the result
            never overflows.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`APyCFixed`
            )pbdoc"
        )

        /*
         * Dunder methods
         */
        .def("__repr__", &APyCFixed::repr)
        .def("__str__", &APyCFixed::to_string, nb::arg("base") = 10)
        .def(
            "__bool__",
            [](const APyCFixed& self) { return !self.is_zero(); },
            "Return whether the value is nonzero.\n\n.. versionadded:: 0.6"
        )
        .def("__complex__", &APyCFixed::to_complex)
        .def("__lshift__", &APyCFixed::operator<<, NB_OP("shift_amnt"))
        .def("__rshift__", &APyCFixed::operator>>, NB_OP("shift_amnt"))

        /*
         * LaTeX representation
         */
        .def("_repr_latex_", &APyCFixed::latex)

        /*
         * Static methods
         */
        .def_static(
            "from_complex",
            [](const nb::object& value,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec,
               std::optional<OverflowMode> overflow_mode) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyCFixed::from_number(
                    value,
                    int_bits,
                    frac_bits,
                    bits,
                    overflow_mode.value_or(get_fixed_conversion_overflow_mode())
                );
            },
            nb::arg("value"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("overflow_mode") = nb::none(),
            R"pbdoc(
            Create an :class:`APyCFixed` object from an :class:`int`, :class:`float`,
            :class:`complex`, :class:`APyFixed`, :class:`APyFloat`, or :class:`APyCFixed`.

            .. attention::
                It is in all cases better to use :func:`~apytypes.APyCFixed.cast` to
                create an :class:`APyCFixed` from an :class:`APyCFixed`.

            The input is rounded to nearest, ties away from zero
            (:class:`QuantizationMode.RND_INF`), before handling overflow.
            Specify two of `bits`, `int_bits`, `frac_bits`, or supply `spec`.

            Parameters
            ----------
            value : :class:`int`, :class:`float`, :class:`complex`
                Value to initialize from
            int_bits : :class:`int`, optional
                Number of integer bits in the created fixed-point object
            frac_bits : :class:`int`, optional
                Number of fractional bits in the created fixed-point object
            bits : :class:`int`, optional
                Total number of bits in the created fixed-point object
            overflow_mode : :class:`OverflowMode`, optional
                Override the current fixed-point conversion overflow mode
                (initially :class:`OverflowMode.WRAP`). Use :class:`OverflowMode.SAT`
                to saturate or :class:`OverflowMode.ERROR` to raise :exc:`OverflowError`.

                .. versionadded:: 0.6
            spec : fixed-point scalar or array, optional
                Use its bit-specifiers as the output format. Real and complex types are
                both accepted; only bit-specifiers are used.

                .. versionadded:: 0.6

            Examples
            --------
            Complex-valued fixed-point `fx_a`, initialized from the complex number 1.234
            + 0.4j, rounded to 1.25 + 0.5j as it is the closest representable number.

            >>> import apytypes as apy
            >>> fx_a = apy.APyCFixed.from_complex(1.234 + 0.4j, int_bits=2, frac_bits=2)
            >>> fx_a
            APyCFixed((5, 2), int_bits=2, frac_bits=2)
            >>> print(fx_a)
            (1.25+0.5j)

            Returns
            -------
            :class:`APyCFixed`
            )pbdoc"
        )
        .def_static(
            "from_float",
            [](const nb::object& value,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec,
               std::optional<OverflowMode> overflow_mode) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyCFixed::from_number(
                    value,
                    int_bits,
                    frac_bits,
                    bits,
                    overflow_mode.value_or(get_fixed_conversion_overflow_mode())
                );
            },
            nb::arg("value"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("overflow_mode") = nb::none(),
            R"pbdoc(
            Alias for :func:`~apytypes.APyCFixed.from_complex`.

            `spec` accepts a real or complex fixed-point scalar or array and copies
            only its bit-specifiers.

            .. versionadded:: 0.6
            )pbdoc"
        )
        .def_static(
            "from_number",
            [](const nb::object& value,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec,
               std::optional<OverflowMode> overflow_mode) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyCFixed::from_number(
                    value,
                    int_bits,
                    frac_bits,
                    bits,
                    overflow_mode.value_or(get_fixed_conversion_overflow_mode())
                );
            },
            nb::arg("value"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("overflow_mode") = nb::none(),
            R"pbdoc(
            Alias for :func:`~apytypes.APyCFixed.from_complex`.

            `spec` accepts a real or complex fixed-point scalar or array and copies
            only its bit-specifiers.

            .. versionadded:: 0.6
            )pbdoc"
        );

    bind_ndarray_arithmetic<APyFixedArray, APyCFixedArray>(cls);
}
