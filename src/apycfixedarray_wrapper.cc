#include "apycfixed.h"
#include "apycfixedarray.h"
#include "apycfixedarray_iterator.h"
#include "apyfixed.h"
#include "apyfixedarray.h"
#include "float16_ndarray.h"
#include "nanobind_util.h"

#include <nanobind/nanobind.h>
#include <nanobind/operators.h>
#include <nanobind/stl/complex.h>
#include <nanobind/stl/optional.h>

#include <new>

namespace nb = nanobind;

#include <type_traits>

/*
 * Bind a Python L-operator (e.g., `__mul__`). This bind *never* tries to promote `rhs`
 * into an `APyCFixedArray` nor `APyCFixed` before call. Using this binding requires an
 * *exact* function match.
 */
template <typename L_FUNC, typename R_TYPE>
static auto L_OP(const APyCFixedArray& lhs, const R_TYPE& rhs)
    -> decltype(L_FUNC()(lhs, rhs))
{
    return L_FUNC()(lhs, rhs);
}

/*
 * Bind a Python L-operator (e.g., `__sub__`). This bind *always* tries to promote `rhs`
 * into a complex-valued `APyCFixedArray` or `APyCFixed` (as appropriate) before making
 * the call.
 */
template <typename L_FUNC, typename R_TYPE>
static auto L_OP_CPLX(const APyCFixedArray& lhs, const R_TYPE& rhs)
    -> decltype(L_FUNC()(lhs, lhs))
{
    if constexpr (is_same_type_v<R_TYPE, std::complex<double>>) {
        auto rhs_cplx = APyCFixed::from_complex(rhs, lhs.int_bits(), lhs.frac_bits());
        return L_FUNC()(lhs, rhs_cplx);
    } else if constexpr (std::is_floating_point_v<R_TYPE>) {
        auto rhs_cplx = APyCFixed::from_double(rhs, lhs.int_bits(), lhs.frac_bits());
        return L_FUNC()(lhs, rhs_cplx);
    } else if constexpr (is_same_type_v<R_TYPE, nb::int_>) {
        auto rhs_cplx = APyCFixed::from_integer(rhs, lhs.int_bits(), lhs.frac_bits());
        return L_FUNC()(lhs, rhs_cplx);
    } else if constexpr (is_same_type_v<R_TYPE, APyFixed>) {
        auto rhs_cplx = APyCFixed::from_apyfixed(rhs, rhs.int_bits(), rhs.frac_bits());
        return L_FUNC()(lhs, rhs_cplx);
    } else if constexpr (is_same_type_v<R_TYPE, APyFixedArray>) {
        APyCFixedArray rhs_cplx(rhs);
        return L_FUNC()(lhs, rhs_cplx);
    } else {
        static_assert(
            always_false_v<R_TYPE>, "Need to add another `L_OP_CPLX` specialization?"
        );
    }
}

/*
 * Bind a Python L-operator (e.g., `__div__`). This bind *always* tries to promote `rhs`
 * into a real-valued `APyFixedArray` or `APyFixed` (as appropriate) before making the
 * call.
 */
template <typename L_FUNC, typename R_TYPE>
static auto L_OP_REAL(const APyCFixedArray& lhs, const R_TYPE& rhs)
    -> decltype(L_FUNC()(lhs, lhs))
{
    if constexpr (is_same_type_v<R_TYPE, double>) {
        auto rhs_real = APyFixed::from_double(rhs, lhs.int_bits(), lhs.frac_bits());
        return L_FUNC()(lhs, rhs_real);
    } else if constexpr (std::is_same_v<R_TYPE, nb::int_>) {
        auto rhs_real = APyFixed::from_integer(rhs, lhs.int_bits(), lhs.frac_bits());
        return L_FUNC()(lhs, rhs_real);
    } else {
        static_assert(
            always_false_v<R_TYPE>, "Need to add another `L_OP_REAL` specialization?"
        );
    }
}

/*
 * Bind a Python R-operator (e.g., `__rmul__`). This bind *never* tries promoting `rhs`
 * before making the call.
 */
template <auto R_FUNC, typename L_TYPE>
static auto R_OP(const APyCFixedArray& rhs, const L_TYPE& lhs) -> APyCFixedArray
{
    return (rhs.*R_FUNC)(lhs);
}

/*
 * Bind a Python R-operator (e.g., `__rmul__`). This bind *always* tries promoting `rhs`
 * into a complex-valued `APyCFixedArray` or `APyCFixed` (as appropriate) before making
 * the call.
 */
template <auto R_FUNC, typename L_TYPE>
static auto R_OP_CPLX(const APyCFixedArray& rhs, const L_TYPE& lhs) -> APyCFixedArray
{
    if constexpr (std::is_same_v<std::complex<double>, L_TYPE>) {
        auto lhs_cplx = APyCFixed::from_complex(lhs, rhs.int_bits(), rhs.frac_bits());
        return (rhs.*R_FUNC)(lhs_cplx);
    } else if constexpr (std::is_floating_point_v<L_TYPE>) {
        auto lhs_cplx = APyCFixed::from_double(lhs, rhs.int_bits(), rhs.frac_bits());
        return (rhs.*R_FUNC)(lhs_cplx);
    } else if constexpr (std::is_same_v<remove_cvref_t<L_TYPE>, APyFixed>) {
        auto lhs_cplx = APyCFixed::from_apyfixed(lhs, lhs.int_bits(), lhs.frac_bits());
        return (rhs.*R_FUNC)(lhs_cplx);
    } else if constexpr (std::is_same_v<remove_cvref_t<L_TYPE>, nb::int_>) {
        auto lhs_cplx = APyCFixed::from_integer(lhs, rhs.int_bits(), rhs.frac_bits());
        return (rhs.*R_FUNC)(lhs_cplx);
    } else {
        static_assert(
            always_false_v<L_TYPE>, "Need to add another `R_OP_CPLX` specialization?"
        );
    }
}

/*
 * Bind a Python R-operator (e.g., `__rmul__`). This bind *always* tries promoting `rhs`
 * into a complex-valued `APyCFixedArray` or `APyCFixed` (as appropriate) before making
 * the call.
 */
template <typename R_FUNC, typename L_TYPE>
static auto R_OP_CPLX(const APyCFixedArray& rhs, const L_TYPE& lhs) -> APyCFixedArray
{
    if constexpr (std::is_same_v<remove_cvref_t<L_TYPE>, APyFixedArray>) {
        return R_FUNC()(APyCFixedArray(lhs), rhs);
    } else {
        static_assert(
            always_false_v<L_TYPE>, "Need to add another `R_OP_CPLX` specialization?"
        );
    }
}

/*
 * Bind a Python R-operator (e.g., `__rdiv__`). This bind *always* tries promoting `rhs`
 * into a real-valued `APyFixedArray` or `APyFixed` (as appropriate) before making the
 * call.
 */
template <auto R_FUNC, typename L_TYPE>
static auto R_OP_REAL(const APyCFixedArray& rhs, const L_TYPE& lhs) -> APyCFixedArray
{
    if constexpr (is_same_type_v<L_TYPE, double>) {
        auto lhs_real = APyFixed::from_double(lhs, rhs.int_bits(), rhs.frac_bits());
        return (rhs.*R_FUNC)(lhs_real);
    } else if constexpr (is_same_type_v<L_TYPE, nb::int_>) {
        auto lhs_real = APyFixed::from_integer(lhs, rhs.int_bits(), rhs.frac_bits());
        return (rhs.*R_FUNC)(lhs_real);
    } else {
        static_assert(
            always_false_v<L_TYPE>, "Need to add another `R_OP_CPLX` specialization?"
        );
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
#define CMP_EQ(RHS_TYPE) CMP("__eq__", RHS_TYPE)
#define CMP_NE(RHS_TYPE) CMP("__ne__", RHS_TYPE)

using cplx_t = std::complex<double>;

void bind_cfixed_array(nb::module_& m)
{
    nb::class_<APyCFixedArray> cls(m, "APyCFixedArray");
    cls

        /*
         * Constructor: construct from a Python sequence of integers
         */
        .def(
            "__init__",
            [](APyCFixedArray* self,
               const nb::typed<nb::iterable, nb::any>& bit_pattern_sequence,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                new (self)
                    APyCFixedArray(bit_pattern_sequence, int_bits, frac_bits, bits);
            },
            nb::arg("bit_pattern_sequence"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Construct an :class:`APyCFixedArray` from bit patterns.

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
            &APyCFixedArray::python_copy,
            R"pbdoc(
            Create a copy of the object.

            .. versionadded:: 0.3
            )pbdoc"
        )
        .def("__copy__", &APyCFixedArray::python_copy)
        .def("__deepcopy__", &APyCFixedArray::python_deepcopy, nb::arg("memo"))

        /*
         * Pickling support
         */
        .def("__getstate__", &APyCFixedArray::python_pickle)
        .def("__setstate__", &APyCFixedArray::python_unpickle)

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

        .def(nb::self == nb::self, CMP_EQ("APyCFixedArray"))
        .def(nb::self != nb::self, CMP_NE("APyCFixedArray"))

        /*
         * Arithmetic operations with `APyCFixed`
         */
        .def("__add__", L_OP<STD_ADD<>, APyCFixed>, NB_OP())
        .def("__radd__", L_OP<STD_ADD<>, APyCFixed>, NB_OP())
        .def("__sub__", L_OP<STD_SUB<>, APyCFixed>, NB_OP())
        .def("__rsub__", R_OP<&APyCFixedArray::rsub, APyCFixed>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, APyCFixed>, NB_OP())
        .def("__rmul__", L_OP<STD_MUL<>, APyCFixed>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, APyCFixed>, NB_OP())
        .def("__rtruediv__", R_OP<&APyCFixedArray::rdiv, APyCFixed>, NB_OP())
        .def("__eq__", L_OP<STD_EQ<>, APyCFixed>, CMP_EQ("APyCFixed"))
        .def("__ne__", L_OP<STD_NE<>, APyCFixed>, CMP_NE("APyCFixed"))

        /*
         * Arithmetic operations with `APyFixed`
         */
        .def("__add__", L_OP_CPLX<STD_ADD<>, APyFixed>, NB_OP())
        .def("__radd__", L_OP_CPLX<STD_ADD<>, APyFixed>, NB_OP())
        .def("__sub__", L_OP_CPLX<STD_SUB<>, APyFixed>, NB_OP())
        .def("__rsub__", R_OP_CPLX<&APyCFixedArray::rsub, APyFixed>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, APyFixed>, NB_OP())
        .def("__rmul__", L_OP<STD_MUL<>, APyFixed>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, APyFixed>, NB_OP())
        .def("__rtruediv__", R_OP<&APyCFixedArray::rdiv_real, APyFixed>, NB_OP())
        .def("__eq__", L_OP_CPLX<STD_EQ<>, APyFixed>, CMP_EQ("APyFixed"))
        .def("__ne__", L_OP_CPLX<STD_NE<>, APyFixed>, CMP_NE("APyFixed"))

        /*
         * Arithmetic operations with `APyFixedArray`
         */
        .def("__add__", L_OP_CPLX<STD_ADD<>, APyFixedArray>, NB_OP())
        .def("__radd__", L_OP_CPLX<STD_ADD<>, APyFixedArray>, NB_OP())
        .def("__sub__", L_OP_CPLX<STD_SUB<>, APyFixedArray>, NB_OP())
        .def("__rsub__", R_OP_CPLX<STD_SUB<>, APyFixedArray>, NB_OP())
        .def("__mul__", L_OP<STD_MUL<>, APyFixedArray>, NB_OP())
        .def("__rmul__", L_OP<STD_MUL<>, APyFixedArray>, NB_OP())
        .def("__truediv__", L_OP<STD_DIV<>, APyFixedArray>, NB_OP())
        .def("__rtruediv__", R_OP_CPLX<STD_DIV<>, APyFixedArray>, NB_OP())
        .def("__eq__", L_OP_CPLX<STD_EQ<>, APyFixedArray>, CMP_EQ("APyFixedArray"))
        .def("__ne__", L_OP_CPLX<STD_NE<>, APyFixedArray>, CMP_NE("APyFixedArray"))

        /*
         * Arithmetic operation with complex
         */
        .def("__add__", L_OP_CPLX<STD_ADD<>, cplx_t>, NB_OP())
        .def("__radd__", L_OP_CPLX<STD_ADD<>, cplx_t>, NB_OP())
        .def("__sub__", L_OP_CPLX<STD_SUB<>, cplx_t>, NB_OP())
        .def("__rsub__", R_OP_CPLX<&APyCFixedArray::rsub, cplx_t>, NB_OP())
        .def("__mul__", L_OP_CPLX<STD_MUL<>, cplx_t>, NB_OP())
        .def("__rmul__", L_OP_CPLX<STD_MUL<>, cplx_t>, NB_OP())
        .def("__truediv__", L_OP_CPLX<STD_DIV<>, cplx_t>, NB_OP())
        .def("__rtruediv__", R_OP_CPLX<&APyCFixedArray::rdiv, cplx_t>, NB_OP())
        .def("__eq__", L_OP_CPLX<STD_EQ<>, cplx_t>, CMP("__eq__", "complex"))
        .def("__ne__", L_OP_CPLX<STD_NE<>, cplx_t>, CMP("__ne__", "complex"))

        /*
         * Arithmetic operation with floats
         */
        .def("__add__", L_OP_CPLX<STD_ADD<>, double>, NB_OP())
        .def("__radd__", L_OP_CPLX<STD_ADD<>, double>, NB_OP())
        .def("__sub__", L_OP_CPLX<STD_SUB<>, double>, NB_OP())
        .def("__rsub__", R_OP_CPLX<&APyCFixedArray::rsub, double>, NB_OP())
        .def("__mul__", L_OP_REAL<STD_MUL<>, double>, NB_OP())
        .def("__rmul__", L_OP_REAL<STD_MUL<>, double>, NB_OP())
        .def("__truediv__", L_OP_REAL<STD_DIV<>, double>, NB_OP())
        .def("__rtruediv__", R_OP_REAL<&APyCFixedArray::rdiv_real, double>, NB_OP())
        .def("__eq__", L_OP_CPLX<STD_EQ<>, double>, CMP("__eq__", "float"))
        .def("__ne__", L_OP_CPLX<STD_NE<>, double>, CMP("__ne__", "float"))

        /*
         * Arithmetic operations with integers
         */
        .def("__add__", L_OP_CPLX<STD_ADD<>, nb::int_>, NB_OP())
        .def("__radd__", L_OP_CPLX<STD_ADD<>, nb::int_>, NB_OP())
        .def("__sub__", L_OP_CPLX<STD_SUB<>, nb::int_>, NB_OP())
        .def("__rsub__", R_OP_CPLX<&APyCFixedArray::rsub, nb::int_>, NB_OP())
        .def("__mul__", L_OP_REAL<STD_MUL<>, nb::int_>, NB_OP())
        .def("__rmul__", L_OP_REAL<STD_MUL<>, nb::int_>, NB_OP())
        .def("__truediv__", L_OP_REAL<STD_DIV<>, nb::int_>, NB_OP())
        .def("__rtruediv__", R_OP_REAL<&APyCFixedArray::rdiv_real, nb::int_>, NB_OP())
        .def("__eq__", L_OP_CPLX<STD_EQ<>, nb::int_>, CMP("__eq__", "int"))
        .def("__ne__", L_OP_CPLX<STD_NE<>, nb::int_>, CMP("__ne__", "int"))

        /*
         * Logic operations
         */
        .def(~nb::self)

        /*
         * Get real and imaginary part
         */
        .def_prop_ro("real", &APyCFixedArray::get_real, R"pbdoc(
            Real part.

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc")
        .def_prop_ro("imag", &APyCFixedArray::get_imag, R"pbdoc(
            Imaginary part.

            Returns
            -------
            :class:`APyFixedArray`
            )pbdoc")

        /*
         * Properties and methods
         */
        .def_prop_ro("bits", &APyCFixedArray::bits, R"pbdoc(
            Total number of bits.

            Returns
            -------
            :class:`int`
            )pbdoc")

        .def_prop_ro("int_bits", &APyCFixedArray::int_bits, R"pbdoc(
            Number of integer bits.

            Returns
            -------
            :class:`int`
            )pbdoc")

        .def_prop_ro("frac_bits", &APyCFixedArray::frac_bits, R"pbdoc(
            Number of fractional bits.

            Returns
            -------
            :class:`int`
            )pbdoc")

        .def_prop_ro("shape", &APyCFixedArray::python_get_shape, R"pbdoc(
            The shape of the array.

            Returns
            -------
            :class:`tuple` of :class:`int`
            )pbdoc")

        .def_prop_ro("ndim", &APyCFixedArray::ndim, R"pbdoc(
            Number of dimensions in the array.

            Returns
            -------
            :class:`int`
            )pbdoc")
        .def_prop_ro(
            "T",
            [](const APyCFixedArray& self) { return self.transpose(); },
            R"pbdoc( The transposition of the array.

            Equivalent to calling :func:`APyCFixedArray.transpose`.

            Returns
            -------
            :class:`APyCFixedArray`
            )pbdoc"
        )
        .def_prop_ro(
            "H",
            [](const APyCFixedArray& self) { return self.hermitian_transpose(); },
            R"pbdoc(
            The Hermitian transpose of the array.

            Equivalent to calling :func:`transpose` followed by :func:`conj`. The
            Hermitian transpose has one additional integer bit so that the result never
            overflows.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`APyCFixedArray`
            )pbdoc"
        )

        .def(
            "to_numpy",
            &APyCFixedArray::to_numpy,
            nb::arg("dtype") = nb::none(),
            nb::arg("copy") = nb::none(),
            R"pbdoc(
            Return array as a :class:`numpy.ndarray` of :class:`numpy.complex128`.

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
            &APyCFixedArray::to_bits,
            nb::arg("numpy") = false,
            R"pbdoc(
            Return the underlying bit representations.

            Parameters
            ----------
            numpy : :class:`bool`, default: :code:`False`
                If :code:`True`, the bit representations are returned in a :class:`numpy.ndarray`,
                where the innermost dimension is of size 2, representing the real and imaginary parts.
                If :code:`False`, a :class:`list` of tuples is returned.

            Raises
            ------
            :class:`ValueError`
                If *numpy* is :code:`True` and the total number of bits is more than 64.

            Examples
            --------
            >>> import apytypes as apy
            >>> a = apy.APyCFixedArray.from_complex([2+1j, 3-1j, 4+2j, 5-3j], int_bits=5, frac_bits=0)
            >>> a.to_bits()
            [(2, 1), (3, 31), (4, 2), (5, 29)]
            >>> a.to_bits(numpy=True)
            array([[ 2,  1],
                   [ 3, 31],
                   [ 4,  2],
                   [ 5, 29]], dtype=uint8)

            Returns
            -------
            :class:`list` of :class:`tuple` of :class:`int` or :class:`numpy.ndarray`
            )pbdoc"
        )

        .def("reshape", &APyCFixedArray::python_reshape, nb::arg("new_shape"), R"pbdoc(
            Reshape the APyCFixedArray to the specified shape without changing its data.

            Parameters
            ----------
            new_shape : :class:`tuple` of :class:`int`
                The new shape should be compatible with the original shape. If a
                dimension is -1, its value will be inferred from the length of the
                array and remaining dimensions. Only one dimension can be -1.

            Raises
            ------
            :class:`ValueError`
                If negative dimensions less than -1 are provided, if the total size
                of the new array is not unchanged and divisible by the known
                dimensions, or if the total number of elements does not match the
                original array.

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.APyCFixedArray.from_complex([2+1j, 3-1j, 4+2j, 5-3j], int_bits=5, frac_bits=0)
            >>> print(a)
            [2+1j, 3-1j, 4+2j, 5-3j]
            >>> print(a.reshape((2, 2)))
            [[2+1j, 3-1j],
             [4+2j, 5-3j]]
            >>> print(a.reshape((4, 1)))
            [[2+1j],
             [3-1j],
             [4+2j],
             [5-3j]]
            >>> print(a.reshape((2, -1)))
            [[2+1j, 3-1j],
             [4+2j, 5-3j]]

            Returns
            -------
            :class:`APyCFixedArray`
        )pbdoc")

        .def("flatten", &APyCFixedArray::flatten, R"pbdoc(
            Return a copy of the array collapsed into one dimension.

            Examples
            --------
            >>> import apytypes as apy
            >>> a = apy.APyCFixedArray.from_complex(
            ...     [[2+1j, 3-1j],
            ...      [4+2j, 5-3j]], int_bits=7, frac_bits=0
            ... )
            >>> a
            APyCFixedArray([[  (2, 1), (3, 127)],
                            [  (4, 2), (5, 125)]], int_bits=7, frac_bits=0)
            >>> a.flatten()
            APyCFixedArray([  (2, 1), (3, 127),   (4, 2), (5, 125)], int_bits=7, frac_bits=0)

            Returns
            -------
            :class:`APyCFixedArray`
        )pbdoc")

        .def("ravel", &APyCFixedArray::ravel, R"pbdoc(
            Return a copy of the array collapsed into one dimension. Same as flatten
            with current memory-copy model.

            Examples
            --------
            >>> import apytypes as apy
            >>> a = apy.APyCFixedArray.from_complex(
            ...     [[2+1j, 3-1j],
            ...      [4+2j, 5-3j]], int_bits=7, frac_bits=0
            ... )
            >>> a
            APyCFixedArray([[  (2, 1), (3, 127)],
                            [  (4, 2), (5, 125)]], int_bits=7, frac_bits=0)
            >>> a.ravel()
            APyCFixedArray([  (2, 1), (3, 127),   (4, 2), (5, 125)], int_bits=7, frac_bits=0)

            Returns
            -------
            :class:`APyCFixedArray`
        )pbdoc")

        .def(
            "is_identical",
            &APyCFixedArray::is_identical,
            nb::arg("other"),
            R"pbdoc(
            Test if two :class:`APyCFixedArray` objects are identical.

            Two :class:`APyCFixedArray` objects are considered identical if, and only
            if

            - They represent exactly the same tensor shape
            - They store the exact same fixed-point values in all tensor elements
            - They have the exact same bit specification (`bits`, `int_bits`, and
              `frac_bits`) are all equal)

            Returns
            -------
            :class:`bool`
        )pbdoc"
        )

        .def(
            "swapaxes",
            &APyCFixedArray::swapaxes,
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
            >>> a = apy.APyCFixedArray.from_complex([[1-1j, 2+1j, 3-1j]], int_bits=5, frac_bits=0)
            >>> print(a)
            [[1-1j, 2+1j, 3-1j]]
            >>> print(a.swapaxes(0,1))
            [[1-1j],
             [2+1j],
             [3-1j]]

            >>> b = apy.APyCFixedArray.from_complex(
            ...         [[[0+1j, 1+2j], [2-1j, 3+1j]], [[4+2j, 5-2j], [6+2j, 7+0j]]],
            ...         int_bits=5,
            ...         frac_bits=0
            ...     )
            >>> print(b)
            [[[0+1j, 1+2j],
              [2-1j, 3+1j]],
            <BLANKLINE>
             [[4+2j, 5-2j],
              [6+2j, 7+0j]]]
            >>> print(b.swapaxes(0,2))
            [[[0+1j, 4+2j],
              [2-1j, 6+2j]],
            <BLANKLINE>
             [[1+2j, 5-2j],
              [3+1j, 7+0j]]]

            Returns
            -------
            a_swapped : :class:`APyCFixedArray`
                Copy of `a` with axes swapped
            )pbdoc"
        )

        .def(
            "transpose",
            &APyCFixedArray::transpose,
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
                If specified, it must be a tuple or list which contains a
                permutation of [0,1,...,N-1] where N is the number of axes of
                `a`. The `i`'th axis of the returned array will correspond to the
                axis numbered ``axes[i]`` of the input. If not specified,
                defaults to ``range(a.ndim)[::-1]``, which reverses the order of
                the axes.

            Examples
            --------
            >>> import apytypes as apy
            >>> a = apy.APyCFixedArray.from_complex(
            ...         [[1.0-1.0j,   2.0+1.0j,  3.0-1.0j],
            ...          [-4.0+0.0j, -5.0+0.0j, -6.0+0.0j]],
            ...         int_bits=5,
            ...         frac_bits=0
            ...     )
            >>> print(a)
            [[ 1-1j,  2+1j,  3-1j],
             [-4+0j, -5+0j, -6+0j]]
            >>> print(a.transpose())
            [[ 1-1j, -4+0j],
             [ 2+1j, -5+0j],
             [ 3-1j, -6+0j]]

            >>> b = apy.APyCFixedArray.from_complex(
            ...         [1.0-1.0j] * 6,
            ...         int_bits=5,
            ...         frac_bits=0
            ...     ).reshape((1, 2, 3))
            >>> b.transpose((1, 0, 2)).shape
            (2, 1, 3)
            >>> b.transpose((-2, -3, -1)).shape
            (2, 1, 3)

            Returns
            -------
            :class:`APyCFixedArray`
                `a` with its axes permuted.
            )pbdoc"
        )

        .def(
            "cast",
            [](const APyCFixedArray& self,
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
            :class:`APyCFixedArray`
            )pbdoc"
        )
        .def(
            "broadcast_to",
            &APyCFixedArray::broadcast_to_python,
            nb::arg("shape"),
            R"pbdoc(
            Broadcast array to new shape.

            Parameters
            ----------
            shape : :class:`tuple` of :class:`int` or :class:`int`
                The shape to broadcast to. A single integer ``i`` is interpreted as
                ``(i,)``.

            Returns
            -------
            :class:`APyCFixedArray`
            )pbdoc"
        )
        .def(
            "convolve",
            &APyCFixedArray::convolve,
            nb::arg("other"),
            nb::arg("mode") = ConvolutionMode::FULL,
            R"pbdoc(
            Return the discrete linear convolution with another one-dimensional array.

            Requires that ``ndim = 1`` for both `self` and `other`.

            Parameters
            ----------
            other : :class:`APyCFixedArray`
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
            convolved : :class:`APyCFixedArray`
                The convolved array.
            )pbdoc"
        )
        .def(
            "convolve",
            [](const APyCFixedArray& self,
               const APyCFixedArray& other,
               const std::string& mode) {
                return self.convolve(other, get_conv_mode(mode));
            },
            nb::arg("other"),
            nb::arg("mode") = "full"
        )
        .def(
            "squeeze",
            &APyCFixedArray::squeeze,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Remove axes of size one at the specified axis/axes.

            If no axis is given, remove all dimensions with size one.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axes to squeeze, a given axis with a size other than one will
                result in an error. No given axes  will be remove all dimensions
                of size one.

            Returns
            -------
            :class:`APyCFixedArray`

            Raises
            ------
            :class:`ValueError`
                If given an axis of a size other than one a ValueError will be
                thrown.
            :class:`IndexError`
                If a specified axis is outside of the existing number of
                dimensions for the array.

            )pbdoc"
        )

        .def(
            "sum",
            &APyCFixedArray::sum,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the sum of the elements along specified axis/axes.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis/axes to summate across. Will summate the whole array if
                no int or tuple is specified.

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.APyCFixedArray(
            ...     [1, 2, 3, 4, 5, 6],
            ...     int_bits=10,
            ...     frac_bits=0
            ... )
            >>> a.sum()
            APyCFixed((21, 0), int_bits=13, frac_bits=0)

            Returns
            -------
            :class:`APyCFixedArray` or :class:`APyCFixed`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of
                dimensions for the array.
            )pbdoc"
        )

        .def(
            "cumsum",
            &APyCFixedArray::cumsum,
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

            >>> import apytypes as apy
            >>> a = apy.APyCFixedArray.from_complex(
            ...     [
            ...         [1+1j, 2+3j, 3-2j],
            ...         [4-1j, 5+2j, 6+0j]
            ...     ],
            ...     int_bits=10,
            ...     frac_bits=0
            ... )
            >>> print(a)
            [[1+1j, 2+3j, 3-2j],
             [4-1j, 5+2j, 6+0j]]

            >>> print(a.cumsum())
            [ 1+1j,  3+4j,  6+2j, 10+1j, 15+3j, 21+3j]

            >>> print(a.cumsum(0))
            [[1+1j, 2+3j, 3-2j],
             [5+0j, 7+5j, 9-2j]]

            >>> print(a.cumsum(1))
            [[ 1+1j,  3+4j,  6+2j],
             [ 4-1j,  9+1j, 15+1j]]

            Returns
            -------
            :class:`APyCFixedArray`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def(
            "nansum",
            &APyCFixedArray::sum,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the sum of the elements along specified axis/axes treating NaN as 0.

            Parameters
            ----------
            axis : :class:`tuple` of :class:`int` or :class:`int`, optional
                The axis/axes to summate across. Will summate the whole array if
                no int or tuple is specified.

            Returns
            -------
            :class:`APyCFixedArray` or :class:`APyCFixed`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of
                dimensions for the array.

            )pbdoc"
        )

        .def(
            "nancumsum",
            &APyCFixedArray::cumsum,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the cumulative sum of the elements along a given axis treating NaN as 0.

            Parameters
            ----------
            axis : :class:`int`, optional
                The axis to summate across. If not given an axis it will return the
                cumulative sum of the flattened array.

            Returns
            -------
            :class:`APyCFixedArray`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.

            )pbdoc"
        )

        .def(
            "prod",
            &APyCFixedArray::prod,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the product of the elements along specified axis/axes.

            The number of integer bits of the product is :math:`\texttt{int\_bits}_{\texttt{result}} = N \times (\texttt{int\_bits} - 1) + 2 + \left\lceil \frac{N}{2} \right\rceil`,
            where :math:`N` is the number of elements in the product.


            Parameters
            ----------
            axis : :class:`tuple`, int, optional
                The axis/axes to calculate the product across. If not given an axis it
                will return the product of the flattened array.

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.APyCFixedArray.from_complex(
            ...     [1, 2 + 1j, 3 + 3j, -4 + 1j, 5 - 2j, 6 - 3j],
            ...     int_bits=10,
            ...     frac_bits=0
            ... )
            >>> a.prod()
            APyCFixed((576460752303422093, 576460752303423263), int_bits=59, frac_bits=0)
            >>> print(a.prod())
            (-1395-225j)

            Returns
            -------
            :class:`APyCFixedArray` or :class:`APyCFixed`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def(
            "cumprod",
            &APyCFixedArray::cumprod,
            nb::arg("axis") = nb::none(),
            R"pbdoc(
            Return the cumulative product of the elements along a given axes.

            For the cumulative product, the number of integer bits is :math:`\texttt{int\_bits}_{\texttt{result}} = N \times (\texttt{int\_bits} - 1) + 2 + \left\lceil \frac{N}{2} \right\rceil` and
            the number of fractional bits is :math:`\texttt{frac\_bits}_{\texttt{result}} = \max\{N \times \texttt{frac\_bits}, \texttt{frac\_bits}\}`,
            where :math:`N` is the number of elements in the product.

            Parameters
            ----------
            axis : :class:`int`, optional
                The axes to calculate the product across. If not given an axis it will
                return the cumulative product of the flattened array.

            Examples
            --------

            >>> import apytypes as apy
            >>> a = apy.APyCFixedArray.from_complex(
            ...     [[1+1j, 2+1j, 3+2j],
            ...      [4-2j, 5+2j, 6+1j]],
            ...     int_bits=10,
            ...     frac_bits=0
            ... )
            >>> print(a)
            [[1+1j, 2+1j, 3+2j],
             [4-2j, 5+2j, 6+1j]]
            >>> print(a.cumprod())
            [      1+1j,       1+3j,     -3+11j,     10+50j,   -50+270j, -570+1570j]

            >>> print(a.cumprod(0))
            [[  1+1j,   2+1j,   3+2j],
             [  6+2j,   8+9j, 16+15j]]

            >>> print(a.cumprod(1))
            [[   1+1j,    1+3j,  -3+11j],
             [   4-2j,   24-2j, 146+12j]]

            Returns
            -------
            :class:`APyCFixedArray`

            Raises
            ------
            :class:`IndexError`
                If a specified axis is outside of the existing number of dimensions for
                the array.
            )pbdoc"
        )

        .def(
            "nanprod",
            &APyCFixedArray::prod,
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
                :class:`APyCFixedArray` or :class:`APyCFixed`

                Raises
                ------
                :class:`IndexError`
                    If a specified axis is outside of the existing number of dimensions
                    for the array.
            )pbdoc"
        )

        .def(
            "nancumprod",
            &APyCFixedArray::cumprod,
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
                :class:`APyCFixedArray`

                Raises
                ------
                :class:`IndexError`
                    If a specified axis is outside of the existing number of dimensions
                    for the array.

            )pbdoc"
        )
        .def(
            "outer",
            &APyCFixedArray::outer_product,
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
            rhs : :class:`APyCFixedArray`
                Second 1-D input vector to outer product.

            Returns
            -------
            :class:`APyCFixedArray`
            )pbdoc"
        )

        /*
         * Static methods
         */
        .def_static(
            "from_complex",
            [](const nb::typed<nb::iterable, nb::any>& complex_sequence,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec,
               std::optional<OverflowMode> overflow_mode) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyCFixedArray::from_numbers(
                    complex_sequence,
                    int_bits,
                    frac_bits,
                    bits,
                    overflow_mode.value_or(get_fixed_conversion_overflow_mode())
                );
            },
            nb::arg("complex_sequence"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            nb::arg("overflow_mode") = nb::none(),
            R"pbdoc(
            Create an :class:`APyCFixedArray` from iterable sequence of numbers.

            The input is rounded to nearest, ties away from zero
            (:class:`QuantizationMode.RND_INF`), before handling overflow.
            Specify two of `bits`, `int_bits`, `frac_bits`, or supply `spec`.

            Using NumPy arrays as input is in general faster than using e.g. lists.

            Parameters
            ----------
            complex_sequence : :class:`~collections.abc.Iterable` of numbers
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
            >>> a = apy.APyCFixedArray.from_complex(
            ...         [1.0, 1.25j, 1.49 - 0.5j],
            ...         int_bits=2,
            ...         frac_bits=2
            ...     )
            >>> print(a)
            [    1+0j,  0+1.25j, 1.5-0.5j]

            >>> b = apy.APyCFixedArray.from_complex(
            ...         [
            ...             [1.0 + 1.0j, 2.0 - 3.0j, 3.0 - 1.0j],
            ...             [4.0 - 2.0j, 5.0 + 2.0j, 6.0 + 1j],
            ...         ],
            ...         int_bits=5,
            ...         frac_bits=0
            ...     )
            >>> print(b)
            [[1+1j, 2-3j, 3-1j],
             [4-2j, 5+2j, 6+1j]]

            Returns
            -------
            :class:`APyCFixedArray`
        )pbdoc"
        )

        .def_static(
            "from_float",
            [](const nb::typed<nb::iterable, nb::any>& number_seq,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec,
               std::optional<OverflowMode> overflow_mode) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyCFixedArray::from_numbers(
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
            Create an :class:`APyCFixedArray` from iterable sequence of numbers.

            This is an alias for :func:`~apytypes.APyCFixedArray.from_complex`, look
            there for more documentation.

            Parameters
            ----------
            number_seq : :class:`~collections.abc.Iterable` of numbers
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

            Returns
            -------
            :class:`APyCFixedArray`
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
                return APyCFixedArray::from_array(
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
            Create an :class:`APyCFixedArray` object from an ndarray.

            NumPy inputs include :class:`numpy.float16` and arrays with the
            :code:`ml_dtypes.bfloat16` dtype.

            The initialized fixed-point values are the one closest to the
            input floating-point value, rounded away from zero on ties. Exactly
            two of the three bit-specifiers (`bits`, `int_bits`, `frac_bits`)
            must be set.

            Using NumPy arrays as input is in general faster than e.g. lists.

            Parameters
            ----------
            ndarray : ndarray
                Values to initialize from. The tensor shape will be taken from
                the ndarray shape.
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
            >>> a = apy.APyCFixedArray.from_array(
            ...     np.array([
            ...         [1.0, 2.0, 3.0],
            ...         [4.0, 5.0, 6.0],
            ...     ]),
            ...     int_bits=10,
            ...     frac_bits=0
            ... )
            >>> print(a)
            [[1+0j, 2+0j, 3+0j],
             [4+0j, 5+0j, 6+0j]]

            Returns
            -------
            :class:`APyCFixedArray`
            )pbdoc"
        )
        .def_static(
            "from_bits",
            [](const nb::typed<nb::iterable, nb::any>& bit_pattern_sequence,
               std::optional<int> int_bits,
               std::optional<int> frac_bits,
               std::optional<int> bits,
               const nb::object& spec) {
                apply_fixed_spec(spec, int_bits, frac_bits, bits);
                return APyCFixedArray::from_bits(
                    bit_pattern_sequence, int_bits, frac_bits, bits
                );
            },
            nb::arg("bit_pattern_sequence"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Create an :class:`APyCFixedArray` object from a sequence of bit patterns.

            Parameters
            ----------
            bit_pattern_sequence : list
                Bit patterns to initialize from.
            int_bits : :class:`int`, optional
                Number of integer bits in the created fixed-point tensor.
            frac_bits : :class:`int`, optional
                Number of fractional bits in the created fixed-point tensor.
            bits : :class:`int`, optional
                Total number of bits in the created fixed-point tensor.
            spec : fixed-point scalar or array, optional
                Use its bit-specifiers as the output format. Real and complex types are
                both accepted; only bit-specifiers are used.

                .. versionadded:: 0.6

            Returns
            -------
            :class:`APyCFixedArray`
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
                return APyCFixedArray::empty(shape, int_bits, frac_bits, bits);
            },
            nb::arg("shape"),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("bits") = nb::none(),
            nb::kw_only(),
            nb::arg("spec") = nb::none(),
            R"pbdoc(
            Return a new array of the given shape and format with uninitialized elements.

            The arguments are the same as for :meth:`APyCFixedArray.zeros`. Assign each
            element before reading it. Use :meth:`APyCFixedArray.zeros` if you need zeros.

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
                return APyCFixedArray::zeros(shape, int_bits, frac_bits, bits);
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
            :class:`APyCFixedArray`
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
                return APyCFixedArray::ones(shape, int_bits, frac_bits, bits);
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
            :class:`APyCFixedArray`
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
                return APyCFixedArray::eye(n, m, int_bits, frac_bits, bits);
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
            :class:`APyCFixedArray`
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
                return APyCFixedArray::identity(n, int_bits, frac_bits, bits);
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
            :class:`APyCFixedArray`
                An identity matrix with ones on the diagonal.
            )pbdoc"
        )
        .def_static(
            "full",
            &APyCFixedArray::full,
            nb::arg("shape"),
            nb::arg("fill_value"),
            R"pbdoc(
            Initialize an array with the specified value.

            Parameters
            ----------
            shape : :class:`tuple`
                Shape of the array.
            fill_value : :class:`APyCFixed`
                Value to fill the array.

            Returns
            -------
            :class:`APyCFixedArray`
                An array filled with the specified value.
            )pbdoc"
        )
        .def_static(
            "_meshgrid",
            &APyCFixedArray::meshgrid,
            nb::arg("arrays"),
            nb::arg("indexing") = "xy",
            R"pbdoc(
            Create a list of coordinate arrays based on several coordinate vectors (1-D arrays).
            The input vectors must all have the same bit specifiers.

            .. versionadded:: 0.4

            Parameters
            ----------
            arrays : :class:`APyCFixedArray`
                The coordinate vectors (1-D arrays).
            indexing : {"xy", "ij"}, default: "xy"
                The indexing mode to use for the meshgrid. "xy" is the standard Cartesian indexing,
                while "ij" is the matrix indexing.

            Returns
            -------
            result : list of :class:`APyCFixedArray`
                List of 2-D arrays representing the meshgrid.

            Examples
            --------
            >>> import apytypes as apy
            >>> x = apy.fx(range(3), int_bits=5, frac_bits=0, force_complex=True)
            >>> y = apy.fx(range(4, 7), int_bits=5, frac_bits=0, force_complex=True)
            >>> xx, yy = apy.meshgrid(x, y)
            >>> xx
            APyCFixedArray([[(0, 0), (1, 0), (2, 0)],
                            [(0, 0), (1, 0), (2, 0)],
                            [(0, 0), (1, 0), (2, 0)]], int_bits=5, frac_bits=0)
            >>> yy
            APyCFixedArray([[(4, 0), (4, 0), (4, 0)],
                            [(5, 0), (5, 0), (5, 0)],
                            [(6, 0), (6, 0), (6, 0)]], int_bits=5, frac_bits=0)
            )pbdoc"
        )
        .def(
            "conj",
            &APyCFixedArray::conj,
            R"pbdoc(
            Return complex conjugate.

            The complex conjugate has one additional integer bit so that the result
            never overflows.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`APyCFixedArray`
            )pbdoc"
        )
        .def(
            "hermitian_transpose",
            &APyCFixedArray::hermitian_transpose,
            R"pbdoc(
            Return Hermitian transpose.

            Equivalent to calling :func:`transpose` followed by :func:`conj`. The
            Hermitian transpose has one additional integer bit so that the result never
            overflows.

            .. versionadded:: 0.5

                        Examples
            --------
            >>> import apytypes as apy
            >>> a = apy.APyCFixedArray.from_complex(
            ...         [[1.0-1.0j,   2.0+1.0j,  3.0-1.0j],
            ...          [-4.0+2.0j, -5.0+3.0j, -6.0-3.0j]],
            ...         int_bits=5,
            ...         frac_bits=0
            ...     )
            >>> print(a)
            [[ 1-1j,  2+1j,  3-1j],
             [-4+2j, -5+3j, -6-3j]]
            >>> print(a.hermitian_transpose())
            [[ 1+1j, -4-2j],
             [ 2-1j, -5-3j],
             [ 3+1j, -6+3j]]

            Returns
            -------
            :class:`APyCFixedArray`
            )pbdoc"
        )

        /*
         * Dunder methods
         */
        .def(
            "__matmul__",
            [](const APyCFixedArray& self,
               const std::variant<APyCFixedArray, APyFixedArray>& rhs) {
                return std::visit(
                    [&](const auto& rhs_array) { return self.matmul(rhs_array); }, rhs
                );
            },
            nb::arg("rhs"),
            R"pbdoc(
            Perform matrix multiplication with the right operand.

            .. versionadded:: 0.6
                Support for :class:`APyFixedArray` as the right operand.
            )pbdoc"
        )
        .def("__repr__", &APyCFixedArray::repr)
        .def("__str__", &APyCFixedArray::to_string, nb::arg("base") = 10)
        .def("__getitem__", &APyCFixedArray::get_item, nb::arg("key"))
        .def(
            "__setitem__",
            &APyCFixedArray::set_item,
            nb::arg("key"),
            nb::arg("val"),
            R"pbdoc(
            Assign a value to the selected elements.

            .. versionadded:: 0.6
                Direct assignment of Python integers, floats, and complex numbers.
            )pbdoc"
        )
        .def("__len__", &APyCFixedArray::size)
        .def(
            "__iter__",
            [](nb::iterable array) {
                return APyCFixedArrayIterator(
                    nb::cast<const APyCFixedArray&>(array), array
                );
            },
            "Iterate over the first axis.\n\n.. versionadded:: 0.6"
        )
        .def(
            "__array__",
            &APyCFixedArray::to_numpy,
            nb::arg("dtype") = nb::none(),
            nb::arg("copy") = nb::none()
        )

        ;

    bind_ndarray_arithmetic<APyFixedArray, APyCFixedArray>(cls);
    bind_array_bitwise(cls);
    bind_logical_reductions(cls);

    nb::class_<APyCFixedArrayIterator>(m, "APyCFixedArrayIterator")
        .def(
            "__iter__",
            [](APyCFixedArrayIterator& it) -> APyCFixedArrayIterator& { return it; }
        )
        .def("__next__", &APyCFixedArrayIterator::next);
}
