#include "apycfloatarray.h"
#include "apyfloat_util.h"
#include "apyfloatarray.h"
#include "apyfloatarray_iterator.h"
#include "float_sequence.h"
#include "nanobind_util.h"

#include <nanobind/make_iterator.h>
#include <nanobind/nanobind.h>
#include <nanobind/operators.h>
#include <nanobind/stl/complex.h>
#include <nanobind/stl/optional.h>

namespace nb = nanobind;

/*
 * Binding function of a custom R-operator (e.g., `__rmul__`) with non APyFloatArray
 * type
 */
template <auto FUNC, typename L_TYPE>
static auto R_OP(const APyFloatArray& rhs, const L_TYPE& lhs) -> APyFloatArray
{
    [[maybe_unused]] int exp_bits = rhs.get_exp_bits();
    [[maybe_unused]] int man_bits = rhs.get_man_bits();
    [[maybe_unused]] exp_t bias = rhs.get_bias();
    [[maybe_unused]] const bool subnormals = rhs.get_subnormals();
    if constexpr (std::is_floating_point_v<L_TYPE>) {
        return (rhs.*FUNC)(
            APyFloat::from_double(lhs, exp_bits, man_bits, bias, subnormals)
        );
    } else if constexpr (std::is_same_v<remove_cvref_t<L_TYPE>, APyFloat>) {
        return (rhs.*FUNC)(lhs);
    } else {
        return (rhs.*FUNC)(
            APyFloat::from_integer(lhs, exp_bits, man_bits, bias, subnormals)
        );
    }
}

// Arithmetic converts a Python operand to the array format. Comparisons
// must instead preserve its ordering against every element.
template <typename OP, typename R_TYPE>
static auto compare_number(const APyFloatArray& lhs, const R_TYPE& rhs)
    -> decltype(OP()(lhs, lhs))
{
    if constexpr (std::is_same_v<R_TYPE, nb::int_>) {
        return OP()(lhs, APyFloat::comparison_integer(rhs));
    } else {
        return OP()(lhs, APyFloat::from_double(rhs, 11, 52));
    }
}

template <typename OP, typename R_TYPE>
static auto L_OP(const APyFloatArray& lhs, const R_TYPE& rhs)
    -> decltype(OP()(lhs, lhs))
{
    [[maybe_unused]] int exp_bits = lhs.get_exp_bits();
    [[maybe_unused]] int man_bits = lhs.get_man_bits();
    [[maybe_unused]] exp_t bias = lhs.get_bias();
    [[maybe_unused]] const bool subnormals = lhs.get_subnormals();
    if constexpr (std::is_floating_point_v<R_TYPE>) {
        return OP()(
            lhs, APyFloat::from_double(rhs, exp_bits, man_bits, bias, subnormals)
        );
    } else if constexpr (std::is_same_v<remove_cvref_t<R_TYPE>, APyFloat>) {
        return OP()(lhs, rhs);
    } else {
        return OP()(
            lhs, APyFloat::from_integer(rhs, exp_bits, man_bits, bias, subnormals)
        );
    }
}

template <typename Scalar>
static void bind_complex_scalar_ops(nb::class_<APyFloatArray>& cls)
{
    using Op = APyCFloatArray (APyCFloatArray::*)(const APyCFloat&) const;
    auto bind = [&](const char* name, Op op) {
        cls.def(
            name,
            [op](const APyFloatArray& self, const Scalar& other) {
                if constexpr (std::is_same_v<Scalar, APyCFloat>) {
                    return (APyCFloatArray(self).*op)(other);
                } else {
                    const auto [exp_bits, man_bits, bias, subnormals] = self.spec();
                    const auto z = APyCFloat::from_complex(
                        other, exp_bits, man_bits, bias, subnormals
                    );
                    return (APyCFloatArray(self).*op)(z);
                }
            },
            NB_OP()
        );
    };
    bind("__add__", &APyCFloatArray::operator+);
    bind("__radd__", &APyCFloatArray::operator+);
    bind("__sub__", &APyCFloatArray::operator-);
    bind("__rsub__", &APyCFloatArray::rsub);
    bind("__mul__", &APyCFloatArray::operator*);
    bind("__rmul__", &APyCFloatArray::operator*);
    bind("__truediv__", &APyCFloatArray::operator/);
    bind("__rtruediv__", &APyCFloatArray::rdiv);
}

// Create a "cheat" comparison-function signature that is used *only* in the created
// stub files. The cheat signature tells nanobind that a comparison function returns a
// numpy array of booleans, even though the comparison function may return another
// third-party array-library array of booleans. This hack is needed until the stub
// generation is more developed upstream, or until the static type-checkers can do a
// better job of the currently generated signatures.
#define CMP(FUNC_NAME, RHS_TYPE)                                                       \
    nb::is_operator(), nb::arg().noconvert(),                                          \
        nb::sig(                                                                       \
            "def " FUNC_NAME "(self, arg: " RHS_TYPE ", /) -> NDArray[numpy.bool]"     \
        )

void bind_float_array(nb::module_& m)
{
    nb::class_<APyFloatArray> cls(m, "APyFloatArray");
    cls

        /*
         * Constructor: construct from a list of Python integers
         */
        .def(
            "__init__",
            [](APyFloatArray* self,
               const nb::typed<nb::iterable, nb::any>& signs,
               const nb::typed<nb::iterable, nb::any>& exps,
               const nb::typed<nb::iterable, nb::any>& mans,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                APyFloatArray::create_in_place(
                    self,
                    signs,
                    exps,
                    mans,
                    *exp_bits,
                    *man_bits,
                    bias,
                    allow_subnormals
                );
            },
            nb::arg("signs"),
            nb::arg("exps"),
            nb::arg("mans"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Create an :class:`APyFloatArray` object.

            Parameters
            ----------
            signs : :class:`~collections.abc.Iterable` of :class:`bool` or :class:`int`
                The sign of the float. False/0 means positive. True/non-zero means
                negative.
            exps : :class:`~collections.abc.Iterable` of :class:`int`
                Exponents of the floats as stored, i.e., actual value + bias.
            mans : :class:`~collections.abc.Iterable` of :class:`int`
                Mantissas of the floats as stored, i.e., without a hidden one.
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
            :class:`APyFloatArray`
            )pbdoc"
        )

        /*
         * Copy
         */
        .def(
            "copy",
            &APyFloatArray::python_copy,
            R"pbdoc(
            Create a copy of the object.

            .. versionadded:: 0.3
            )pbdoc"
        )
        .def("__copy__", &APyFloatArray::python_copy)
        .def("__deepcopy__", &APyFloatArray::python_deepcopy, nb::arg("memo"))

        /*
         * Pickling support
         */
        .def("__getstate__", &APyFloatArray::python_pickle)
        .def("__setstate__", &APyFloatArray::python_unpickle)

        /*
         * Arithmetic operations
         */
        .def(nb::self + nb::self, NB_NARG())
        .def(nb::self - nb::self, NB_NARG())
        .def(nb::self * nb::self, NB_NARG())
        .def(nb::self / nb::self, NB_NARG())
        .def(-nb::self)
        .def(+nb::self)

        .def(nb::self == nb::self, CMP("__eq__", "APyFloatArray"))
        .def(nb::self != nb::self, CMP("__ne__", "APyFloatArray"))
        .def(nb::self < nb::self, CMP("__lt__", "APyFloatArray"))
        .def(nb::self > nb::self, CMP("__gt__", "APyFloatArray"))
        .def(nb::self <= nb::self, CMP("__le__", "APyFloatArray"))
        .def(nb::self >= nb::self, CMP("__ge__", "APyFloatArray"))
        .def("__abs__", &APyFloatArray::abs)
        .def("next_up", &APyFloatArray::next_up, R"pbdoc(
            Return the next larger representable value for each element.

            .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc")
        .def("next_down", &APyFloatArray::next_down, R"pbdoc(
            Return the next smaller representable value for each element.

            .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc")

        /*
         * Arithmetic operators with integers
         */
        .def("__add__", L_OP<STD_ADD<>, nb::int_>, NB_OP())
        .def("__radd__", L_OP<STD_ADD<>, nb::int_>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, nb::int_>, NB_OP())
        .def("__rsub__", R_OP<&APyFloatArray::rsub, nb::int_>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, nb::int_>, NB_OP())
        .def("__rmul__", L_OP<STD_MUL<>, nb::int_>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, nb::int_>, NB_OP())
        .def("__rtruediv__", R_OP<&APyFloatArray::rdiv, nb::int_>, NB_OP())

        .def("__eq__", compare_number<std::equal_to<>, nb::int_>, CMP("__eq__", "int"))
        .def(
            "__ne__",
            compare_number<std::not_equal_to<>, nb::int_>,
            CMP("__ne__", "int")
        )
        .def("__lt__", compare_number<std::less<>, nb::int_>, CMP("__lt__", "int"))
        .def(
            "__le__", compare_number<std::less_equal<>, nb::int_>, CMP("__le__", "int")
        )
        .def("__gt__", compare_number<std::greater<>, nb::int_>, CMP("__gt__", "int"))
        .def(
            "__ge__",
            compare_number<std::greater_equal<>, nb::int_>,
            CMP("__ge__", "int")
        )

        /*
         * Arithmetic operators with floats
         */
        .def("__add__", L_OP<STD_ADD<>, double>, NB_OP())
        .def("__radd__", L_OP<STD_ADD<>, double>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, double>, NB_OP())
        .def("__rsub__", R_OP<&APyFloatArray::rsub, double>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, double>, NB_OP())
        .def("__rmul__", L_OP<STD_MUL<>, double>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, double>, NB_OP())
        .def("__rtruediv__", R_OP<&APyFloatArray::rdiv, double>, NB_OP())

        .def("__eq__", compare_number<std::equal_to<>, double>, CMP("__eq__", "float"))
        .def(
            "__ne__",
            compare_number<std::not_equal_to<>, double>,
            CMP("__ne__", "float")
        )
        .def("__lt__", compare_number<std::less<>, double>, CMP("__lt__", "float"))
        .def(
            "__le__", compare_number<std::less_equal<>, double>, CMP("__le__", "float")
        )
        .def("__gt__", compare_number<std::greater<>, double>, CMP("__gt__", "float"))
        .def(
            "__ge__",
            compare_number<std::greater_equal<>, double>,
            CMP("__ge__", "float")
        )

        /*
         * Arithmetic operators with APyFloat
         */
        .def("__add__", L_OP<STD_ADD<>, APyFloat>, NB_OP())
        .def("__radd__", L_OP<STD_ADD<>, APyFloat>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, APyFloat>, NB_OP())
        .def("__rsub__", R_OP<&APyFloatArray::rsub, APyFloat>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, APyFloat>, NB_OP())
        .def("__rmul__", L_OP<STD_MUL<>, APyFloat>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, APyFloat>, NB_OP())
        .def("__rtruediv__", R_OP<&APyFloatArray::rdiv, APyFloat>, NB_OP())

        .def("__eq__", L_OP<std::equal_to<>, APyFloat>, CMP("__eq__", "APyFloat"))
        .def("__ne__", L_OP<std::not_equal_to<>, APyFloat>, CMP("__ne__", "APyFloat"))
        .def("__lt__", L_OP<std::less<>, APyFloat>, CMP("__lt__", "APyFloat"))
        .def("__le__", L_OP<std::less_equal<>, APyFloat>, CMP("__le__", "APyFloat"))
        .def("__gt__", L_OP<std::greater<>, APyFloat>, CMP("__gt__", "APyFloat"))
        .def("__ge__", L_OP<std::greater_equal<>, APyFloat>, CMP("__ge__", "APyFloat"));

    bind_complex_scalar_ops<APyCFloat>(cls);
    bind_complex_scalar_ops<std::complex<double>>(cls);

    cls
        /*
         * Logic operations
         */
        .def(~nb::self)

        /*
         * Properties
         */
        .def_prop_ro("exp_bits", &APyFloatArray::get_exp_bits, R"pbdoc(
            Number of exponent bits.

            Returns
            -------
            :class:`int`
            )pbdoc")

        .def_prop_ro("man_bits", &APyFloatArray::get_man_bits, R"pbdoc(
            Number of mantissa bits.

            Returns
            -------
            :class:`int`
            )pbdoc")

        .def_prop_ro("bits", &APyFloatArray::get_bits, R"pbdoc(
            Total number of bits.

            Returns
            -------
            :class:`int`
            )pbdoc")

        .def_prop_ro(
            "subnormals",
            &APyFloatArray::get_subnormals,
            "Whether the format supports subnormal numbers."
        )
        .def_prop_ro("bias", &APyFloatArray::get_bias, R"pbdoc(
            Exponent bias.

            Returns
            -------
            :class:`int`
            )pbdoc")

        .def_prop_ro("shape", &APyFloatArray::python_get_shape, R"pbdoc(
            The shape of the array.

            Returns
            -------
            :class:`tuple` of :class:`int`
            )pbdoc")

        .def_prop_ro("ndim", &APyFloatArray::ndim, R"pbdoc(
            Number of dimensions in the array.

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro(
            "T", [](const APyFloatArray& self) { return self.transpose(); }, R"pbdoc(
            The transposition of the array.

            Equivalent to calling :func:`transpose`.

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc"
        )
        /*
         * Get real and imaginary part
         */
        .def_prop_ro("real", &APyFloatArray::python_copy, R"pbdoc(
            Real part.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc")
        .def_prop_ro("imag", &APyFloatArray::same_zeros, R"pbdoc(
            Imaginary part.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc")
        .def(
            "to_numpy",
            &APyFloatArray::to_numpy,
            nb::arg("dtype") = nb::none(),
            nb::arg("copy") = nb::none(),
            R"pbdoc(
            Return array as a :class:`numpy.ndarray` of :class:`numpy.float64`.

            The returned array has the same `shape` and values as `self`. This
            method rounds away from infinity on ties.

            Parameters
            ----------
            dtype : :py:class:`numpy.dtype`
                The desired data type of the output array. This parameter is currently ignored.
            copy : :class:`bool`
                Whether to copy the data or not. Must be :code:`True` or :code:`None`.

            Returns
            -------
            :class:`numpy.ndarray`
            )pbdoc"
        )
        .def(
            "to_bits",
            &APyFloatArray::to_bits,
            nb::arg("numpy") = false,
            R"pbdoc(
            Return the underlying bit representations.

            Parameters
            ----------
            numpy : :class:`bool`, default: :code:`False`
                If :code:`True`, return the bit representations in a :class:`numpy.ndarray`.
                If :code:`False`, return the bit representations in a :class:`list`.

            Raises
            ------
            :class:`ValueError`
                If *numpy* is :code:`True` and the total number of bits is more than 64.

            Examples
            --------
            >>> import apytypes as apy
            >>> a = apy.fp([1.0, 0.25, -1.5], exp_bits=5, man_bits=5)
            >>> a.to_bits()
            [480, 416, 1520]
            >>> a.to_bits(numpy=True)
            array([ 480,  416, 1520], dtype=uint16)

            Returns
            -------
            :class:`list` of :class:`int` or :class:`numpy.ndarray`
            )pbdoc"
        )
        .def("reshape", &APyFloatArray::python_reshape, nb::arg("new_shape"), R"pbdoc(
            Reshape the APyFloatArray to the specified shape without changing its data.

            Parameters
            ----------
            new_shape : :class:`tuple` of :class:`int`
                The new shape should be compatible with the original shape. If a
                dimension is -1, its value will be inferred from the length of the array
                and remaining dimensions. Only one dimension can be -1.

            Raises
            ------
            :class:`ValueError`
                If negative dimensions less than -1 are provided, if the total size of
                the new array is not unchanged and divisible by the known dimensions, or
                if the total number of elements does not match the original array.

            Examples
            --------

            >>> import apytypes as apy
            >>> arr = apy.fp([1, 2, -3, -4], exp_bits=8, man_bits=23)
            >>> print(arr)
            [ 1,  2, -3, -4]
            >>> print(arr.reshape((2, 2)))
            [[ 1,  2],
             [-3, -4]]
            >>> print(arr.reshape((4, 1)))
            [[ 1],
             [ 2],
             [-3],
             [-4]]

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc")

        .def("flatten", &APyFloatArray::flatten, R"pbdoc(
            Return a copy of the array collapsed into one dimension.

            Examples
            --------
            >>> import apytypes as apy
            >>> arr = apy.fp([[ 1,  2],
            ...               [-3, -4]], exp_bits=8, man_bits=23)
            >>> print(arr)
            [[ 1,  2],
             [-3, -4]]
            >>> print(arr.flatten())
            [ 1,  2, -3, -4]

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc")
        .def("ravel", &APyFloatArray::ravel, R"pbdoc(
            Return a copy of the array collapsed into one dimension. Same as flatten
            with current memory-copy model.

            Examples
            --------
            >>> import apytypes as apy
            >>> arr = apy.fp([[ 1,  2],
            ...               [-3, -4]], exp_bits=8, man_bits=23)
            >>> print(arr)
            [[ 1,  2],
             [-3, -4]]
            >>> print(arr.ravel())
            [ 1,  2, -3, -4]

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc")

        /*
         * Static methods
         */
        .def_static(
            "from_float",
            [](const nb::typed<nb::iterable, nb::any>& number_sequence,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                return APyFloatArray::from_numbers(
                    number_sequence, *exp_bits, *man_bits, bias, allow_subnormals
                );
            },
            nb::arg("number_sequence"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Create an :class:`APyFloatArray` from iterable sequence of numbers.

            Parameters
            ----------
            number_sequence : :class:`~collections.abc.Iterable` of numbers
                Floating point values to initialize from. The tensor shape will be taken
                from the sequence shape.
            exp_bits : :class:`int`
                Number of exponent bits in the created floating-point tensor.
            man_bits : :class:`int`
                Number of mantissa bits in the created floating-point tensor.
            bias : :class:`int`, optional
                Bias in the created floating-point tensor. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
            subnormals : :class:`bool`, optional
                If false, flush subnormal values to signed zero. Defaults to true.

                .. versionadded:: 0.6

            spec : floating-point scalar or array, optional
                Copy the format, including subnormal support, from a real or complex value.

                .. versionadded:: 0.6

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.APyFloatArray.from_float(
            ...     [1.0, 1.25, 1.49], exp_bits=10, man_bits=15
            ... )
            >>> a
            APyFloatArray(
                [    0,     0,     0],
                [  511,   511,   511],
                [    0,  8192, 16056],
                exp_bits=10,
                man_bits=15
            )
            >>> print(a)
            [             1,           1.25, 1.489990234375]

            >>> b = apy.APyFloatArray.from_float(
            ...     [
            ...         [1.0, 2.0, 3.0],
            ...         [4.0, 5.0, 6.0],
            ...     ],
            ...     exp_bits=5,
            ...     man_bits=2
            ... )
            >>> b
            APyFloatArray(
                [[ 0,  0,  0],
                 [ 0,  0,  0]],
            <BLANKLINE>
                [[15, 16, 16],
                 [17, 17, 17]],
            <BLANKLINE>
                [[ 0,  0,  2],
                 [ 0,  1,  2]],
                exp_bits=5,
                man_bits=2
            )
            >>> print(b)
            [[1, 2, 3],
             [4, 5, 6]]

            Returns
            -------
            :class:`APyFloatArray`

            See Also
            --------
            fp
            from_array

            )pbdoc"
        )
        .def_static(
            "from_array",
            [](const nb::typed<nb::handle, nb::ndarray<nb::c_contig>>& input,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                nb::ndarray<nb::c_contig> ndarray;
                if (!try_float_ndarray(input, ndarray)) {
                    throw nb::next_overload();
                }
                return APyFloatArray::from_array(
                    ndarray, *exp_bits, *man_bits, bias, allow_subnormals
                );
            },
            nb::arg("ndarray"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Create an :class:`APyFloatArray` from an ndarray.

            NumPy inputs include :class:`numpy.float16` and arrays with the
            :code:`ml_dtypes.bfloat16` dtype.

            Parameters
            ----------
            ndarray : ndarray
                Values to initialize from. The tensor shape will be taken from the
                ndarray shape.
            exp_bits : :class:`int`
                Number of exponent bits in the created floating-point tensor.
            man_bits : :class:`int`
                Number of mantissa bits in the created floating-point tensor.
            bias : :class:`int`, optional
                Bias in the created floating-point tensor. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
            subnormals : :class:`bool`, optional
                If false, flush subnormal values to signed zero. Defaults to true.

                .. versionadded:: 0.6

            spec : floating-point scalar or array, optional
                Copy the format, including subnormal support, from a real or complex value.

                .. versionadded:: 0.6

            Examples
            --------

            >>> import apytypes as apy
            >>> import numpy as np
            >>> a = apy.APyFloatArray.from_array(
            ...     np.array([
            ...         [1.0, 2.0, 3.0],
            ...         [4.0, 5.0, 6.0],
            ...     ]),
            ...     man_bits=10,
            ...     exp_bits=10
            ... )
            >>> print(a)
            [[1, 2, 3],
             [4, 5, 6]]
            >>> a
            APyFloatArray(
                [[  0,   0,   0],
                 [  0,   0,   0]],
            <BLANKLINE>
                [[511, 512, 512],
                 [513, 513, 513]],
            <BLANKLINE>
                [[  0,   0, 512],
                 [  0, 256, 512]],
                exp_bits=10,
                man_bits=10
            )

            Returns
            -------
            :class:`APyFloatArray`

            See Also
            --------
            fp
            from_float

            )pbdoc"
        )
        .def_static(
            "from_bits",
            [](const nb::iterable& bits,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                return APyFloatArray::from_bits(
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
            Create an :class:`APyFloatArray` object from bit-representations.

            Parameters
            ----------
            bits : :class:`int`
                The bit-representations.
            exp_bits : :class:`int`
                Number of exponent bits in the created floating-point tensor
            man_bits : :class:`int`
                Number of mantissa bits in the created floating-point tensor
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
            >>> a = apy.APyFloatArray.from_bits(
            ...     [[60, 61], [80, 82]],
            ...     exp_bits=5,
            ...     man_bits=2
            ... )
            >>> a
            APyFloatArray(
                [[ 0,  0],
                 [ 0,  0]],
            <BLANKLINE>
                [[15, 15],
                 [20, 20]],
            <BLANKLINE>
                [[ 0,  1],
                 [ 0,  2]],
                exp_bits=5,
                man_bits=2
            )
            >>> print(a)
            [[   1, 1.25],
             [  32,   48]]

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc"
        )
        .def_static(
            "empty",
            [](const PyShapeParam_t& shape,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                check_exponent_format(*exp_bits, "APyFloatArray.empty");
                check_mantissa_format(*man_bits, "APyFloatArray.empty");
                return APyFloatArray::empty(
                    shape, *exp_bits, *man_bits, bias, allow_subnormals
                );
            },
            nb::arg("shape"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = std::nullopt,
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Return a new array of the given shape and format with uninitialized elements.

            The arguments are the same as for :meth:`APyFloatArray.zeros`. Assign each
            element before reading it. Use :meth:`APyFloatArray.zeros` if you need zeros.

            .. versionadded:: 0.6
                Set ``subnormals=False`` to flush subnormal values to signed zero.
            )pbdoc"
        )
        .def_static(
            "zeros",
            [](const PyShapeParam_t& shape,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                check_exponent_format(*exp_bits, "APyFloatArray.zeros");
                check_mantissa_format(*man_bits, "APyFloatArray.zeros");
                return APyFloatArray::zeros(
                    shape,
                    static_cast<std::uint8_t>(*exp_bits),
                    static_cast<std::uint8_t>(*man_bits),
                    bias,
                    allow_subnormals
                );
            },
            nb::arg("shape"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = std::nullopt,
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Initialize an array with zeros.

            Parameters
            ----------
            shape : :class:`tuple`
                Shape of the array.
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
            :class:`APyFloatArray`
                An array filled with zeros.
            )pbdoc"
        )
        .def_static(
            "ones",
            [](const PyShapeParam_t& shape,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                check_exponent_format(*exp_bits, "APyFloatArray.ones");
                check_mantissa_format(*man_bits, "APyFloatArray.ones");
                return APyFloatArray::ones(
                    shape,
                    static_cast<std::uint8_t>(*exp_bits),
                    static_cast<std::uint8_t>(*man_bits),
                    bias,
                    allow_subnormals
                );
            },
            nb::arg("shape"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = std::nullopt,
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Initialize an array with ones.

            Parameters
            ----------
            shape : :class:`tuple`
                Shape of the array.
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
            :class:`APyFloatArray`
                An array filled with ones.
            )pbdoc"
        )
        .def_static(
            "eye",
            [](const nb::int_& n,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<nb::int_> m,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                check_exponent_format(*exp_bits, "APyFloatArray.eye");
                check_mantissa_format(*man_bits, "APyFloatArray.eye");
                return APyFloatArray::eye(
                    n,
                    static_cast<std::uint8_t>(*exp_bits),
                    static_cast<std::uint8_t>(*man_bits),
                    m,
                    bias,
                    allow_subnormals
                );
            },
            nb::arg("n"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("m") = nb::none(),
            nb::arg("bias") = std::nullopt,
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Initialize an array with ones on the diagonal.

            Parameters
            ----------
            n : :class:`int`
                Number of rows (and columns) in the n x n output.
            exp_bits : :class:`int`
                Number of exponent bits.
            man_bits : :class:`int`
                Number of mantissa bits.
            m : :class:`int`, optional
                Number of columns. Default is None, which results in an n x n output.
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
            :class:`APyFloatArray`
                An array with the specified value on the diagonal.
            )pbdoc"
        )
        .def_static(
            "identity",
            [](const nb::int_& n,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                check_exponent_format(*exp_bits, "APyFloatArray.identity");
                check_mantissa_format(*man_bits, "APyFloatArray.identity");
                return APyFloatArray::identity(
                    n,
                    static_cast<std::uint8_t>(*exp_bits),
                    static_cast<std::uint8_t>(*man_bits),
                    bias,
                    allow_subnormals
                );
            },
            nb::arg("n"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = std::nullopt,
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Initialize an identity matrix with ones on the diagonal.

            Parameters
            ----------
            n : :class:`int`
                Number of rows (and columns) in the n x n output.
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
            :class:`APyFloatArray`
                An identity matrix with ones on the diagonal.
            )pbdoc"
        )
        .def_static(
            "full",
            &APyFloatArray::full,
            nb::arg("shape"),
            nb::arg("fill_value"),
            R"pbdoc(
            Initialize an array filled with the specified value.

            Parameters
            ----------
            shape : :class:`tuple`
                Shape of the array.
            fill_value : APyFloat
                Value to fill the array.

            Returns
            -------
            :class:`APyFloatArray`
                An array filled with the specified value.
            )pbdoc"
        )
        .def_static(
            "_arange",
            [](const nb::object& start,
               const nb::object& stop,
               const nb::object& step,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                check_exponent_format(*exp_bits, "APyFloatArray.arange");
                check_mantissa_format(*man_bits, "APyFloatArray.arange");
                return APyFloatArray::arange(
                    start,
                    stop,
                    step,
                    static_cast<std::uint8_t>(*exp_bits),
                    static_cast<std::uint8_t>(*man_bits),
                    bias,
                    allow_subnormals
                );
            },
            nb::arg("start"),
            nb::arg("stop"),
            nb::arg("step"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = std::nullopt,
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Create an array with evenly spaced values within a given interval.

            The function can be called with varying number of positional arguments

            - ``arange(stop)``: Values are generated within the half-open interval
              ``[0, stop)`` (in other words, the interval including ``start`` but
              excluding ``stop``).
            - ``arange(start, stop)``: Values are generated within the half-open
              interval ``[start, stop)``.
            - ``arange(start, stop, step)``: Values are generated within the half-open
              interval ``[start, stop)``, with spacing between values given by ``step``.

            Parameters
            ----------
            start : :class:`int`, :class:`float`, :class:`APyFloat`, :class:`APyFixed`
                Start number.
            stop : :class:`int`, :class:`float`, :class:`APyFloat`, :class:`APyFixed`
                Stop number.
            step : :class:`int`, :class:`float`, :class:`APyFloat`, :class:`APyFixed`
                Step size in range.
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
            :class:`APyFloatArray`
            )pbdoc"
        )
        .def_static(
            "_fullrange",
            [](const nb::object& start,
               const nb::object& stop,
               std::optional<int> exp_bits,
               std::optional<int> man_bits,
               std::optional<exp_t> bias,
               const nb::object& spec,
               std::optional<nb::bool_> subnormals) {
                const bool allow_subnormals = resolve_float_creation_spec(
                    spec, exp_bits, man_bits, bias, subnormals
                );
                check_exponent_format(*exp_bits, "APyFloatArray.fullrange");
                check_mantissa_format(*man_bits, "APyFloatArray.fullrange");
                return APyFloatArray::fullrange(
                    start,
                    stop,
                    static_cast<std::uint8_t>(*exp_bits),
                    static_cast<std::uint8_t>(*man_bits),
                    bias,
                    allow_subnormals
                );
            },
            nb::arg("start"),
            nb::arg("stop"),
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = std::nullopt,
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("subnormals") = nb::none(),
            R"pbdoc(
            Create an array with all values within a given interval.

            The function can be called with varying number of positional arguments

            - ``arange(stop)``: Values are generated within the half-open interval
              ``[0, stop)`` (in other words, the interval including ``start`` but
              excluding ``stop``).
            - ``arange(start, stop)``: Values are generated within the half-open
              interval ``[start, stop)``.

            Parameters
            ----------
            start : :class:`int`, :class:`float`, :class:`APyFloat`, :class:`APyFixed`
                Start number.
            stop : :class:`int`, :class:`float`, :class:`APyFloat`, :class:`APyFixed`
                Stop number.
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
            :class:`APyFloatArray`
            )pbdoc"
        )
        .def_static(
            "_meshgrid",
            &APyFloatArray::meshgrid,
            nb::arg("arrays"),
            nb::arg("indexing") = "xy",
            R"pbdoc(
            Create a list of coordinate arrays based on several coordinate vectors (1-D arrays).
            The input vectors must all have the same bit specifiers.

            .. versionadded:: 0.4

            Parameters
            ----------
            arrays : :class:`APyFloatArray`
                The coordinate vectors (1-D arrays).
            indexing : {"xy", "ij"}, default: "xy"
                The indexing mode to use for the meshgrid. "xy" is the standard Cartesian indexing,
                while "ij" is the matrix indexing.

            Returns
            -------
            result : list of :class:`APyFloatArray`
                List of 2-D arrays representing the meshgrid.

            Examples
            --------
            >>> import apytypes as apy
            >>> x = apy.fp(range(3), exp_bits=5, man_bits=10)
            >>> y = apy.fp(range(4, 7), exp_bits=5, man_bits=10)
            >>> xx, yy = apy.meshgrid(x, y)
            >>> xx
            APyFloatArray([[0, 1, 2],
                           [0, 1, 2],
                           [0, 1, 2]], exp_bits=5, man_bits=10)
            >>> yy
            APyFloatArray([[4, 4, 4],
                           [5, 5, 5],
                           [6, 6, 6]], exp_bits=5, man_bits=10)
            )pbdoc"
        )
        .def_static(
            "_nextafter", &APyFloatArray::nextafter, nb::arg("x1"), nb::arg("x2")
        )

        /*
         * Dunder methods
         */
        .def("__matmul__", &APyFloatArray::matmul, nb::arg("rhs"))
        .def("__repr__", &APyFloatArray::repr)
        .def("__len__", &APyFloatArray::size)
        .def("__str__", &APyFloatArray::to_string, nb::arg("base") = 10)

        .def(
            "is_identical",
            &APyFloatArray::is_identical,
            nb::arg("other"),
            nb::arg("ignore_zero_sign") = false,
            R"pbdoc(
            Test if two :class:`APyFloatArray` objects are identical.

            Two :class:`APyFloatArray` objects are considered identical if, and only if

            - They represent exactly the same tensor shape
            - They store the exact same floating-point values in all tensor elements
            - They have the exact same bit format (`exp_bits`, `man_bits`, `bias`, and
                `subnormals`)

            Parameters
            ----------
            other : :class:`APyFloatArray`
                The other array to compare against.

            ignore_zero_sign : :class:`bool`, default: :code:`False`
                If :code:`True`, plus and minus zero are considered identical. If
                :code:`False`, plus and minus zero are considered non-identical.

            Returns
            -------
            :class:`bool`
            )pbdoc"
        )
        .def(
            "swapaxes",
            &APyFloatArray::swapaxes,
            nb::arg("axis1"),
            nb::arg("axis2"),
            R"pbdoc(
            Interchange two axes of an array.

            Parameters
            ----------
            axis1 : :class:`int`
                First axis.
            axis2 : :class:`int`
                Second axis.

            Examples
            --------
            >>> import apytypes as apy
            >>> a = apy.fp([[1 ,2, 3]], exp_bits=5, man_bits=2)
            >>> print(a)
            [[1, 2, 3]]
            >>> print(a.swapaxes(0,1))
            [[1],
             [2],
             [3]]

            >>> b = apy.fp([[[0, 1], [2, 3]], [[4, 5], [6, 7]]], exp_bits=5, man_bits=5)
            >>> print(b)
            [[[0, 1],
              [2, 3]],
            <BLANKLINE>
             [[4, 5],
              [6, 7]]]
            >>> print(b.swapaxes(0,2))
            [[[0, 4],
              [2, 6]],
            <BLANKLINE>
             [[1, 5],
              [3, 7]]]

            Returns
            -------
            a_swapped : :class:`APyFloatArray`
                Copy of `a` with axes swapped
            )pbdoc"
        )

        .def(
            "transpose",
            &APyFloatArray::transpose,
            nb::arg("axes") = nb::none(),
            R"pbdoc(
            Return copy of array with axes transposed.

            For a 1-D array, this return the same array.
            For a 2-D array, this is the standard matrix transpose.
            For an n-D array, if axes are given, their order indicates how the
            axes are permuted (see Examples). If axes are not provided, then
            ``a.transpose(a).shape == a.shape[::-1]``.

            Parameters
            ----------
            axes : :class:`tuple` of :class:`int`, optional
                If specified, it must be a tuple or list which contains a permutation
                of [0,1,...,N-1] where N is the number of axes of `a`. The `i`'th axis
                of the returned array will correspond to the axis numbered ``axes[i]``
                of the input. If not specified, defaults to ``range(a.ndim)[::-1]``,
                which reverses the order of the axes.

            Examples
            --------
            >>> import apytypes as apy
            >>> a = apy.fp([[1, 2, 3], [-4, -5, -6]], exp_bits=5, man_bits=2)
            >>> print(a)
            [[ 1,  2,  3],
             [-4, -5, -6]]
            >>> print(a.transpose())
            [[ 1, -4],
             [ 2, -5],
             [ 3, -6]]

            >>> b = apy.fp([1.0] * 6, exp_bits=5, man_bits=2).reshape((1, 2, 3))
            >>> b.shape
            (1, 2, 3)
            >>> b.transpose((1, 0, 2)).shape
            (2, 1, 3)
            >>> b.transpose((-2, -3, -1)).shape
            (2, 1, 3)

            Returns
            -------
            :class:`APyFloatArray`
                `a` with its axes permuted.
            )pbdoc"
        )
        .def(
            "broadcast_to",
            &APyFloatArray::broadcast_to_python,
            nb::arg("shape"),
            R"pbdoc(
            Broadcast array to new shape.

            .. versionadded:: 0.2

            Parameters
            ----------
            shape : :class:`tuple` of :class:`int` or :class:`int`
                The shape to broadcast to. A single integer ``i`` is interpreted as
                ``(i,)``.

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc"
        )
        .def(
            "convolve",
            &APyFloatArray::convolve,
            nb::arg("other"),
            nb::arg("mode") = ConvolutionMode::FULL,
            R"pbdoc(
            Return the discrete linear convolution with another one-dimensional array.

            Requires that ``ndim = 1`` for both `self` and `other`.

            Parameters
            ----------
            other : :class:`APyFloatArray`
                The one-dimensional array of length :code:`N` to convolve with.

            mode : :class:`ConvolutionMode` or {'full', 'same', 'valid'}, default: :class:`~ConvolutionMode.FULL`
                :class:`~ConvolutionMode.FULL`, 'full':
                    Return the full convolution for each point of overlap. The
                    resulting single-dimensional shape will have length :code:`N + M -
                    1`. Boundary effects occurs for points where the `a` and `v` do not
                    overlap completely.
                :class:`~ConvolutionMode.SAME`, 'same':
                    Return a convolution of length :code:`max(M, N)`. Boundary effects
                    still occur around the edges of the result.
                :class:`~ConvolutionMode.VALID`, 'valid':
                    Return the convolution for each point of full overlap. The
                    resulting single-dimensional shape will have length :code:`max(M, N)
                    - min(M, N) + 1`

            Returns
            -------
            convolved : :class:`APyFloatArray`
                The convolved array.
            )pbdoc"
        )

        .def(
            "convolve",
            [](const APyFloatArray& self,
               const APyFloatArray& other,
               const std::string& mode) {
                return self.convolve(other, get_conv_mode(mode));
            },
            nb::arg("other"),
            nb::arg("mode") = "full"
        )
        .def("squeeze", &APyFloatArray::squeeze, nb::arg("axis") = nb::none(), R"pbdoc(
            Remove axes of size one at the specified axis/axes.

            If no axis is given, remove all dimensions with size one.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis/axes to squeeze, a given axis with a size other than one will
                result in an error. No given axes  will be remove all dimensions of size
                1.

            Returns
            -------
            :class:`APyFloatArray`

            Raises
            ------
            :class:`ValueError`
                If given an axis of a size other than one, a ValueError will be thrown.
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.

            )pbdoc")

        .def("sum", &APyFloatArray::sum, nb::arg("axis") = nb::none(), R"pbdoc(
            Return the sum of the elements along specified axis/axes.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis/axes to summate across. Will summate the whole array if no int
                or tuple is specified.

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.fp(
            ...     [1, 2, 3, 4, 5, 6],
            ...     exp_bits=10,
            ...     man_bits=10
            ... )
            >>> a
            APyFloatArray(
                [  0,   0,   0,   0,   0,   0],
                [511, 512, 512, 513, 513, 513],
                [  0,   0, 512,   0, 256, 512],
                exp_bits=10,
                man_bits=10
            )
            >>> a.sum()
            APyFloat(sign=0, exp=515, man=320, exp_bits=10, man_bits=10)
            >>> print(a)
            [1, 2, 3, 4, 5, 6]
            >>> print(a.sum())
            21

            Returns
            -------
            :class:`APyFloatArray` or :class:`APyFloat`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc")

        .def("cumsum", &APyFloatArray::cumsum, nb::arg("axis") = nb::none(), R"pbdoc(
            Return the cumulative sum of the elements along a given axis.

            Parameters
            ----------
            axis : :class:`int`, optional
                The axis to summate across. If not given an axis it will return the
                cumulative sum of the flattened array.

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.fp(
            ...     [[1, 2, 3], [4, 5, 6]],
            ...     exp_bits=10,
            ...     man_bits=10
            ... )
            >>> print(a)
            [[1, 2, 3],
             [4, 5, 6]]
            >>> print(a.cumsum())
            [ 1,  3,  6, 10, 15, 21]
            >>> print(a.cumsum(0))
            [[1, 2, 3],
             [5, 7, 9]]
            >>> print(a.cumsum(1))
            [[ 1,  3,  6],
             [ 4,  9, 15]]

            Returns
            -------
            :class:`APyFloatArray`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc")

        .def("nansum", &APyFloatArray::nansum, nb::arg("axis") = nb::none(), R"pbdoc(
            Return the sum of the elements along specified axis/axes treating NaN as 0.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis/axes to summate across. Will summate the whole array if no int
                or tuple is specified.

            Examples
            --------

            >>> import apytypes as apy
            >>> nan = float("nan")
            >>> a = apy.fp(
            ...     [1, 2, 3, 4, 5, nan],
            ...     exp_bits=10,
            ...     man_bits=10
            ... )
            >>> print(a)
            [  1,   2,   3,   4,   5, nan]
            >>> print(a.sum())
            nan
            >>> print(a.nansum())
            15

            Returns
            -------
            :class:`APyFloatArray` or :class:`APyFloat`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc")

        .def(
            "nancumsum",
            &APyFloatArray::nancumsum,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return cumulative sum of elements along a given axis treating NaN as 0.

            Parameters
            ----------
            axis : :class:`int`, optional
                The axis to summate across. If not given an axis it will return the
                cumulative sum of the flattened array.

            Examples
            --------

            >>> import apytypes as apy
            >>> nan = float("nan")
            >>> a = apy.fp(
            ...     [[1, 2, 3], [4, 5, nan]],
            ...     exp_bits=10,
            ...     man_bits=10
            ... )
            >>> print(a)
            [[  1,   2,   3],
             [  4,   5, nan]]
            >>> print(a.cumsum())
            [  1,   3,   6,  10,  15, nan]
            >>> print(a.nancumsum())
            [ 1,  3,  6, 10, 15, 15]

            >>> print(a.cumsum(0))
            [[  1,   2,   3],
             [  5,   7, nan]]
            >>> print(a.nancumsum(0))
            [[1, 2, 3],
             [5, 7, 3]]

            >>> print(a.cumsum(1))
            [[  1,   3,   6],
             [  4,   9, nan]]
            >>> print(a.nancumsum(1))
            [[1, 3, 6],
             [4, 9, 9]]

            Returns
            -------
            :class:`APyFloatArray`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def("prod", &APyFloatArray::prod, nb::arg("axis") = nb::none(), R"pbdoc(
            Return product of elements along specified axis/axes.

            Parameters
            ----------
            axis : :class:`tuple`, int, optional
                The axis/axes to calculate the product across. If not given an axis it
                will return the product of the flattened array.

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.fp(
            ...     [1, 2, 3, 4, 5, 6],
            ...     exp_bits=10,
            ...     man_bits=10
            ... )
            >>> a
            APyFloatArray(
                [  0,   0,   0,   0,   0,   0],
                [511, 512, 512, 513, 513, 513],
                [  0,   0, 512,   0, 256, 512],
                exp_bits=10,
                man_bits=10
            )
            >>> a.prod()
            APyFloat(sign=0, exp=520, man=416, exp_bits=10, man_bits=10)
            >>> print(a)
            [1, 2, 3, 4, 5, 6]
            >>> print(a.prod())
            720

            Returns
            -------
            :class:`APyFloatArray` or :class:`APyFloat`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc")

        .def("cumprod", &APyFloatArray::cumprod, nb::arg("axis") = nb::none(), R"pbdoc(
            Return cumulative product of elements along a given axes.

            Parameters
            ----------
            axis : :class:`int`, optional
                The axes to calculate the product across. If not given an axis it will
                return the cumulative product of the flattened array.

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.fp(
            ...     [[1, 2, 3], [4, 5, 6]],
            ...     exp_bits=10,
            ...     man_bits=10
            ... )
            >>> print(a)
            [[1, 2, 3],
             [4, 5, 6]]
            >>> print(a.cumprod())
            [  1,   2,   6,  24, 120, 720]
            >>> print(a.cumprod(0))
            [[ 1,  2,  3],
             [ 4, 10, 18]]
            >>> print(a.cumprod(1))
            [[  1,   2,   6],
             [  4,  20, 120]]

            Returns
            -------
            :class:`APyFloatArray`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc")

        .def("nanprod", &APyFloatArray::nanprod, nb::arg("axis") = nb::none(), R"pbdoc(
            Return product of the elements along a given axis treating NaN as 0.

            Parameters
            ----------
            axis : :class:`int`, optional
                The axis to calculate the product across. If not given an axis it will
                return the product of the flattened array.

            Returns
            -------
            :class:`APyFloatArray` or :class:`APyFloat`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc")

        .def(
            "nancumprod",
            &APyFloatArray::nancumprod,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return cumulative product of elements along a given axis treating NaN as 0.

            Parameters
            ----------
            axis : :class:`int`, optional
                The axis to calculate the product across. If not given an axis it will
                return the cumulative product of the flattened array.

            Returns
            -------
            :class:`APyFloatArray`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.

            )pbdoc"
        )

        .def("max", &APyFloatArray::max, nb::arg("axis") = nb::none(), R"pbdoc(
            Return maximum value of array or along an axis.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis to get the maximum along.

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.fp(
            ...     [[1, 2, 3], [4, 5, 6]],
            ...     exp_bits=10,
            ...     man_bits=10
            ... )
            >>> print(a)
            [[1, 2, 3],
             [4, 5, 6]]
            >>> print(a.max())
            6
            >>> print(a.max(0))
            [4, 5, 6]
            >>> print(a.max(1))
            [3, 6]

            Returns
            -------
            :class:`APyFloatArray` or :class:`APyFloat`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc")

        .def("min", &APyFloatArray::min, nb::arg("axis") = nb::none(), R"pbdoc(
            Return maximum value of array or along an axis.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis to get the minimum along.

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.fp(
            ...     [[1, 2, 3], [4, 5, 6]],
            ...     exp_bits=10,
            ...     man_bits=10
            ... )
            >>> print(a)
            [[1, 2, 3],
             [4, 5, 6]]

            >>> print(a.min())
            1

            >>> print(a.min(0))
            [1, 2, 3]

            >>> print(a.min(1))
            [1, 4]

            Returns
            -------
            :class:`APyFloatArray` or :class:`APyFloat`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc")

        .def("nanmax", &APyFloatArray::nanmax, nb::arg("axis") = nb::none(), R"pbdoc(
            Return maximum value of array or along an axis ignoring NaN.

            Issues a warning when encountering an all-nan slice or axis.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis to get the maximum along.

            Returns
            -------
            :class:`APyFloatArray` or :class:`APyFloat`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.

            )pbdoc")

        .def("nanmin", &APyFloatArray::nanmin, nb::arg("axis") = nb::none(), R"pbdoc(
            Return minimum value of array or along an axis ignoring NaN.

            Issues a warning when encountering an all-nan slice or axis.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis to get the minimum along.

            Returns
            -------
            :class:`APyFloatArray` or :class:`APyFloat`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.


            )pbdoc")

        // Iteration and friends
        .def("__getitem__", &APyFloatArray::get_item, nb::arg("key"))
        .def(
            "__setitem__",
            &APyFloatArray::set_item,
            nb::arg("key"),
            nb::arg("val"),
            R"pbdoc(
            Assign a value to the selected elements.

            .. versionadded:: 0.6
                Direct assignment of Python integers and floats.
            )pbdoc"
        )
        .def(
            "__iter__",
            [](nb::iterable array) {
                return APyFloatArrayIterator(
                    nb::cast<const APyFloatArray&>(array), array
                );
            }
        )
        .def(
            "__array__",
            &APyFloatArray::to_numpy,
            nb::arg("dtype") = nb::none(),
            nb::arg("copy") = nb::none()
        )

        .def(
            "cast",
            [](const APyFloatArray& self,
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
            Change format of the floating-point array.

            This is the primary method for performing quantization when dealing with
            APyTypes floating-point arrays.

            Parameters
            ----------
            exp_bits : :class:`int`, optional
                Number of exponent bits in the result.
            man_bits : :class:`int`, optional
                Number of mantissa bits in the result.
            bias : :class:`int`, optional
                Bias used in the result. If not provided, *bias* is ``2**(exp_bits - 1) - 1``.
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
            :class:`APyFloatArray`

            )pbdoc"
        )
        /*
         * Convenience methods
         */
        .def(
            "cast_to_double",
            &APyFloatArray::cast_to_double,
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

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc"
        )
        .def(
            "cast_to_single",
            &APyFloatArray::cast_to_single,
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

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc"
        )
        .def(
            "cast_to_half",
            &APyFloatArray::cast_to_half,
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

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc"
        )
        .def(
            "cast_to_bfloat16",
            &APyFloatArray::cast_to_bfloat16,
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

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc"
        )
        .def(
            "outer",
            &APyFloatArray::outer_product,
            nb::arg("rhs"),
            R"pbdoc(
            Compute the outer product between `self` and `rhs`.

            The outer product of 1-D arrays `a` and `b` of length :code:`M` and
            :code:`N`, respectively, is:

            .. code-block:: python

                [[   a_0*b_0,     a_0*b_1,   ...     a_0*b_{N-1}   ],
                 [   a_1*b_0,        .                    .        ],
                 [      .                     .           .        ],
                 [ a_{M-1}*b_0,     ...      ...   a_{M-1}*b_{N-1} ]]

            .. versionadded:: 0.5

            Parameters
            ----------
            rhs : :class:`APyFloatArray`
                Second 1-D input vector to outer product.

            Returns
            -------
            :class:`APyFloatArray`
            )pbdoc"
        );

    bind_ndarray_arithmetic<APyFloatArray, APyCFloatArray>(cls);
    bind_array_bitwise(cls);
    bind_logical_reductions(cls);

    nb::class_<APyFloatArrayIterator>(m, "APyFloatArrayIterator")
        .def(
            "__iter__",
            [](APyFloatArrayIterator& it) -> APyFloatArrayIterator& { return it; }
        )
        .def("__next__", &APyFloatArrayIterator::next);
}
