#include "apycfixed.h"
#include "apycfixedarray.h"
#include "apyfixed.h"
#include "apyfixedarray.h"
#include "apyfixedarray_iterator.h"
#include "apytypes_util.h"
#include "float16_ndarray.h"
#include "nanobind_util.h"

#include <nanobind/nanobind.h>
#include <nanobind/operators.h>
#include <nanobind/stl/complex.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/variant.h>

#include <functional>
#include <new>
#include <type_traits>

namespace nb = nanobind;

/*
 * Binding function of a custom R-operator (e.g., `__rmul__`) with non-APyFixedArray
 * type
 */
template <auto FUNC, typename L_TYPE>
static auto R_OP(const APyFixedArray& rhs, const L_TYPE& lhs) -> APyFixedArray
{
    if constexpr (std::is_floating_point_v<L_TYPE>) {
        return (rhs.*FUNC)(APyFixed::from_double(lhs, rhs.int_bits(), rhs.frac_bits()));
    } else if constexpr (std::is_same_v<remove_cvref_t<L_TYPE>, APyFixed>) {
        return (rhs.*FUNC)(lhs);
    } else {
        return (rhs.*FUNC)(
            APyFixed::from_integer(lhs, rhs.int_bits(), rhs.frac_bits())
        );
    }
}

/*
 * Binding function of a custom R-operator (e.g., `__rmul__`) with complex
 * non-APyFixedArray type
 */
template <auto FUNC, typename L_TYPE>
static auto R_OPC(const APyFixedArray& rhs, const L_TYPE& lhs) -> APyCFixedArray
{
    if constexpr (std::is_same_v<remove_cvref_t<L_TYPE>, std::complex<double>>) {
        return (rhs.*FUNC)(
            APyCFixed::from_complex(lhs, rhs.int_bits(), rhs.frac_bits())
        );
    } else if constexpr (std::is_same_v<remove_cvref_t<L_TYPE>, APyCFixed>) {
        return (rhs.*FUNC)(lhs);
    } else {
        return (rhs.*FUNC)(
            APyCFixed::from_integer(lhs, rhs.int_bits(), rhs.frac_bits())
        );
    }
}

/*
 * Binding function of a custom L-operator (e.g., `__sub__`) with non-APyFixedArray type
 */
template <typename OP, typename R_TYPE>
static auto L_OP(const APyFixedArray& lhs, const R_TYPE& rhs)
    -> decltype(OP()(lhs, lhs))
{
    if constexpr (std::is_floating_point_v<R_TYPE>) {
        return OP()(lhs, APyFixed::from_double(rhs, lhs.int_bits(), lhs.frac_bits()));
    } else if constexpr (std::is_same_v<remove_cvref_t<R_TYPE>, APyFixed>) {
        return OP()(lhs, rhs);
    } else {
        return OP()(lhs, APyFixed::from_integer(rhs, lhs.int_bits(), lhs.frac_bits()));
    }
}

/*
 * Binding function of a custom L-operator (e.g., `__sub__`) with complex
 * non-APyFixedArray type
 */
template <typename OP, typename R_TYPE>
static auto L_OPC(const APyFixedArray& lhs, const R_TYPE& rhs) -> APyCFixedArray
{
    if constexpr (std::is_same_v<remove_cvref_t<R_TYPE>, std::complex<double>>) {
        return OP()(lhs, APyCFixed::from_complex(rhs, lhs.int_bits(), lhs.frac_bits()));
    } else if constexpr (std::is_same_v<remove_cvref_t<R_TYPE>, APyCFixed>) {
        return OP()(lhs, rhs);
    } else {
        return OP()(lhs, APyFixed::from_integer(rhs, lhs.int_bits(), lhs.frac_bits()));
    }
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

using complex_t = std::complex<double>;

void bind_fixed_array(nb::module_& m)
{
    nb::class_<APyFixedArray> cls(m, "APyFixedArray");
    cls

        /*
         * Constructor: construct from a Python sequence of integers
         */
        .def(
            "__init__",
            [](APyFixedArray* self,
               const nb::typed<nb::iterable, nb::any>& bit_pattern_sequence,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                new (self)
                    APyFixedArray(bit_pattern_sequence, int_bits, frac_bits, bits);
            },
            nb::arg("bit_pattern_sequence"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Construct an :class:`APyFixedArray` from bit patterns.

            `spec` may be any real or complex fixed-point scalar or array. Only its
            bit-specifiers are used, and it cannot be combined with explicit
            bit-specifiers.

            .. versionadded:: 0.6
            )pbdoc"
        )

        /*
         * Copy
         */
        .def(
            "copy",
            &APyFixedArray::python_copy,
            R"pbdoc(
            Create a copy of the object.

            .. versionadded:: 0.3
            )pbdoc"
        )
        .def("__copy__", &APyFixedArray::python_copy)
        .def("__deepcopy__", &APyFixedArray::python_deepcopy, nb::arg("memo"))

        /*
         * Pickling support
         */
        .def("__getstate__", &APyFixedArray::python_pickle)
        .def("__setstate__", &APyFixedArray::python_unpickle)

        /*
         * Arithmetic operations
         */
        .def(nb::self + nb::self, NB_NARG())
        .def(nb::self - nb::self, NB_NARG())
        .def(nb::self * nb::self, NB_NARG())
        .def(nb::self / nb::self, NB_NARG())
        .def(-nb::self)
        .def(+nb::self)
        .def(nb::self <<= int(), nb::rv_policy::none)
        .def(nb::self >>= int(), nb::rv_policy::none)
        .def(nb::self << int())
        .def(nb::self >> int())

        .def(nb::self == nb::self, CMP("__eq__", "APyFixedArray"))
        .def(nb::self != nb::self, CMP("__ne__", "APyFixedArray"))
        .def(nb::self < nb::self, CMP("__lt__", "APyFixedArray"))
        .def(nb::self > nb::self, CMP("__gt__", "APyFixedArray"))
        .def(nb::self <= nb::self, CMP("__le__", "APyFixedArray"))
        .def(nb::self >= nb::self, CMP("__ge__", "APyFixedArray"))

        /*
         * Arithmetic operations with APyFixed
         */
        .def("__add__", L_OP<STD_ADD<>, APyFixed>, NB_OP())
        .def("__radd__", L_OP<STD_ADD<>, APyFixed>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, APyFixed>, NB_OP())
        .def("__rsub__", R_OP<&APyFixedArray::rsub, APyFixed>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, APyFixed>, NB_OP())
        .def("__rmul__", L_OP<STD_MUL<>, APyFixed>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, APyFixed>, NB_OP())
        .def("__rtruediv__", R_OP<&APyFixedArray::rdiv, APyFixed>, NB_OP())

        .def("__eq__", L_OP<std::equal_to<>, APyFixed>, CMP("__eq__", "APyFixed"))
        .def("__ne__", L_OP<std::not_equal_to<>, APyFixed>, CMP("__ne__", "APyFixed"))
        .def("__lt__", L_OP<std::less<>, APyFixed>, CMP("__lt__", "APyFixed"))
        .def("__le__", L_OP<std::less_equal<>, APyFixed>, CMP("__le__", "APyFixed"))
        .def("__gt__", L_OP<std::greater<>, APyFixed>, CMP("__gt__", "APyFixed"))
        .def("__ge__", L_OP<std::greater_equal<>, APyFixed>, CMP("__ge__", "APyFixed"))

        /*
         * Arithmetic operations with APyCFixed
         */
        .def("__add__", L_OPC<STD_ADD<>, APyCFixed>, NB_OP())
        .def("__radd__", L_OPC<STD_ADD<>, APyCFixed>, NB_OP())
        .def("__sub__", L_OPC<STD_SUB<>, APyCFixed>, NB_OP())
        .def("__rsub__", R_OPC<&APyFixedArray::rsubc, APyCFixed>, NB_OP())
        .def("__mul__", L_OPC<STD_MUL<>, APyCFixed>, NB_OP())
        .def("__rmul__", L_OPC<STD_MUL<>, APyCFixed>, NB_OP())
        .def("__truediv__", L_OPC<STD_DIV<>, APyCFixed>, NB_OP())
        .def("__rtruediv__", R_OPC<&APyFixedArray::rdivc, APyCFixed>, NB_OP())

        /*
         * Arithmetic operation with complex
         */
        .def("__add__", L_OPC<STD_ADD<>, complex_t>, NB_OP())
        .def("__radd__", L_OPC<STD_ADD<>, complex_t>, NB_OP())
        .def("__sub__", L_OPC<STD_SUB<>, complex_t>, NB_OP())
        .def("__rsub__", R_OPC<&APyFixedArray::rsubc, complex_t>, NB_OP())
        .def("__mul__", L_OPC<STD_MUL<>, complex_t>, NB_OP())
        .def("__rmul__", L_OPC<STD_MUL<>, complex_t>, NB_OP())
        .def("__truediv__", L_OPC<STD_DIV<>, complex_t>, NB_OP())
        .def("__rtruediv__", R_OPC<&APyFixedArray::rdivc, complex_t>, NB_OP())

        /*
         * Arithmetic operations with APyCFixedArray
         */
        .def(
            "__add__",
            [](const APyFixedArray& a, const APyCFixedArray& b) { return a + b; },
            NB_OP()
        )
        .def(
            "__radd__",
            [](const APyFixedArray& a, const APyCFixedArray& b) { return a + b; },
            NB_OP()
        )
        .def(
            "__sub__",
            [](const APyFixedArray& a, const APyCFixedArray& b) { return a - b; },
            NB_OP()
        )
        .def(
            "__rsub__",
            [](const APyFixedArray& a, const APyCFixedArray& b) {
                return b - APyCFixedArray(a);
            },
            NB_OP()
        )
        .def(
            "__mul__",
            [](const APyFixedArray& a, const APyCFixedArray& b) { return b * a; },
            NB_OP()
        )
        .def(
            "__rmul__",
            [](const APyFixedArray& a, const APyCFixedArray& b) { return b * a; },
            NB_OP()
        )
        .def(
            "__truediv__",
            [](const APyFixedArray& a, const APyCFixedArray& b) { return a / b; },
            NB_OP()
        )
        .def(
            "__rtruediv__",
            [](const APyFixedArray& a, const APyCFixedArray& b) { return b / a; },
            NB_OP()
        )

        /*
         * Arithmetic operations with integers
         */
        .def("__add__", L_OP<STD_ADD<>, nb::int_>, NB_OP())
        .def("__radd__", L_OP<STD_ADD<>, nb::int_>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, nb::int_>, NB_OP())
        .def("__rsub__", R_OP<&APyFixedArray::rsub, nb::int_>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, nb::int_>, NB_OP())
        .def("__rmul__", L_OP<STD_MUL<>, nb::int_>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, nb::int_>, NB_OP())
        .def("__rtruediv__", R_OP<&APyFixedArray::rdiv, nb::int_>, NB_OP())

        .def("__eq__", L_OP<std::equal_to<>, nb::int_>, CMP("__eq__", "int"))
        .def("__ne__", L_OP<std::not_equal_to<>, nb::int_>, CMP("__ne__", "int"))
        .def("__lt__", L_OP<std::less<>, nb::int_>, CMP("__lt__", "int"))
        .def("__le__", L_OP<std::less_equal<>, nb::int_>, CMP("__le__", "int"))
        .def("__gt__", L_OP<std::greater<>, nb::int_>, CMP("__gt__", "int"))
        .def("__ge__", L_OP<std::greater_equal<>, nb::int_>, CMP("__ge__", "int"))

        /*
         * Arithmetic operation with floats
         */
        .def("__add__", L_OP<STD_ADD<>, double>, NB_OP())
        .def("__radd__", L_OP<STD_ADD<>, double>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, double>, NB_OP())
        .def("__rsub__", R_OP<&APyFixedArray::rsub, double>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, double>, NB_OP())
        .def("__rmul__", L_OP<STD_MUL<>, double>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, double>, NB_OP())
        .def("__rtruediv__", R_OP<&APyFixedArray::rdiv, double>, NB_OP())

        .def("__eq__", L_OP<std::equal_to<>, double>, CMP("__eq__", "float"))
        .def("__ne__", L_OP<std::not_equal_to<>, double>, CMP("__ne__", "float"))
        .def("__lt__", L_OP<std::less<>, double>, CMP("__lt__", "float"))
        .def("__le__", L_OP<std::less_equal<>, double>, CMP("__le__", "float"))
        .def("__gt__", L_OP<std::greater<>, double>, CMP("__gt__", "float"))
        .def("__ge__", L_OP<std::greater_equal<>, double>, CMP("__ge__", "float"))

        /*
         * Logic operations
         */
        .def(~nb::self)

        /*
         * Properties
         */
        .def_prop_ro("bits", &APyFixedArray::bits, R"pbdoc(
            Total number of bits.

            Returns
            -------
            :class:`int`
            )pbdoc")

        .def_prop_ro("int_bits", &APyFixedArray::int_bits, R"pbdoc(
            Number of integer bits.

            Returns
            -------
            :class:`int`
            )pbdoc")

        .def_prop_ro("frac_bits", &APyFixedArray::frac_bits, R"pbdoc(
            Number of fractional bits.

            Returns
            -------
            :class:`int`
            )pbdoc")

        .def_prop_ro("shape", &APyFixedArray::python_get_shape, R"pbdoc(
            The shape of the array.

            Returns
            -------
            :class:`tuple` of :class:`int`
            )pbdoc")

        .def_prop_ro("ndim", &APyFixedArray::ndim, R"pbdoc(
            Number of dimensions in the array.

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro(
            "T", [](const APyFixedArray& self) { return self.transpose(); }, R"pbdoc(
            The transposition of the array.

            Equivalent to calling :func:`transpose`.

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc"
        )
        /*
         * Get real and imaginary part
         */
        .def_prop_ro("real", &APyFixedArray::python_copy, R"pbdoc(
            Real part.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc")
        .def_prop_ro("imag", &APyFixedArray::same_zeros, R"pbdoc(
            Imaginary part.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc")
        .def_prop_ro(
            "trailing_zeros",
            &APyFixedArray::trailing_zeros,
            nb::rv_policy::take_ownership,
            nb::sig("def trailing_zeros(self) -> NDArray[numpy.uint64]"),
            R"pbdoc(
            Number of trailing zeros.

            .. versionadded:: 0.5

            Returns
            -------
            Array of :class:`int`
            )pbdoc"
        )
        .def_prop_ro(
            "leading_zeros",
            &APyFixedArray::leading_zeros,
            nb::rv_policy::take_ownership,
            nb::sig("def leading_zeros(self) -> NDArray[numpy.uint64]"),
            R"pbdoc(
            Number of leading zeros.

            .. versionadded:: 0.5

            Returns
            -------
            Array of :class:`int`
            )pbdoc"
        )
        .def_prop_ro(
            "leading_ones",
            &APyFixedArray::leading_ones,
            nb::rv_policy::take_ownership,
            nb::sig("def leading_ones(self) -> NDArray[numpy.uint64]"),
            R"pbdoc(
            Number of leading ones.

            .. versionadded:: 0.5

            Returns
            -------
            Array of :class:`int`
            )pbdoc"
        )
        .def_prop_ro(
            "leading_signs",
            &APyFixedArray::leading_signs,
            nb::rv_policy::take_ownership,
            nb::sig("def leading_signs(self) -> NDArray[numpy.uint64]"),
            R"pbdoc(
            Number of leading sign-bits.

            That is, the number of bits that is identical to the most significant bit.

            .. versionadded:: 0.5

            Returns
            -------
            Array of :class:`int`
            )pbdoc"
        )
        .def_prop_ro(
            "is_zero",
            &APyFixedArray::is_zero,
            nb::rv_policy::take_ownership,
            nb::sig("def is_zero(self) -> NDArray[numpy.bool]"),
            R"pbdoc(
            True if value equals zero, false otherwise.

            .. versionadded:: 0.5

            Returns
            -------
            Array of :class:`bool`
            )pbdoc"
        )
        /*.def_prop_ro(
            "leading_fractional_zeros", &APyFixedArray::leading_fractional_zeros,
        R"pbdoc( Number of leading zeros after the binary fixed-point.

            .. versionadded:: 0.5

            Returns
            -------
            Array of :class:`int`
            )pbdoc"
        )*/

        /*
         * Methods
         */
        .def(
            "to_numpy",
            &APyFixedArray::to_numpy,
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
            &APyFixedArray::to_bits,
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
            >>> from apytypes import fx
            >>> a = fx([2, 3, 4, 5], int_bits=5, frac_bits=1)
            >>> a
            APyFixedArray([ 4,  6,  8, 10], int_bits=5, frac_bits=1)
            >>> a.to_bits()
            [4, 6, 8, 10]
            >>> a.to_bits(numpy=True)
            array([ 4,  6,  8, 10], dtype=uint8)

            Returns
            -------
            :class:`list` of :class:`int` or :class:`numpy.ndarray`
            )pbdoc"
        )
        .def(
            "_to_signed_bits",
            &APyFixedArray::to_signed_bits,
            R"pbdoc(
            Return the underlying bit representations as signed integers.

            Returns
            -------
            :class:`list`
            )pbdoc"
        )

        .def("reshape", &APyFixedArray::python_reshape, nb::arg("new_shape"), R"pbdoc(
            Reshape the APyFixedArray to the specified shape without changing its data.

            Parameters
            ----------
            new_shape : :class:`int` or :class:`tuple` of :class:`int`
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
            >>> from apytypes import fx
            >>> a = fx([2, 3, 4, 5], int_bits=5, frac_bits=1)
            >>> a
            APyFixedArray([ 4,  6,  8, 10], int_bits=5, frac_bits=1)

            >>> a.reshape((2, 2))
            APyFixedArray([[ 4,  6],
                           [ 8, 10]], int_bits=5, frac_bits=1)

            >>> a.reshape((4, 1))
            APyFixedArray([[ 4],
                           [ 6],
                           [ 8],
                           [10]], int_bits=5, frac_bits=1)

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc")

        .def("flatten", &APyFixedArray::flatten, R"pbdoc(
            Return a copy of the array collapsed into one dimension.

            Examples
            --------
            >>> from apytypes import fx
            >>> a = fx([[2, 3],
            ...         [4, 5]], int_bits=5, frac_bits=1)
            >>> a
            APyFixedArray([[ 4,  6],
                           [ 8, 10]], int_bits=5, frac_bits=1)

            >>> a.flatten()
            APyFixedArray([ 4,  6,  8, 10], int_bits=5, frac_bits=1)

            Returns
            -------
            :class:`APyFixedArray`
        )pbdoc")

        .def("ravel", &APyFixedArray::ravel, R"pbdoc(
            Return a copy of the array collapsed into one dimension. Same as flatten
            with current memory-copy model.

            Examples
            --------
            >>> from apytypes import fx
            >>> a = fx([[2, 3],
            ...         [4, 5]], int_bits=5, frac_bits=1)
            >>> a
            APyFixedArray([[ 4,  6],
                           [ 8, 10]], int_bits=5, frac_bits=1)

            >>> a.ravel()
            APyFixedArray([ 4,  6,  8, 10], int_bits=5, frac_bits=1)

            Returns
            -------
            :class:`APyFixedArray`
        )pbdoc")

        .def("is_identical", &APyFixedArray::is_identical, nb::arg("other"), R"pbdoc(
            Test if two :class:`APyFixedArray` objects are identical.

            Two :class:`APyFixedArray` objects are considered identical if, and only if

            - They represent exactly the same tensor shape
            - They store the exact same fixed-point values in all tensor elements
            - They have the exact same bit specification (`bits`, `int_bits`, and
              `frac_bits` are all equal)

            Returns
            -------
            :class:`bool`

            )pbdoc")
        .def(
            "swapaxes",
            &APyFixedArray::swapaxes,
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
            >>> a = apy.fx([[1, 2, 3]], int_bits=5, frac_bits=0)
            >>> a
            APyFixedArray([[1, 2, 3]], int_bits=5, frac_bits=0)
            >>> a.swapaxes(0,1)
            APyFixedArray([[1],
                           [2],
                           [3]], int_bits=5, frac_bits=0)

            >>> b = apy.fx(
            ...     [[[0, 1], [2, 3]], [[4, 5], [6, 7]]],
            ...     int_bits=5,
            ...     frac_bits=0
            ... )
            >>> b
            APyFixedArray([[[0, 1],
                            [2, 3]],
            <BLANKLINE>
                           [[4, 5],
                            [6, 7]]], int_bits=5, frac_bits=0)
            >>> b.swapaxes(0,2)
            APyFixedArray([[[0, 4],
                            [2, 6]],
            <BLANKLINE>
                           [[1, 5],
                            [3, 7]]], int_bits=5, frac_bits=0)

            Returns
            -------
            a_swapped : :class:`APyFixedArray`
                Copy of `a` with axes swapped
        )pbdoc"
        )
        .def(
            "transpose",
            &APyFixedArray::transpose,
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
            >>> a = apy.fx(
            ...     [[1.0, 2.0, 3.0],
            ...      [4.0, 5.0, 6.0]],
            ...     int_bits=5,
            ...     frac_bits=0
            ... )
            >>> a
            APyFixedArray([[1, 2, 3],
                           [4, 5, 6]], int_bits=5, frac_bits=0)
            >>> a.transpose()
            APyFixedArray([[1, 4],
                           [2, 5],
                           [3, 6]], int_bits=5, frac_bits=0)

            >>> b = apy.ones((1, 2, 3), int_bits=5, frac_bits=0)
            >>> b.transpose((1, 0, 2)).shape
            (2, 1, 3)
            >>> b.transpose((-2, -3, -1)).shape
            (2, 1, 3)

            Returns
            -------
            :class:`APyFixedArray`
                `a` with its axes permuted.
            )pbdoc"
        )
        .def(
            "cast",
            [](const APyFixedArray& self,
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
            Change format of the fixed-point array.

            This is the primary method for performing quantization and
            overflowing/saturation when dealing with APyTypes fixed-point arrays.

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

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc"
        )
        .def(
            "broadcast_to",
            &APyFixedArray::broadcast_to_python,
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
            :class:`APyFixedArray`

            )pbdoc"
        )
        .def(
            "convolve",
            &APyFixedArray::convolve,
            nb::arg("other"),
            nb::arg("mode") = ConvolutionMode::FULL,
            R"pbdoc(
            Return the discrete linear convolution with another one-dimensional array.

            Requires that ``ndim = 1`` for both `self` and `other`.

            Parameters
            ----------
            other : :class:`APyFixedArray`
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
            convolved : :class:`APyFixedArray`
                The convolved array.

            )pbdoc"
        )
        .def(
            "convolve",
            [](const APyFixedArray& self,
               const APyFixedArray& other,
               const std::string& mode) {
                return self.convolve(other, get_conv_mode(mode));
            },
            nb::arg("other"),
            nb::arg("mode") = "full"
        )

        .def(
            "squeeze",
            &APyFixedArray::squeeze,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Remove axes of size one at the specified axis/axes.

            If no axis is given, remove all dimensions with size one.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axes to squeeze, a given axis with a size other than one will result
                in an error. No given axes  will be remove all dimensions of size one.

            Returns
            -------
            :class:`APyFixedArray`

            Raises
            ------
            :class:`ValueError`
                If given an axis of a size other than one a ValueError will be thrown.
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.

            )pbdoc"
        )

        .def(
            "sum",
            &APyFixedArray::sum,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the sum of the elements along specified axis/axes.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis/axes to summate across. Will summate the whole array if no int
                or tuple is specified.

            Examples
            --------
            >>> import apytypes as apy
            >>> a = apy.APyFixedArray(
            ...     [1, 2, 3, 4, 5, 6],
            ...     int_bits=10,
            ...     frac_bits=0
            ... )
            >>> a.sum()
            APyFixed(21, int_bits=13, frac_bits=0)

            Returns
            -------
            :class:`APyFixedArray` or :class:`APyFixed`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def(
            "cumsum",
            &APyFixedArray::cumsum,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the cumulative sum of the elements along a given axes.

            Parameters
            ----------
            axis : :class:`int`, optional
                The axes to summate across. If not given an axis it will return the
                cumulative sum of the flattened array.

            Examples
            --------
            >>> from apytypes import fx
            >>> a = fx([[1, 2, 3], [4, 5, 6]], int_bits=10, frac_bits=0)
            >>> a
            APyFixedArray([[1, 2, 3],
                           [4, 5, 6]], int_bits=10, frac_bits=0)

            >>> a.cumsum()
            APyFixedArray([ 1,  3,  6, 10, 15, 21], int_bits=13, frac_bits=0)

            >>> a.cumsum(0)
            APyFixedArray([[1, 2, 3],
                           [5, 7, 9]], int_bits=11, frac_bits=0)

            >>> a.cumsum(1)
            APyFixedArray([[ 1,  3,  6],
                           [ 4,  9, 15]], int_bits=12, frac_bits=0)

            Returns
            -------
            :class:`APyFixedArray`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def(
            "nansum",
            &APyFixedArray::sum,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the sum of the elements along specified axis/axes treating NaN as 0.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis/axes to summate across. Will summate the whole array if no int
                or tuple is specified.

            Returns
            -------
            :class:`APyFixedArray` or :class:`APyFixed`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.

            )pbdoc"
        )

        .def(
            "nancumsum",
            &APyFixedArray::cumsum,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the cumulative sum of the elements along a given axis treating NaN as
            0.

            Parameters
            ----------
            axis : :class:`int`, optional
                The axis to summate across. If not given an axis it will return the
                cumulative sum of the flattened array.

            Returns
            -------
            :class:`APyFixedArray`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.

            )pbdoc"
        )

        .def(
            "max",
            &APyFixedArray::max,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the maximum value from an array or the maximum values along an axis.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis to get the maximum along.

            Examples
            --------
            >>> from apytypes import fx
            >>> a = fx([[1, 2, 3], [4, 5, 6]], int_bits=10, frac_bits=0)
            >>> a
            APyFixedArray([[1, 2, 3],
                           [4, 5, 6]], int_bits=10, frac_bits=0)

            >>> a.max()
            APyFixed(6, int_bits=10, frac_bits=0)

            >>> a.max(0)
            APyFixedArray([4, 5, 6], int_bits=10, frac_bits=0)

            >>> a.max(1)
            APyFixedArray([3, 6], int_bits=10, frac_bits=0)

            Returns
            -------
            :class:`APyFixedArray` or :class:`APyFixed`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def(
            "min",
            &APyFixedArray::min,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the minimum value from an array or the minimum values along an axis.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis to get the minimum along.

            Examples
            --------
            >>> from apytypes import fx
            >>> a = fx([[1, 2, 3], [4, 5, 6]], int_bits=10, frac_bits=0)
            >>> a
            APyFixedArray([[1, 2, 3],
                           [4, 5, 6]], int_bits=10, frac_bits=0)

            >>> a.min()
            APyFixed(1, int_bits=10, frac_bits=0)

            >>> a.min(0)
            APyFixedArray([1, 2, 3], int_bits=10, frac_bits=0)

            >>> a.min(1)
            APyFixedArray([1, 4], int_bits=10, frac_bits=0)

            Returns
            -------
            :class:`APyFixedArray` or :class:`APyFixed`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def(
            "nanmax",
            &APyFixedArray::max,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the maximum value from an array or the maximum values along an axis,
            ignoring NaN.

            Issues a warning when encountering an all-nan slice or axis.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis to get the maximum along.

            Returns
            -------
            :class:`APyFixedArray` or :class:`APyFixed`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def(
            "nanmin",
            &APyFixedArray::min,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the minimum value from an array or the minimum values along an axis,
            ignoring NaN.

            Issues a warning when encountering an all-nan slice or axis.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis to get the minimum along.

            Returns
            -------
            :class:`APyFixedArray` or :class:`APyFixed`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def(
            "prod",
            &APyFixedArray::prod,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the product of the elements along specified axis/axes.

            The number of integer bits of the product is :math:`\texttt{int\_bits}_{\texttt{result}} = N \times (\texttt{int\_bits} - 1) + 2`
            where :math:`N` is the number of elements in the product.

            Parameters
            ----------
            axis : :class:`tuple`, int, optional
                The axis/axes to calculate the product across. If not given an axis it
                will return the product of the flattened array.

            Examples
            --------
            >>> import apytypes as apy
            >>> a = apy.APyFixedArray(
            ...     [1, 2, 3, 4, 5, 6],
            ...     int_bits=10,
            ...     frac_bits=0
            ... )
            >>> a.prod()
            APyFixed(720, int_bits=56, frac_bits=0)

            Returns
            -------
            :class:`APyFixedArray` or :class:`APyFixed`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def(
            "cumprod",
            &APyFixedArray::cumprod,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the cumulative product of the elements along a given axes.

            The number of bits of the cumulative product is calculated as :math:`\texttt{int\_bits}_{\texttt{result}} = \max\{N \times (\texttt{int\_bits} - 1) + 2, \texttt{int\_bits}\}` and
            :math:`\texttt{frac\_bits}_{\texttt{result}} = \max\{N \times \texttt{frac\_bits}, \texttt{frac\_bits}\}`
            where :math:`N` is the number of elements in the product.

            Parameters
            ----------
            axis : :class:`int`, optional
                The axes to calculate the product across. If not given an axis it will
                return the cumulative product of the flattened array.

            Examples
            --------
            >>> from apytypes import fx
            >>> a = fx([[1, 2, 3], [4, 5, 6]], int_bits=10, frac_bits=0)
            >>> a
            APyFixedArray([[1, 2, 3],
                           [4, 5, 6]], int_bits=10, frac_bits=0)

            >>> a.cumprod()
            APyFixedArray([  1,   2,   6,  24, 120, 720], int_bits=56, frac_bits=0)

            >>> a.cumprod(0)
            APyFixedArray([[ 1,  2,  3],
                           [ 4, 10, 18]], int_bits=20, frac_bits=0)

            >>> a.cumprod(1)
            APyFixedArray([[  1,   2,   6],
                           [  4,  20, 120]], int_bits=29, frac_bits=0)

            Returns
            -------
            :class:`APyFixedArray`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def(
            "nanprod",
            &APyFixedArray::prod,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
                Return the product of the elements along a given axis treating NaN as 0.

                Parameters
                ----------
                axis : :class:`int`, optional
                    The axis to calculate the product across. If not given an axis it
                    will return the product of the flattened array.

                Returns
                -------
                :class:`APyFixedArray` or :class:`APyFixed`

                Raises
                ------
                :class:`IndexError`
                    If a specified axis is outside of the existing number of dimensions
                    for the array.
            )pbdoc"
        )
        .def(
            "nancumprod",
            &APyFixedArray::cumprod,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
                Return the cumulative product of the elements along a given axis
                treating NaN as 0.

                Parameters
                ----------
                axis : :class:`int`, optional
                    The axis to calculate the product across. If not given an axis it
                    will return the cumulative product of the flattened array.

                Returns
                -------
                :class:`APyFixedArray`

                Raises
                ------
                :class:`IndexError`
                    If a specified axis is outside of the existing number of dimensions
                    for the array.

            )pbdoc"
        )
        .def(
            "outer",
            &APyFixedArray::outer_product,
            nb::arg("rhs"),
            R"pbdoc(
            Compute the outer product between `self` and `rhs`.

            The outer product of 1-D arrays `a` and `b` of length :code:`M` and
            :code:`N`, respectively, is

            .. code-block:: python

                [[   a_0*b_0,     a_0*b_1,   ...     a_0*b_{N-1}   ],
                 [   a_1*b_0,        .                    .        ],
                 [      .                     .           .        ],
                 [ a_{M-1}*b_0,     ...      ...   a_{M-1}*b_{N-1} ]]

            .. versionadded:: 0.5

            Parameters
            ----------
            rhs : :class:`APyFixedArray`
                Second 1-D input vector to outer product.

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc"
        )

        /*
         * Static methods
         */
        .def_static(
            "from_float",
            [](const nb::typed<nb::iterable, nb::any>& number_seq,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec,
               std::optional<OverflowMode> overflow_mode) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyFixedArray::from_numbers(
                    number_seq,
                    int_bits,
                    frac_bits,
                    bits,
                    overflow_mode.value_or(get_fixed_conversion_overflow_mode())
                );
            },
            nb::arg("number_seq"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("overflow_mode") = nb::none(),
            R"pbdoc(
            Create an :class:`APyFixedArray` from iterable sequence of numbers.

            The input is rounded to nearest, ties away from zero
            (:class:`QuantizationMode.RND_INF`), before handling overflow.
            Specify two of `bits`, `int_bits`, `frac_bits`, or supply `spec`.

            Using NumPy arrays as input is in general faster than e.g. lists.

            Parameters
            ----------
            number_seq : :class:`~collections.abc.Iterable` of numbers.
                Values to initialize from. The tensor shape will be taken from the
                sequence shape.
            int_bits : :class:`int`, optional
                Number of integer bits in the created fixed-point tensor.
            frac_bits : :class:`int`, optional
                Number of fractional bits in the created fixed-point tensor.
            bits : :class:`int`, optional
                Total number of bits in the created fixed-point tensor.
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
            >>> a = apy.APyFixedArray.from_float(
            ...         [1.0, 1.25, 1.49], int_bits=2, frac_bits=2
            ... )
            >>> a
            APyFixedArray([4, 5, 6], int_bits=2, frac_bits=2)

            >>> b = apy.APyFixedArray.from_float(
            ...     [
            ...         [1.0, 2.0, 3.0],
            ...         [4.0, 5.0, 6.0],
            ...     ],
            ...     int_bits=5,
            ...     frac_bits=0
            ... )
            >>> b
            APyFixedArray([[1, 2, 3],
                           [4, 5, 6]], int_bits=5, frac_bits=0)


            Returns
            -------
            :class:`APyFixedArray`

            See Also
            --------
            fx
            )pbdoc"
        )
        .def_static(
            "from_array",
            [](const nb::typed<nb::handle, nb::ndarray<nb::c_contig>>& input,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec,
               std::optional<OverflowMode> overflow_mode) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                nb::ndarray<nb::c_contig> ndarray;
                if (!try_float_ndarray(input, ndarray)) {
                    throw nb::next_overload();
                }
                return APyFixedArray::from_array(
                    ndarray,
                    int_bits,
                    frac_bits,
                    bits,
                    overflow_mode.value_or(get_fixed_conversion_overflow_mode())
                );
            },
            nb::arg("ndarray"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("overflow_mode") = nb::none(),
            R"pbdoc(
            Create an :class:`APyFixedArray` object from an ndarray.

            NumPy inputs include :class:`numpy.float16` and arrays with the
            :code:`ml_dtypes.bfloat16` dtype.

            The input is rounded to nearest, ties away from zero
            (:class:`QuantizationMode.RND_INF`), before handling overflow.
            Specify two of `bits`, `int_bits`, `frac_bits`, or supply `spec`.

            .. hint:: Using NumPy arrays as input is in general faster than e.g. lists.

            Parameters
            ----------
            ndarray : ndarray
                Values to initialize from. The tensor shape will be taken from the
                ndarray shape.
            int_bits : :class:`int`, optional
                Number of integer bits in the created fixed-point tensor.
            frac_bits : :class:`int`, optional
                Number of fractional bits in the created fixed-point tensor.
            bits : :class:`int`, optional
                Total number of bits in the created fixed-point tensor.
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
            >>> import numpy as np
            >>> a = apy.APyFixedArray.from_array(
            ...     np.array([
            ...         [1.0, 2.0, 3.0],
            ...         [4.0, 5.0, 6.0],
            ...     ]),
            ...     int_bits=10,
            ...     frac_bits=0
            ... )
            >>> a
            APyFixedArray([[1, 2, 3],
                           [4, 5, 6]], int_bits=10, frac_bits=0)

            Returns
            -------
            :class:`APyFixedArray`

            See Also
            --------
            fx

            )pbdoc"
        )
        .def_static(
            "empty",
            [](const PyShapeParam_t& shape,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyFixedArray::empty(shape, int_bits, frac_bits, bits);
            },
            nb::arg("shape"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Return a new array of the given shape and format with uninitialized elements.

            The arguments are the same as for :meth:`APyFixedArray.zeros`. Assign each
            element before reading it. Use :meth:`APyFixedArray.zeros` if you need zeros.

            .. versionadded:: 0.6
            )pbdoc"
        )
        .def_static(
            "zeros",
            [](const PyShapeParam_t& shape,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyFixedArray::zeros(shape, int_bits, frac_bits, bits);
            },
            nb::arg("shape"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Initialize an array with zeros.

            Parameters
            ----------
            shape : :class:`tuple`
                Shape of the array.
            int_bits : :class:`int`, optional
                Number of integer bits.
            frac_bits : :class:`int`, optional
                Number of fractional bits.
            bits : :class:`int`, optional
                Total number of bits.
            spec : fixed-point scalar or array, optional
                Use its bit-specifiers as the array format. Real and complex types are
                both accepted; only bit-specifiers are used.

                .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFixedArray`
                An array initialized with zeros.
            )pbdoc"
        )
        .def_static(
            "ones",
            [](const PyShapeParam_t& shape,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyFixedArray::ones(shape, int_bits, frac_bits, bits);
            },
            nb::arg("shape"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Initialize an array with ones.

            Parameters
            ----------
            shape : :class:`tuple`
                Shape of the array.
            int_bits : :class:`int`, optional
                Number of integer bits.
            frac_bits : :class:`int`, optional
                Number of fractional bits.
            bits : :class:`int`, optional
                Total number of bits.
            spec : fixed-point scalar or array, optional
                Use its bit-specifiers as the array format. Real and complex types are
                both accepted; only bit-specifiers are used.

                .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFixedArray`
                An array initialized with ones.
            )pbdoc"
        )
        .def_static(
            "eye",
            [](const nb::int_& n,
               std::optional<nb::int_> m,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyFixedArray::eye(n, m, int_bits, frac_bits, bits);
            },
            nb::arg("n"),
            nb::arg("m") = nb::none(),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Initialize an array with ones on the diagonal.

            Parameters
            ----------
            n : :class:`int`
                Number of rows.
            m : :class:`int`, optional
                Number of columns.
            int_bits : :class:`int`, optional
                Number of integer bits.
            frac_bits : :class:`int`, optional
                Number of fractional bits.
            bits : :class:`int`, optional
                Total number of bits.
            spec : fixed-point scalar or array, optional
                Use its bit-specifiers as the array format. Real and complex types are
                both accepted; only bit-specifiers are used.

                .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFixedArray`
                An array with ones on the diagonal.
            )pbdoc"
        )
        .def_static(
            "identity",
            [](const nb::int_& n,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyFixedArray::identity(n, int_bits, frac_bits, bits);
            },
            nb::arg("n"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Initialize an identity matrix with ones on the diagonal.

            Parameters
            ----------
            n : :class:`int`
                Number of rows (and columns) in *n* x *n* output.
            int_bits : :class:`int`, optional
                Number of integer bits.
            frac_bits : :class:`int`, optional
                Number of fractional bits.
            bits : :class:`int`, optional
                Total number of bits.
            spec : fixed-point scalar or array, optional
                Use its bit-specifiers as the array format. Real and complex types are
                both accepted; only bit-specifiers are used.

                .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFixedArray`
                An identity matrix with ones on the diagonal.
            )pbdoc"
        )
        .def_static(
            "full",
            &APyFixedArray::full,
            nb::arg("shape"),
            nb::arg("fill_value"),
            R"pbdoc(
            Initialize an array with the specified value.

            Parameters
            ----------
            shape : :class:`tuple`
                Shape of the array.
            fill_value : :class:`APyFixed`
                Value to fill the array.

            Returns
            -------
            :class:`APyFixedArray`
                An array filled with the specified value.
            )pbdoc"
        )
        .def_static(
            "_arange",
            [](const nb::object& start,
               const nb::object& stop,
               const nb::object& step,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyFixedArray::arange(
                    start, stop, step, int_bits, frac_bits, bits
                );
            },
            nb::arg("start"),
            nb::arg("stop"),
            nb::arg("step"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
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
            int_bits : :class:`int`, optional
                Number of integer bits.
            frac_bits : :class:`int`, optional
                Number of fractional bits.
            bits : :class:`int`, optional
                Total number of bits.
            spec : fixed-point scalar or array, optional
                Use its bit-specifiers as the output format. Real and complex types are
                both accepted; only bit-specifiers are used.

                .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc"
        )
        .def_static(
            "_fullrange",
            [](const nb::object& start,
               const nb::object& stop,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyFixedArray::fullrange(start, stop, int_bits, frac_bits, bits);
            },
            nb::arg("start"),
            nb::arg("stop"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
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
            int_bits : :class:`int`, optional
                Number of integer bits.
            frac_bits : :class:`int`, optional
                Number of fractional bits.
            bits : :class:`int`, optional
                Total number of bits.
            spec : fixed-point scalar or array, optional
                Use its bit-specifiers as the output format. Real and complex types are
                both accepted; only bit-specifiers are used.

                .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc"
        )
        .def_static(
            "_meshgrid",
            &APyFixedArray::meshgrid,
            nb::arg("arrays"),
            nb::arg("indexing") = "xy",
            R"pbdoc(
            Create a list of coordinate arrays based on several coordinate vectors (1-D arrays).
            The input vectors must all have the same bit specifiers.

            .. versionadded:: 0.4

            Parameters
            ----------
            arrays : :class:`APyFixedArray`
                The coordinate vectors (1-D arrays).
            indexing : {"xy", "ij"}, default: "xy"
                The indexing mode to use for the meshgrid. "xy" is the standard Cartesian indexing,
                while "ij" is the matrix indexing.

            Returns
            -------
            result : list of :class:`APyFixedArray`
                List of 2-D arrays representing the meshgrid.

            Examples
            --------
            >>> import apytypes as apy
            >>> x = apy.fx(range(3), int_bits=5, frac_bits=0)
            >>> y = apy.fx(range(4, 7), int_bits=5, frac_bits=0)
            >>> xx, yy = apy.meshgrid(x, y)
            >>> xx
            APyFixedArray([[0, 1, 2],
                           [0, 1, 2],
                           [0, 1, 2]], int_bits=5, frac_bits=0)
            >>> yy
            APyFixedArray([[4, 4, 4],
                           [5, 5, 5],
                           [6, 6, 6]], int_bits=5, frac_bits=0)
            )pbdoc"
        )
        .def_static(
            "_nextafter", &APyFixedArray::nextafter, nb::arg("x1"), nb::arg("x2")
        )

        /*
         * Dunder methods
         */
        .def(
            "__matmul__",
            [](const APyFixedArray& self, const APyFixedArray& rhs)
                -> std::variant<APyFixedArray, APyFixed> { return self.matmul(rhs); },
            nb::arg("rhs")
        )
        .def(
            "__matmul__",
            [](const APyFixedArray& self,
               const APyCFixedArray& rhs) -> std::variant<APyCFixedArray, APyCFixed> {
                return rhs.rmatmul(self);
            },
            nb::arg("rhs"),
            R"pbdoc(
            Perform matrix multiplication with the right operand.

            .. versionadded:: 0.6
                Support for :class:`APyCFixedArray` as the right operand.
            )pbdoc"
        )
        .def("__repr__", &APyFixedArray::repr)
        .def("__abs__", &APyFixedArray::abs)
        .def(
            "next_up",
            &APyFixedArray::next_up,
            R"pbdoc(
            Return the next representable value of each element in the same format.

            The word length is not increased. Elements at the maximum representable
            value remain unchanged: the operation saturates instead of wrapping.

            .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc"
        )
        .def(
            "next_down",
            &APyFixedArray::next_down,
            R"pbdoc(
            Return the previous representable value of each element in the same format.

            The word length is not increased. Elements at the minimum representable
            value remain unchanged: the operation saturates instead of wrapping.

            .. versionadded:: 0.6

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc"
        )
        .def("__str__", &APyFixedArray::to_string, nb::arg("base") = 10)

        // Iteration and friends
        .def("__getitem__", &APyFixedArray::get_item, nb::arg("key"))
        .def(
            "__setitem__",
            &APyFixedArray::set_item,
            nb::arg("key"),
            nb::arg("val"),
            R"pbdoc(
            Assign a value to the selected elements.

            .. versionadded:: 0.6
                Direct assignment of Python integers and floats.
            )pbdoc"
        )
        .def("__len__", &APyFixedArray::size)
        .def(
            "__iter__",
            [](nb::iterable array) {
                return APyFixedArrayIterator(
                    nb::cast<const APyFixedArray&>(array), array
                );
            }
        )
        .def(
            "__array__",
            &APyFixedArray::to_numpy,
            nb::arg("dtype") = nb::none(),
            nb::arg("copy") = nb::none()
        )

        ;

    bind_ndarray_arithmetic<APyFixedArray, APyCFixedArray>(cls);
    bind_array_bitwise(cls);
    bind_logical_reductions(cls);

    nb::class_<APyFixedArrayIterator>(m, "APyFixedArrayIterator")
        .def(
            "__iter__",
            [](APyFixedArrayIterator& it) -> APyFixedArrayIterator& { return it; }
        )
        .def("__next__", &APyFixedArrayIterator::next);
}
