#include "apycfloat.h"
#include "apycfloatarray.h"
#include "apyfixed.h"
#include "apyfloat.h"
#include "apyfloat_fused_dot.h"
#include "apyfloatarray.h" // Needed by: APyFloat::is_identical
#include "nanobind_util.h"

#include <nanobind/nanobind.h>
#include <nanobind/operators.h>
#include <nanobind/stl/complex.h>
#include <nanobind/stl/optional.h>

#include <functional>
#include <type_traits>

namespace nb = nanobind;

template <typename OP> static bool compare_integer(const APyFloat& x, const nb::int_& y)
{
    return OP()(x, APyFloat::comparison_integer(y));
}

/*
 * Binding function of a custom R-operator (e.g., `__rmul__`) with non APyFloat type
 */
template <typename OP, typename L_TYPE>
static auto R_OP(const APyFloat& rhs, const L_TYPE& lhs) -> decltype(OP()(rhs, rhs))
{
    [[maybe_unused]] int exp_bits = rhs.get_exp_bits();
    [[maybe_unused]] int man_bits = rhs.get_man_bits();
    [[maybe_unused]] exp_t bias = rhs.get_bias();
    [[maybe_unused]] const bool subnormals = rhs.get_subnormals();
    if constexpr (std::is_floating_point_v<L_TYPE>) {
        return OP()(
            APyFloat::from_double(lhs, exp_bits, man_bits, bias, subnormals), rhs
        );
    } else {
        return OP()(
            APyFloat::from_integer(lhs, exp_bits, man_bits, bias, subnormals), rhs
        );
    }
}

/*
 * Binding function of a custom L-operator (e.g., `__sub__`) with non APyFloat type
 */
template <typename OP, typename R_TYPE>
static auto L_OP(const APyFloat& lhs, const R_TYPE& rhs) -> decltype(OP()(lhs, lhs))
{
    [[maybe_unused]] int exp_bits = lhs.get_exp_bits();
    [[maybe_unused]] int man_bits = lhs.get_man_bits();
    [[maybe_unused]] exp_t bias = lhs.get_bias();
    [[maybe_unused]] const bool subnormals = lhs.get_subnormals();
    if constexpr (std::is_floating_point_v<R_TYPE>) {
        return OP()(
            lhs, APyFloat::from_double(rhs, exp_bits, man_bits, bias, subnormals)
        );
    } else {
        return OP()(
            lhs, APyFloat::from_integer(rhs, exp_bits, man_bits, bias, subnormals)
        );
    }
}

template <typename OP, bool Reflected = false>
static APyCFloat complex_op(const APyFloat& self, std::complex<double> other)
{
    const auto [exp_bits, man_bits, bias, subnormals] = self.spec();
    const APyCFloat x(self.get_data(), exp_bits, man_bits, bias, subnormals);
    const auto y = APyCFloat::from_complex(other, exp_bits, man_bits, bias, subnormals);
    return Reflected ? OP()(y, x) : OP()(x, y);
}

template <typename OP, typename TYPE>
static auto UN_OP(const TYPE& in) -> decltype(OP()(in))
{
    return OP()(in);
}

template <typename OP, typename L_TYPE, typename R_TYPE>
static auto BIN_OP(const L_TYPE& lhs, const R_TYPE& rhs) -> decltype(OP()(lhs, rhs))
{
    return OP()(lhs, rhs);
}

#if !defined(Py_LIMITED_API) && !defined(PYPY_VERSION) && !defined(GRAALVM_PYTHON)
// CPython supplies the original operand order even for reflected operations.
template <typename Op>
static PyObject* float_binary_slot(
    PyObject* lhs, PyObject* rhs, const char* forward, const char* reflected
) noexcept
{
    try {
        const auto cls = nb::type<APyFloat>();
        auto* type = reinterpret_cast<PyTypeObject*>(cls.ptr());
        const bool left = Py_TYPE(lhs) == type;
        const bool right = Py_TYPE(rhs) == type;
        if (left && right && nb::inst_ready(lhs) && nb::inst_ready(rhs)) {
            const auto& x = *nb::inst_ptr<APyFloat>(lhs);
            const auto& y = *nb::inst_ptr<APyFloat>(rhs);
            return nb::cast(Op()(x, y)).release().ptr();
        }

        PyObject* self = left ? lhs : rhs;
        PyObject* other = left ? rhs : lhs;
        if ((left || right) && nb::inst_ready(self)) {
            const auto& x = *nb::inst_ptr<APyFloat>(self);
            if (PyLong_CheckExact(other)) {
                const auto y = nb::borrow<nb::int_>(other);
                return nb::cast(left ? L_OP<Op>(x, y) : R_OP<Op>(x, y)).release().ptr();
            }
            if (PyFloat_CheckExact(other)) {
                const double y = PyFloat_AS_DOUBLE(other);
                return nb::cast(left ? L_OP<Op>(x, y) : R_OP<Op>(x, y)).release().ptr();
            }
        }

        // Keep nanobind's overload resolution and NotImplemented behavior for
        // other types. PyNumber_* would recurse back into this slot.
        // A subclass on the left may already have returned NotImplemented.
        // In that case CPython is asking the exact right operand to reflect.
        if (left || (!right && PyObject_TypeCheck(lhs, type))) {
            return PyObject_CallMethod(cls.ptr(), forward, "OO", lhs, rhs);
        }
        return PyObject_CallMethod(cls.ptr(), reflected, "OO", rhs, lhs);
    } catch (nb::python_error& error) {
        error.restore();
    } catch (const std::bad_alloc&) {
        return PyErr_NoMemory();
    } catch (const std::overflow_error& error) {
        PyErr_SetString(PyExc_OverflowError, error.what());
    } catch (const std::domain_error& error) {
        PyErr_SetString(PyExc_ValueError, error.what());
    } catch (const std::exception& error) {
        PyErr_SetString(PyExc_RuntimeError, error.what());
    } catch (...) {
        PyErr_SetString(PyExc_RuntimeError, "Unknown APyFloat arithmetic error");
    }
    return nullptr;
}
#endif

void bind_float(nb::module_& m)
{
    m.def(
        "_fused_dot",
        [](const APyFloatArray& a,
           const APyFloatArray& b,
           const APyFloat& c,
           const APyFloat& dst) {
            if (a.ndim() != 1 || b.ndim() != 1 || a._nitems != b._nitems) {
                throw nb::value_error("Expected two vectors of equal length");
            }
            const auto spec = dst.spec();
            const auto result = floating_point_fused_dot(
                a._data.data(),
                a.spec(),
                b._data.data(),
                b.spec(),
                a._nitems,
                c.get_data(),
                c.spec(),
                spec,
                get_float_quantization_mode()
            );
            return APyFloat(
                result, spec.exp_bits, spec.man_bits, spec.bias, spec.subnormals
            );
        }
    );

    m.def(
        "_fma",
        [](
            const APyFloat& a, const APyFloat& b, const APyFloat& c, const APyFloat& dst
        ) {
            const auto spec = dst.spec();
            const auto result = floating_point_fma(
                a.get_data(),
                a.spec(),
                b.get_data(),
                b.spec(),
                c.get_data(),
                c.spec(),
                spec,
                get_float_quantization_mode()
            );
            return APyFloat(
                result, spec.exp_bits, spec.man_bits, spec.bias, spec.subnormals
            );
        }
    );

    auto cls = bind_scalar_class<APyFloat>(m, "APyFloat");
    cls
        /*
         * Constructor
         */
        .def(
            "__init__",
            [](APyFloat* self,
               int sign,
               exp_t exp,
               man_t man,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                APyFloat::create_in_place(
                    self, sign, exp, man, *exp_bits, *man_bits, bias, allow_subnormals
                );
            },
            nb::arg("sign"),
            nb::arg("exp"),
            nb::arg("man"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Create an :class:`APyFloat` object.

            Parameters
            ----------
            sign : :class:`bool` or int
                The sign of the float. False/0 means positive. True/non-zero means
                negative.
            exp : :class:`int`
                Exponent of the float as stored, i.e., actual value + bias.
            man : :class:`int`
                Mantissa of the float as stored, i.e., without a hidden one.
            exp_bits : :class:`int`
                Number of exponent bits.
            man_bits : :class:`int`
                Number of mantissa bits.
            bias : :class:`int`, optional
                Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
            subnormals : :class:`bool`, optional
                If false, flush subnormal values to signed zero. Defaults to true.

                .. versionadded:: 0.6

            spec : floating-point scalar or array, optional
                Copy the format, including subnormal support, from a real or complex value.

                .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFloat`
            )pbdoc"
        )

        /*
         * Copy
         */
        .def("copy", &APyFloat::python_copy, R"pbdoc(
            Create a copy of the object.

            .. versionadded:: 0.3
            )pbdoc")
        .def("__copy__", &APyFloat::python_copy)
        .def("__deepcopy__", &APyFloat::python_deepcopy, nb::arg("memo"))

        /*
         * Pickling support
         */
        .def("__getstate__", &APyFloat::python_pickle)
        .def("__setstate__", &APyFloat::python_unpickle)

        /*
         * Arithmetic operations
         */
        .def(nb::self == nb::self)
        .def(nb::self != nb::self)
        .def(nb::self < nb::self)
        .def(nb::self > nb::self)
        .def(nb::self <= nb::self)
        .def(nb::self >= nb::self)

        .def(nb::self + nb::self, NB_NARG())
        .def(nb::self - nb::self, NB_NARG())
        .def(nb::self * nb::self, NB_NARG())
        .def(nb::self / nb::self, NB_NARG())
        .def(-nb::self)
        .def(+nb::self)

        .def("__abs__", &APyFloat::abs)
        .def("__pow__", &APyFloat::pow)
        .def("__pow__", &APyFloat::pown)

        .def(nb::self & nb::self)
        .def(nb::self | nb::self)
        .def(nb::self ^ nb::self)
        .def("__invert__", UN_OP<std::bit_not<>, APyFloat>)

        /*
         * Arithmetic operations with integers
         */
        .def("__eq__", compare_integer<std::equal_to<>>, NB_OP())
        .def("__ne__", compare_integer<std::not_equal_to<>>, NB_OP())
        .def("__lt__", compare_integer<std::less<>>, NB_OP())
        .def("__le__", compare_integer<std::less_equal<>>, NB_OP())
        .def("__gt__", compare_integer<std::greater<>>, NB_OP())
        .def("__ge__", compare_integer<std::greater_equal<>>, NB_OP())
        .def("__add__", L_OP<STD_ADD<>, nb::int_>, NB_OP())
        .def("__radd__", R_OP<STD_ADD<>, nb::int_>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, nb::int_>, NB_OP())
        .def("__rsub__", R_OP<STD_SUB<>, nb::int_>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, nb::int_>, NB_OP())
        .def("__rmul__", R_OP<STD_MUL<>, nb::int_>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, nb::int_>, NB_OP())
        .def("__rtruediv__", R_OP<STD_DIV<>, nb::int_>, NB_OP())

        /*
         * Arithmetic with floats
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
         * Arithmetic with Python complex
         */
        .def("__add__", complex_op<STD_ADD<>>, NB_OP())
        .def("__radd__", complex_op<STD_ADD<>, true>, NB_OP())
        .def("__sub__", complex_op<STD_SUB<>>, NB_OP())
        .def("__rsub__", complex_op<STD_SUB<>, true>, NB_OP())
        .def("__mul__", complex_op<STD_MUL<>>, NB_OP())
        .def("__rmul__", complex_op<STD_MUL<>, true>, NB_OP())
        .def("__truediv__", complex_op<STD_DIV<>>, NB_OP())
        .def("__rtruediv__", complex_op<STD_DIV<>, true>, NB_OP())

        /*
         * Arithmetic operations with APyFixed
         */
        .def("__eq__", BIN_OP<std::equal_to<>, APyFloat, APyFixed>)
        .def("__ne__", BIN_OP<std::not_equal_to<>, APyFloat, APyFixed>)
        .def("__le__", BIN_OP<std::less_equal<>, APyFloat, APyFixed>)
        .def("__lt__", BIN_OP<std::less<>, APyFloat, APyFixed>)
        .def("__ge__", BIN_OP<std::greater_equal<>, APyFloat, APyFixed>)
        .def("__gt__", BIN_OP<std::greater<>, APyFloat, APyFixed>)

        /*
         * Conversion methods
         */
        .def_static(
            "from_float",
            [](const nb::object& value,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                return APyFloat::from_number(
                    value, *exp_bits, *man_bits, bias, allow_subnormals
                );
            },
            nb::arg("value"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Create an :class:`APyFloat` object from an :class:`int`, :class:`float`,
            :class:`APyFixed`, or :class:`APyFloat`.

            .. attention::
                It is in all cases better to use :func:`~apytypes.APyFloat.cast` to
                create an :class:`APyFloat` from another :class:`APyFloat`.

            The quantization mode used is :class:`QuantizationMode.TIES_EVEN`.

            Parameters
            ----------
            value : :class:`int`, :class:`float`
                Floating-point value to initialize from.
            exp_bits : :class:`int`
                Number of exponent bits.
            man_bits : :class:`int`
                Number of mantissa bits.
            bias : :class:`int`, optional
                Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
            subnormals : :class:`bool`, optional
                If false, flush subnormal values to signed zero. Defaults to true.

                .. versionadded:: 0.6

            spec : floating-point scalar or array, optional
                Copy the format, including subnormal support, from a real or complex value.

                .. versionadded:: 0.6

            Examples
            --------

            >>> import apytypes as apy

            `a`, initialized from floating-point values.

            >>> a = apy.APyFloat.from_float(1.35, exp_bits=10, man_bits=15)

            Returns
            -------
            :class:`APyFloat`

            See Also
            --------
            from_bits
            )pbdoc"
        )
        .def_static(
            "from_number",
            [](const nb::object& value,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                return APyFloat::from_number(
                    value, *exp_bits, *man_bits, bias, allow_subnormals
                );
            },
            nb::arg("value"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Alias for :func:`~apytypes.APyFloat.from_float`.

            `spec` accepts any real or complex floating-point scalar or array and copies
            its format fields.

            .. versionadded:: 0.6
                Set ``subnormals=False`` to flush subnormal values to signed zero.
            )pbdoc"
        )
        .def(
            "__int__",
            &APyFloat::to_integer,
            R"pbdoc(
            Convert to a Python integer, truncating toward zero.

            .. versionadded:: 0.6
            )pbdoc"
        )
        .def(
            "__trunc__",
            &APyFloat::to_integer,
            R"pbdoc(
            Convert to a Python integer, truncating toward zero.

            .. versionadded:: 0.6
            )pbdoc"
        )
        .def(
            "__bool__",
            [](const APyFloat& self) { return !self.is_zero(); },
            "Return whether the value is nonzero.\n\n.. versionadded:: 0.6"
        )
        .def("__float__", &APyFloat::operator double)
        .def_static(
            "from_bits",
            [](nb::int_ bits,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                return APyFloat::from_bits(
                    bits, *exp_bits, *man_bits, bias, allow_subnormals
                );
            },
            nb::arg("bits"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Create an :class:`APyFloat` object from a bit-representation.

            Parameters
            ----------
            bits : :class:`int`
                The bit-representation for the float.
            exp_bits : :class:`int`
                Number of exponent bits.
            man_bits : :class:`int`
                Number of mantissa bits.
            bias : :class:`int`, optional
                Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
            subnormals : :class:`bool`, optional
                If false, flush subnormal values to signed zero. Defaults to true.

                .. versionadded:: 0.6

            spec : floating-point scalar or array, optional
                Copy the format, including subnormal support, from a real or complex value.

                .. versionadded:: 0.6

            Examples
            --------

            >>> import apytypes as apy

            `a`, initialized to -1.5 from a bit pattern.

            >>> a = apy.APyFloat.from_bits(0b1_01111_10, exp_bits=5, man_bits=2)

            Returns
            -------
            :class:`APyFloat`

            See Also
            --------
            to_bits
            from_float
            )pbdoc"
        )
        .def("to_bits", &APyFloat::to_bits, R"pbdoc(
            Get the bit-representation of an :class:`APyFloat`.

            Examples
            --------

            >>> import apytypes as apy

            `a`, initialized to -1.5 from a bit pattern.

            >>> a = apy.APyFloat.from_bits(0b1_01111_10, exp_bits=5, man_bits=2)
            >>> a
            APyFloat(sign=1, exp=15, man=2, exp_bits=5, man_bits=2)
            >>> a.to_bits() == 0b1_01111_10
            True

            Returns
            -------
            :class:`int`

            See Also
            --------
            from_bits
            )pbdoc")
        .def(
            "__getitem__",
            &APyFloat::get_bit_value,
            nb::arg("index"),
            R"pbdoc(
            Get a single raw bit from the floating-point bit pattern.

            .. versionadded:: 0.6

            Index ``0`` corresponds to the least-significant exponent bit. Negative
            indices correspond to mantissa bits, where index ``-1`` is the
            most-significant mantissa bit. The sign bit is at index ``exp_bits``.

            Parameters
            ----------
            index : :class:`int`
                Bit index in the floating-point storage domain.

            Returns
            -------
            :class:`int`
                Either ``0`` or ``1``.
            )pbdoc"
        )
        .def(
            "__getitem__",
            &APyFloat::get_hdl_bit_range,
            nb::arg("index"),
            R"pbdoc(
            Get an inclusive HDL-style bit range from the floating-point bit pattern.

            .. versionadded:: 0.6

            The slice syntax is interpreted as ``msb:lsb`` (inclusive), unlike
            regular Python slicing. Open-ended bounds are allowed:

            - ``x[3:]`` returns bits from index ``3`` down to the least-significant bit.
            - ``x[:3]`` returns bits from the sign bit down to and including index ``3``.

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
        .def("to_fraction", &APyFloat::to_fraction, R"pbdoc(
            Get the exact rational value of the :class:`APyFloat`.

            .. versionadded:: 0.5

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.fp(0.125, exp_bits=6, man_bits=15)
            >>> a.to_fraction()
            Fraction(1, 8)

            Returns
            -------
            :class:`Fraction`
                A fraction representing the exact value of the floating-point number.
            )pbdoc")
        .def("as_integer_ratio", &APyFloat::as_integer_ratio, R"pbdoc(
            Get (numerator, denominator)-tuple for the exact rational value of the :class:`APyFloat`.

            .. versionadded:: 0.5

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.fp(0.125, exp_bits=6, man_bits=15)
            >>> a.as_integer_ratio()
            (1, 8)

            Returns
            -------
            :class:`tuple`
                A tuple representing the exact value of the floating-point number as (numerator, denominator).
            )pbdoc")
        .def("__str__", &APyFloat::str)
        .def("__repr__", &APyFloat::repr)
        .def("_repr_latex_", &APyFloat::latex)
        .def(
            "cast",
            [](const APyFloat& self,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               std::optional<QuantizationMode> quantization,
               const nb::object& spec,
               std::optional<bool> subnormals) {
                apply_float_spec(spec, exp_bits, man_bits, bias, subnormals);
                return self.cast(exp_bits, man_bits, bias, quantization, subnormals);
            },
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = nb::none(),
            nb::arg("quantization") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Change format of the floating-point number.

            This is the primary method for performing quantization when dealing with
            APyTypes floating-point numbers.

            Parameters
            ----------
            exp_bits : :class:`int`, optional
                Number of exponent bits in the result.
            man_bits : :class:`int`, optional
                Number of mantissa bits in the result.
            bias : :class:`int`, optional
                Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
            quantization : :class:`QuantizationMode`, optional.
                Quantization mode to use in this cast. If None, use the global
                quantization mode.
            subnormals : :class:`bool`, optional
                Preserve the current setting if omitted.

                .. versionadded:: 0.6

            spec : floating-point scalar or array, optional
                Copy the format, including subnormal support, from a real or complex value.

                .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFloat`

            )pbdoc"
        )

        /*
         * Non-computational properties
         */
        .def_prop_ro("is_zero", &APyFloat::is_zero, R"pbdoc(
            True if and only if value is zero.

            Returns
            -------
            :class:`bool`
            )pbdoc")
        .def_prop_ro("is_normal", &APyFloat::is_normal, R"pbdoc(
            True if and only if value is normal (not zero, subnormal, infinite, or NaN).

            Returns
            -------
            :class:`bool`
            )pbdoc")
        .def_prop_ro("is_subnormal", &APyFloat::is_subnormal, R"pbdoc(
            True if and only if value is subnormal.

            Returns
            -------
            :class:`bool`
            )pbdoc")
        .def_prop_ro("is_finite", &APyFloat::is_finite, R"pbdoc(
            True if and only if value is zero, subnormal, or normal.

            Returns
            -------
            :class:`bool`
            )pbdoc")
        .def_prop_ro("is_nan", &APyFloat::is_nan, R"pbdoc(
            True if and only if value is NaN.

            Returns
            -------
            :class:`bool`
            )pbdoc")
        .def_prop_ro("is_inf", &APyFloat::is_inf, R"pbdoc(
            True if and only if value is infinite.

            Returns
            -------
            :class:`bool`
            )pbdoc")
        .def(
            "is_identical",
            &APyFloat::is_identical,
            nb::arg("other"),
            nb::arg("ignore_zero_sign") = false,
            R"pbdoc(
            Test if two :py:class:`APyFloat` objects are identical.

            Two :py:class:`APyFloat` objects are considered identical if, and only if,
            they have the same sign, exponent, mantissa, and format.

            Parameters
            ----------
            other : :class:`APyFloat`
                The floating-point object to test identicality against.

            ignore_zero_sign : :class:`bool`, default: :code:`False`
                If :code:`True`, plus and minus zero are considered identical. If
                :code:`False`, plus and minus zero are considered non-identical.

            Returns
            -------
            :class:`bool`
            )pbdoc"
        )

        /*
         * Properties
         */
        .def_prop_ro("sign", &APyFloat::get_sign, R"pbdoc(
            Sign bit.

            See Also
            --------
            true_sign

            Returns
            -------
            :class:`bool`
            )pbdoc")
        .def_prop_ro(
            "true_sign",
            [](const APyFloat& rhs) { return rhs.get_sign() ? -1 : 1; },
            R"pbdoc(
            Sign value.

            See Also
            --------
            sign

            Returns
            -------
            :class:`int`
            )pbdoc"
        )
        .def_prop_ro("man", &APyFloat::get_man, R"pbdoc(
            Mantissa bits.

            These are without a possible hidden one.

            See Also
            --------
            true_man

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro("true_man", &APyFloat::true_man, R"pbdoc(
            Mantissa value.

            These are with a possible hidden one.

            See Also
            --------
            man

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro("exp", &APyFloat::get_exp, R"pbdoc(
            Exponent bits with bias.

            See Also
            --------
            true_exp

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro("true_exp", &APyFloat::true_exp, R"pbdoc(
            Exponent value.

            The bias value is subtracted and exponent adjusted in case of
            a subnormal number.

            See Also
            --------
            exp

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro(
            "subnormals",
            &APyFloat::get_subnormals,
            "Whether the format supports subnormal numbers."
        )
        .def_prop_ro("bias", &APyFloat::get_bias, R"pbdoc(
            Exponent bias.

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro("man_bits", &APyFloat::get_man_bits, R"pbdoc(
            Number of mantissa bits.

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro("exp_bits", &APyFloat::get_exp_bits, R"pbdoc(
            Number of exponent bits.

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro("bits", &APyFloat::get_bits, R"pbdoc(
            Total number of bits.

            Returns
            -------
            :class:`int`
            )pbdoc")

        /*
         * Get real and imaginary part
         */
        .def_prop_ro("real", &APyFloat::python_copy, R"pbdoc(
            Real part.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`APyFloat`
            )pbdoc")
        .def_prop_ro("imag", &APyFloat::get_zero, R"pbdoc(
            Imaginary part.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`APyFloat`
            )pbdoc")

        /*
         * Convenience methods
         */
        .def(
            "cast_to_double",
            &APyFloat::cast_to_double,
            nb::arg("quantization") = nb::none(),
            R"pbdoc(
            Cast to IEEE 754 binary64 (double-precision) format.

            Convenience method corresponding to

            .. code-block:: python

               f.cast(exp_bits=11, man_bits=52)

            Parameters
            ----------
            quantization : :class:`QuantizationMode`, optional
                Quantization mode to use. If not provided, the global mode,
                see :func:`get_float_quantization_mode`, is used.
        )pbdoc"
        )
        .def(
            "cast_to_single",
            &APyFloat::cast_to_single,
            nb::arg("quantization") = nb::none(),
            R"pbdoc(
            Cast to IEEE 754 binary32 (single-precision) format.

            Convenience method corresponding to

            .. code-block:: python

               f.cast(exp_bits=8, man_bits=23)

            Parameters
            ----------
            quantization : :class:`QuantizationMode`, optional
                Quantization mode to use. If not provided, the global mode,
                see :func:`get_float_quantization_mode`, is used.
            )pbdoc"
        )
        .def(
            "cast_to_half",
            &APyFloat::cast_to_half,
            nb::arg("quantization") = nb::none(),
            R"pbdoc(
            Cast to IEEE 754 binary16 (half-precision) format.

            Convenience method corresponding to

            .. code-block:: python

               f.cast(exp_bits=5, man_bits=10)

            Parameters
            ----------
            quantization : :class:`QuantizationMode`, optional
                Quantization mode to use. If not provided, the global mode,
                see :func:`get_float_quantization_mode`, is used.
            )pbdoc"
        )
        .def(
            "cast_to_bfloat16",
            &APyFloat::cast_to_bfloat16,
            nb::arg("quantization") = nb::none(),
            R"pbdoc(
            Cast to bfloat16 format.

            Convenience method corresponding to

            .. code-block:: python

               f.cast(exp_bits=8, man_bits=7)

            Parameters
            ----------
            quantization : :class:`QuantizationMode`, optional
                Quantization mode to use. If not provided, the global mode,
                see :func:`get_float_quantization_mode`, is used.
            )pbdoc"
        )
        .def("next_up", &APyFloat::next_up, R"pbdoc(
            Get the next larger number.

            That means the smallest floating-point number in the same format
            that compares greater.

            See Also
            --------
            next_down

            Returns
            -------
            :class:`APyFloat`

            )pbdoc")
        .def("next_down", &APyFloat::next_down, R"pbdoc(
            Get the next smaller number.

            That means the largest floating-point number in the same format that
            compares less.

            See Also
            --------
            next_up

            Returns
            -------
            :class:`APyFloat`

            )pbdoc")
        .def_static(
            "zero",
            &APyFloat::zero,
            nb::arg("exp_bits"),
            nb::arg("man_bits"),
            nb::arg("bias") = nb::none(),
            nb::kw_only(),
            nb::arg("subnormals") = true,
            R"pbdoc(
            Create an :class:`APyFloat` object that is initialized to positive zero.

            .. versionadded:: 0.4

            Parameters
            ----------
            exp_bits : :class:`int`
                Number of exponent bits.
            man_bits : :class:`int`
                Number of mantissa bits.
            bias : :class:`int`, optional
                Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
            subnormals : :class:`bool`, optional
                Whether the format supports subnormal numbers. Defaults to true.

                .. versionadded:: 0.6

            Examples
            --------

            >>> import apytypes as apy

            `a`, initialized to positive zero.

            >>> a = apy.APyFloat.zero(exp_bits=10, man_bits=15)

            Returns
            -------
            :class:`APyFloat`

            See Also
            --------
            inf
            nan

            )pbdoc"
        )
        .def_static(
            "inf",
            &APyFloat::inf,
            nb::arg("exp_bits"),
            nb::arg("man_bits"),
            nb::arg("bias") = nb::none(),
            nb::kw_only(),
            nb::arg("subnormals") = true,
            R"pbdoc(
            Create an :class:`APyFloat` object that is initialized to positive infinity.

            .. versionadded:: 0.3.1

            Parameters
            ----------
            exp_bits : :class:`int`
                Number of exponent bits.
            man_bits : :class:`int`
                Number of mantissa bits.
            bias : :class:`int`, optional
                Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
            subnormals : :class:`bool`, optional
                Whether the format supports subnormal numbers. Defaults to true.

                .. versionadded:: 0.6

            Examples
            --------

            >>> import apytypes as apy

            `a`, initialized to positive infinity.

            >>> a = apy.APyFloat.inf(exp_bits=10, man_bits=15)

            Returns
            -------
            :class:`APyFloat`

            See Also
            --------
            zero
            nan

            )pbdoc"
        )
        .def_static(
            "nan",
            &APyFloat::nan,
            nb::arg("exp_bits"),
            nb::arg("man_bits"),
            nb::arg("bias") = nb::none(),
            nb::kw_only(),
            nb::arg("subnormals") = true,
            R"pbdoc(
            Create an :class:`APyFloat` object that is initialized to NaN.

            .. versionadded:: 0.3.1

            Parameters
            ----------
            exp_bits : :class:`int`
                Number of exponent bits.
            man_bits : :class:`int`
                Number of mantissa bits.
            bias : :class:`int`, optional
                Exponent bias. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
            subnormals : :class:`bool`, optional
                Whether the format supports subnormal numbers. Defaults to true.

                .. versionadded:: 0.6

            Examples
            --------

            >>> import apytypes as apy

            `a`, initialized to NaN.

            >>> a = apy.APyFloat.nan(exp_bits=10, man_bits=15)

            Returns
            -------
            :class:`APyFloat`

            See Also
            --------
            zero
            inf

            )pbdoc"
        );

    bind_ndarray_arithmetic<APyFloatArray, APyCFloatArray>(cls);

#if !defined(Py_LIMITED_API) && !defined(PYPY_VERSION) && !defined(GRAALVM_PYTHON)
    // Defining dunders installs CPython's generic slots. Replace them only after
    // registering all overloads, leaving the methods themselves callable.
    auto* type = reinterpret_cast<PyTypeObject*>(cls.ptr());
    auto* number = type->tp_as_number;
    number->nb_add = [](PyObject* x, PyObject* y) {
        return float_binary_slot<STD_ADD<>>(x, y, "__add__", "__radd__");
    };
    number->nb_subtract = [](PyObject* x, PyObject* y) {
        return float_binary_slot<STD_SUB<>>(x, y, "__sub__", "__rsub__");
    };
    number->nb_multiply = [](PyObject* x, PyObject* y) {
        return float_binary_slot<STD_MUL<>>(x, y, "__mul__", "__rmul__");
    };
    number->nb_true_divide = [](PyObject* x, PyObject* y) {
        return float_binary_slot<STD_DIV<>>(x, y, "__truediv__", "__rtruediv__");
    };
    PyType_Modified(type);
#endif
}
