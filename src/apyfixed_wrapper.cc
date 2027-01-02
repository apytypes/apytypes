#include "apycfixed.h"
#include "apycfixedarray.h"
#include "apyfixed.h"
#include "apyfixedarray.h" // Needed by: APyFixed::is_identical
#include "nanobind_util.h"

#include <nanobind/nanobind.h>
#include <nanobind/operators.h>
#include <nanobind/stl/complex.h>
#include <nanobind/stl/optional.h>

#include <new>
#include <type_traits>

namespace nb = nanobind;

static APyCFixed apyfixed_to_apycfixed(const APyFixed& value)
{
    return APyCFixed::from_apyfixed(value, value.int_bits(), value.frac_bits());
}

static APyCFixed
complex_to_apycfixed_with_spec(std::complex<double> value, const APyFixed& spec_source)
{
    return APyCFixed::from_complex(
        value, spec_source.int_bits(), spec_source.frac_bits()
    );
}

/*
 * Binding function of a custom R-operator (e.g., `__rmul__`) with non APyFixed type
 */
template <typename OP, typename L_TYPE>
static auto R_OP(const APyFixed& rhs, const L_TYPE& lhs) -> decltype(OP()(rhs, rhs))
{
    if constexpr (std::is_floating_point_v<L_TYPE>) {
        return OP()(APyFixed::from_double(lhs, rhs.int_bits(), rhs.frac_bits()), rhs);
    } else {
        return OP()(APyFixed::from_integer(lhs, rhs.int_bits(), rhs.frac_bits()), rhs);
    }
}

/*
 * Binding function of a custom L-operator (e.g., `__sub__`) with non APyFixed type
 */
template <typename OP, typename R_TYPE>
static auto L_OP(const APyFixed& lhs, const R_TYPE& rhs) -> decltype(OP()(lhs, lhs))
{
    if constexpr (std::is_floating_point_v<R_TYPE>) {
        return OP()(lhs, APyFixed::from_double(rhs, lhs.int_bits(), lhs.frac_bits()));
    } else {
        return OP()(lhs, APyFixed::from_integer(rhs, lhs.int_bits(), lhs.frac_bits()));
    }
}

void bind_fixed(nb::module_& m)
{
    auto cls = bind_scalar_class<APyFixed>(m, "APyFixed");
    cls
        /*
         * Constructor: construct from a Python arbitrary long integer object
         */
        .def(
            "__init__",
            [](APyFixed* self,
               const nb::int_& bit_pattern,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                new (self) APyFixed(bit_pattern, int_bits, frac_bits, bits);
            },
            nb::arg("bit_pattern"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Construct an :class:`APyFixed` from a bit pattern.

            `spec` may be any real or complex fixed-point scalar or array. Only its
            bit-specifiers are used, and it cannot be combined with explicit
            bit-specifiers.

            .. versionadded:: 0.6
            )pbdoc"
        )

        /*
         * Copy
         */
        .def("copy", &APyFixed::python_copy, R"pbdoc(
            Create a copy of the object.

            .. versionadded:: 0.3
            )pbdoc")
        .def("__copy__", &APyFixed::python_copy)
        .def("__deepcopy__", &APyFixed::python_deepcopy, nb::arg("memo"))

        /*
         * Pickling support
         */
        .def("__getstate__", &APyFixed::python_pickle)
        .def("__setstate__", &APyFixed::python_unpickle)

        /*
         * Arithmetic operations
         */
        .def(nb::self == nb::self)
        .def(nb::self != nb::self)
        .def(nb::self < nb::self)
        .def(nb::self <= nb::self)
        .def(nb::self > nb::self)
        .def(nb::self >= nb::self)

        .def(nb::self + nb::self, NB_NARG())
        .def(nb::self - nb::self, NB_NARG())
        .def(nb::self * nb::self, NB_NARG())
        .def(nb::self / nb::self, NB_NARG())
        .def(-nb::self)
        .def(+nb::self)
        .def(nb::self <<= int(), nb::rv_policy::none)
        .def(nb::self >>= int(), nb::rv_policy::none)
        /*
         * Logic operations
         */
        .def(nb::self & nb::self, bitwise_and_doc)
        .def(nb::self | nb::self, bitwise_or_doc)
        .def(nb::self ^ nb::self, bitwise_xor_doc)
        .def(~nb::self)

        /*
         * Arithmetic operations with integers
         */
        .def(nb::self == nb::int_())
        .def(nb::self != nb::int_())
        .def(nb::self < nb::int_())
        .def(nb::self <= nb::int_())
        .def(nb::self > nb::int_())
        .def(nb::self >= nb::int_())

        .def(nb::self + nb::int_(), NB_NARG())
        .def(nb::self - nb::int_(), NB_NARG())
        .def(nb::self * nb::int_(), NB_NARG())
        .def(nb::self / nb::int_(), NB_NARG())
        .def("__radd__", R_OP<STD_ADD<>, nb::int_>, NB_OP())
        .def("__rsub__", R_OP<STD_SUB<>, nb::int_>, NB_OP())
        .def("__rmul__", R_OP<STD_MUL<>, nb::int_>, NB_OP())
        .def("__rtruediv__", R_OP<STD_DIV<>, nb::int_>, NB_OP())

        /*
         * Arithmetic operations with floats
         */
        .def(nb::self == double())
        .def(nb::self != double())
        .def(nb::self < double())
        .def(nb::self > double())
        .def(nb::self <= double())
        .def(nb::self >= double())

        .def("__add__", L_OP<STD_ADD<>, double>, NB_OP())
        .def("__radd__", R_OP<STD_ADD<>, double>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, double>, NB_OP())
        .def("__rsub__", R_OP<STD_SUB<>, double>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, double>, NB_OP())
        .def("__rmul__", R_OP<STD_MUL<>, double>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, double>, NB_OP())
        .def("__rtruediv__", R_OP<STD_DIV<>, double>, NB_OP())

        /*
         * Arithmetic operations with Python complex
         */
        .def(
            "__add__",
            [](const APyFixed& self, std::complex<double> rhs) {
                return complex_to_apycfixed_with_spec(rhs, self) + self;
            },
            NB_OP()
        )
        .def(
            "__radd__",
            [](const APyFixed& self, std::complex<double> lhs) {
                return complex_to_apycfixed_with_spec(lhs, self) + self;
            },
            NB_OP()
        )
        .def(
            "__sub__",
            [](const APyFixed& self, std::complex<double> rhs) {
                return apyfixed_to_apycfixed(self)
                    - complex_to_apycfixed_with_spec(rhs, self);
            },
            NB_OP()
        )
        .def(
            "__rsub__",
            [](const APyFixed& self, std::complex<double> lhs) {
                return complex_to_apycfixed_with_spec(lhs, self)
                    - apyfixed_to_apycfixed(self);
            },
            NB_OP()
        )
        .def(
            "__mul__",
            [](const APyFixed& self, std::complex<double> rhs) {
                return complex_to_apycfixed_with_spec(rhs, self) * self;
            },
            NB_OP()
        )
        .def(
            "__rmul__",
            [](const APyFixed& self, std::complex<double> lhs) {
                return complex_to_apycfixed_with_spec(lhs, self) * self;
            },
            NB_OP()
        )
        .def(
            "__truediv__",
            [](const APyFixed& self, std::complex<double> rhs) {
                return complex_to_apycfixed_with_spec(rhs, self).rdiv(self);
            },
            NB_OP()
        )
        .def(
            "__rtruediv__",
            [](const APyFixed& self, std::complex<double> lhs) {
                return complex_to_apycfixed_with_spec(lhs, self) / self;
            },
            NB_OP()
        )
        .def("__pow__", &APyFixed::pown, NB_OP())

        /*
         * Methods
         */
        .def(
            "to_bits",
            &APyFixed::to_bits,
            R"pbdoc(
            Return underlying bit-pattern in an :class:`int`.

            Examples
            --------
            >>> import apytypes as apy

            Create fixed-point number `fx_a` of value -5.75

            >>> fx_a = apy.fx(-5.75, int_bits=4, frac_bits=4)

            Returns: 164 == 0xA4 == 0b10100100

            >>> fx_a.to_bits()
            164

            Returns
            -------
            :class:`int`
            )pbdoc"
        )
        .def(
            "__getitem__",
            &APyFixed::get_bit_value,
            nb::arg("index"),
            R"pbdoc(
            Get a single raw bit from the fixed-point bit pattern.

            .. versionadded:: 0.6

            Index ``0`` corresponds to the least-significant integer bit. Negative
            indices correspond to fractional bits.

            Parameters
            ----------
            index : :class:`int`
                Bit index in the fixed-point domain.

            Returns
            -------
            :class:`int`
                Either ``0`` or ``1``.
            )pbdoc"
        )
        .def(
            "__getitem__",
            &APyFixed::get_hdl_bit_range,
            nb::arg("index"),
            R"pbdoc(
            Get an inclusive HDL-style bit range from the raw fixed-point bit pattern.

            .. versionadded:: 0.6

            The slice syntax is interpreted as ``msb:lsb`` (inclusive), unlike
            regular Python slicing. Open-ended bounds are allowed:

            - ``x[3:]`` returns bits from index ``3`` down to the least-significant bit.
            - ``x[:3]`` returns bits from the most-significant bit down to index ``3``.

            Parameters
            ----------
            index : :class:`slice`
                HDL-style inclusive bit range with ``start >= stop``.

            Returns
            -------
            :class:`int`
                The extracted bit range as an unsigned integer.
            )pbdoc"
        )
        .def("to_fraction", &APyFixed::to_fraction, R"pbdoc(
            Get the exact rational value of the :class:`APyFixed`.

            .. versionadded:: 0.5

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.fx(0.125, int_bits=3, frac_bits=15)
            >>> a.to_fraction()
            Fraction(1, 8)

            Returns
            -------
            :class:`Fraction`
                A fraction representing the exact value of the fixed-point number.
            )pbdoc")
        .def("as_integer_ratio", &APyFixed::as_integer_ratio, R"pbdoc(
            Get (numerator, denominator)-tuple for the exact rational value of the :class:`APyFixed`.

            .. versionadded:: 0.5

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.fx(0.125, int_bits=3, frac_bits=15)
            >>> a.as_integer_ratio()
            (1, 8)

            Returns
            -------
            :class:`tuple`
                A tuple representing the exact value of the fixed-point number.
            )pbdoc")
        .def_prop_ro("bits", &APyFixed::bits, R"pbdoc(
            Total number of bits.

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro("frac_bits", &APyFixed::frac_bits, R"pbdoc(
            Number of fractional bits.

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro("int_bits", &APyFixed::int_bits, R"pbdoc(
            Number of integer bits.

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro("_is_negative", &APyFixed::is_negative)
        .def_prop_ro("_is_positive", &APyFixed::is_positive)
        .def("is_identical", &APyFixed::is_identical, nb::arg("other"), R"pbdoc(
            Test if two fixed-point objects are exactly identical.

            Two `APyFixed` objects are considered exactly identical if, and only if,
            they represent the same fixed-point value, and have the exact same
            bit-specification (`bits`, `int_bits`, and `frac_bits`). This is a more
            restrictive test than ``==``,  that only tests equality of the numerical
            fixed-point value.

            Parameters
            ----------
            other : :class:`APyFixed`
                The fixed-point number to test identicality against

            Examples
            --------
            >>> import apytypes as apy
            >>> fx_a = apy.fx(2.0, int_bits=3, frac_bits=3)
            >>> fx_b = apy.fx(2.0, int_bits=4, frac_bits=3)

            `fx_a` and `fx_b` store the same fixed-point value

            >>> fx_a == fx_b
            True

            `fx_a` and `fx_b` differ in the `int_bits` specifier

            >>> fx_a.is_identical(fx_b)
            False

            Returns
            -------
            :class:`bool`
            )pbdoc")
        .def_prop_ro("is_zero", &APyFixed::is_zero, R"pbdoc(
            True if the value equals zero, false otherwise.
            )pbdoc")
        .def(
            "cast",
            [](const APyFixed& self,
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
            Change format of the fixed-point number.

            This is the primary method for performing quantization and
            overflowing/saturation when dealing with APyTypes fixed-point numbers.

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
            >>> fx = apy.fx(2.125, int_bits=3, frac_bits=3)

            Truncation (2.0)

            >>> fx.cast(frac_bits=2, quantization=apy.QuantizationMode.TRN)
            APyFixed(8, int_bits=3, frac_bits=2)

            Rounding (2.25)

            >>> fx.cast(frac_bits=2, quantization=apy.QuantizationMode.RND)
            APyFixed(9, int_bits=3, frac_bits=2)

            Two's complement overflowing (-1.875)

            >>> fx.cast(int_bits=2, overflow=apy.OverflowMode.WRAP)
            APyFixed(17, int_bits=2, frac_bits=3)

            Returns
            -------
            :class:`APyFixed`
            )pbdoc"
        )
        .def_prop_ro("_vector_size", &APyFixed::vector_size)
        .def("_repr_latex_", &APyFixed::latex)
        .def_prop_ro(
            "leading_ones",
            &APyFixed::leading_ones,
            R"pbdoc(
            Number of leading ones.

            Returns
            -------
            :class:`int`
            )pbdoc"
        )
        .def_prop_ro(
            "leading_zeros",
            &APyFixed::leading_zeros,
            R"pbdoc(
            Number of leading zeros.

            Returns
            -------
            :class:`int`
            )pbdoc"
        )
        .def_prop_ro(
            "leading_fractional_zeros",
            &APyFixed::leading_fractional_zeros,
            R"pbdoc(
            Number of leading zeros after the binary fixed-point.

            Returns
            -------
            :class:`int`
            )pbdoc"
        )
        .def_prop_ro(
            "leading_signs",
            &APyFixed::leading_signs,
            R"pbdoc(
            Number of leading sign-bits.

            That is, the number of bits that is identical to the most significant bit.

            Returns
            -------
            :class:`int`
            )pbdoc"
        )
        .def_prop_ro(
            "trailing_zeros",
            &APyFixed::trailing_zeros,
            R"pbdoc(
            Number of trailing zeros.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`int`
            )pbdoc"
        )

        /*
         * Get real and imaginary part
         */
        .def_prop_ro("real", &APyFixed::python_copy, R"pbdoc(
            Real part.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`APyFixed`
            )pbdoc")
        .def_prop_ro("imag", &APyFixed::get_zero, R"pbdoc(
            Imaginary part.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`APyFixed`
            )pbdoc")

        /*
         * Dunder methods
         */
        .def("__abs__", &APyFixed::abs)
        .def(
            "next_up",
            &APyFixed::next_up,
            R"pbdoc(
            Return the next representable fixed-point number in the same format.

            The word length is not increased. At the maximum representable value,
            the result is unchanged: the operation saturates instead of wrapping.

            .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFixed`
            )pbdoc"
        )
        .def(
            "next_down",
            &APyFixed::next_down,
            R"pbdoc(
            Return the previous representable fixed-point number in the same format.

            The word length is not increased. At the minimum representable value,
            the result is unchanged: the operation saturates instead of wrapping.

            .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFixed`
            )pbdoc"
        )
        .def(
            "__int__",
            &APyFixed::to_integer,
            R"pbdoc(
            Convert to a Python integer, truncating toward zero.

            .. versionadded:: 0.6
            )pbdoc"
        )
        .def(
            "__trunc__",
            &APyFixed::to_integer,
            R"pbdoc(
            Convert to a Python integer, truncating toward zero.

            .. versionadded:: 0.6
            )pbdoc"
        )
        .def(
            "__bool__",
            [](const APyFixed& self) { return !self.is_zero(); },
            "Return whether the value is nonzero.\n\n.. versionadded:: 0.6"
        )
        .def("__float__", &APyFixed::operator double)
        .def("__repr__", &APyFixed::repr)
        .def("__str__", &APyFixed::to_string, nb::arg("base") = 10)
        .def("__lshift__", &APyFixed::operator<<, NB_OP("shift_amnt"))
        .def("__rshift__", &APyFixed::operator>>, NB_OP("shift_amnt"))

        /*
         * Static methods
         */
        .def_static(
            "from_float",
            [](const nb::object& value,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec,
               std::optional<OverflowMode> overflow_mode) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyFixed::from_number(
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
            Create an :class:`APyFixed` object from an :class:`int`, :class:`float`,
            :class:`APyFixed`, or :class:`APyFloat`.

            NumPy :class:`numpy.float16` and :code:`ml_dtypes.bfloat16` scalars
            are also accepted.

            .. attention::
                It is in all cases better to use :func:`~apytypes.APyFixed.cast` to
                create an :class:`APyFixed` from another :class:`APyFixed`.

            The input is rounded to nearest, ties away from zero
            (:class:`QuantizationMode.RND_INF`), before handling overflow.
            Specify two of `bits`, `int_bits`, `frac_bits`, or supply `spec`.

            Parameters
            ----------
            value : :class:`int`, :class:`float`
                Floating point value to initialize from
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
            >>> import apytypes as apy
            >>> fx_a = apy.APyFixed.from_float(1.234, int_bits=2, frac_bits=2)

            Fixed-point `fx_a`, initialized from the floating-point value 1.234,
            rounded to 1.25 as it is the closest representable number

            >>> fx_a
            APyFixed(5, int_bits=2, frac_bits=2)
            >>> str(fx_a)
            '1.25'

            Returns
            -------
            :class:`APyFixed`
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
                return APyFixed::from_number(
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
            Alias for :func:`~apytypes.APyFixed.from_float`.

            `spec` accepts a real or complex fixed-point scalar or array and copies
            only its bit-specifiers.

            .. versionadded:: 0.6
            )pbdoc"
        )
        .def_static(
            "from_str",
            [](std::string string_value,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               int base,
               std::optional<int> bits,
               const nb::object& spec,
               std::optional<OverflowMode> overflow_mode) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyFixed::from_string(
                    string_value,
                    int_bits,
                    frac_bits,
                    base,
                    bits,
                    overflow_mode.value_or(get_fixed_conversion_overflow_mode())
                );
            },
            nb::arg("string_value"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("base") = 10,
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("overflow_mode") = nb::none(),
            R"pbdoc(
            Create an :class:`APyFixed` object from :class:`str`.

            Exactly two of three bit-specifiers (`bits`, `int_bits`, `frac_bits`) must
            be set.

            Parameters
            ----------
            string_value : str
                String to initialize the value from
            int_bits : :class:`int`, optional
                Number of integer bits in the created fixed-point object
            frac_bits : :class:`int`, optional
                Number of fractional bits in the created fixed-point object
            base : :class:`int`, default: 10
                Numeric base used in `string_value`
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
            >>> import apytypes as apy

            Larger fixed-point value initialization from a string (base-10)

            >>> fx_a = apy.APyFixed.from_str(
            ...     "-1376018206341311063223476816643087998331620501540496640."
            ...     "021222579872958058370179355618716816066859017361262100333952697594702"
            ...     "314679773970519809467311447652539955943903993200932791396783892142688"
            ...     "708904952458654442554723081083186210082207584128592922850820472478833"
            ...     "257136662269306798708182072507551281664490003441493733349403017982015"
            ...     "56238154807942919433116912841796875",
            ...     bits=511,
            ...     int_bits=199,
            ...     base=10
            ... )

            Returns
            -------
            :class:`APyFixed`
            )pbdoc"
        );

    bind_ndarray_arithmetic<APyFixedArray, APyCFixedArray>(cls);
}
