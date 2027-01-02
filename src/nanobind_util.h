#ifndef _NANOBIND_UTIL_H
#define _NANOBIND_UTIL_H

#include "apybuffer.h"

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/variant.h>

#include <functional>
#include <optional>
#include <type_traits>
#include <variant>

//! Reuse storage for short-lived scalar results when nanobind supports pooling.
template <typename Scalar>
nb::class_<Scalar> bind_scalar_class(nb::module_& m, const char* name)
{
#if NB_VERSION_MAJOR > 3 || (NB_VERSION_MAJOR == 3 && NB_VERSION_MINOR >= 1)
    return nb::class_<Scalar>(m, name, nb::pooled());
#else
    return nb::class_<Scalar>(m, name);
#endif
}

APY_INLINE void apply_fixed_spec(
    const nb::object& spec,
    std::optional<int>& int_bits,
    std::optional<int>& frac_bits,
    std::optional<int>& bits
)
{
    if (spec.is_none()) {
        return;
    }
    if (int_bits || frac_bits || bits) {
        throw nb::value_error(
            "`spec` cannot be combined with fixed-point bit-specifiers"
        );
    }
    if (!nb::hasattr(spec, "bits") || !nb::hasattr(spec, "int_bits")) {
        throw nb::type_error("`spec` must be a fixed-point scalar or array");
    }
    bits = nb::cast<int>(spec.attr("bits"));
    int_bits = nb::cast<int>(spec.attr("int_bits"));
}

template <typename Bias, typename Bool>
APY_INLINE void apply_float_spec(
    const nb::object& spec,
    std::optional<int>& exp_bits,
    std::optional<int>& man_bits,
    std::optional<Bias>& bias,
    std::optional<Bool>& subnormals
)
{
    if (spec.is_none()) {
        return;
    }
    if (exp_bits || man_bits || bias || subnormals) {
        throw nb::value_error(
            "`spec` cannot be combined with floating-point bit-specifiers"
        );
    }
    if (!nb::hasattr(spec, "exp_bits") || !nb::hasattr(spec, "man_bits")
        || !nb::hasattr(spec, "bias")) {
        throw nb::type_error("`spec` must be a floating-point scalar or array");
    }
    exp_bits = nb::cast<int>(spec.attr("exp_bits"));
    man_bits = nb::cast<int>(spec.attr("man_bits"));
    bias = nb::cast<Bias>(spec.attr("bias"));
    subnormals = nb::cast<Bool>(spec.attr("subnormals"));
}

// Keep the Python bool until the constructor default is resolved. Intel LLVM
// 2025.3 can produce a noncanonical true from a disengaged optional<bool>'s
// value_or(true), breaking format equality even when all fields look identical.
template <typename Bias>
APY_INLINE bool resolve_float_creation_spec(
    const nb::object& spec,
    std::optional<int>& exp_bits,
    std::optional<int>& man_bits,
    std::optional<Bias>& bias,
    std::optional<nb::bool_>& subnormals
)
{
    apply_float_spec(spec, exp_bits, man_bits, bias, subnormals);
    if (!exp_bits || !man_bits) {
        throw nb::value_error(
            "Floating-point format requires `exp_bits` and `man_bits`"
        );
    }
    return !subnormals || static_cast<bool>(*subnormals);
}

//! Bind the same NumPy-compatible logical reductions on all array types.
template <typename Array> void bind_logical_reductions(nb::class_<Array>& cls)
{
    auto bind = [&](const char* name, auto method, const char* doc, const char* sig) {
        cls.def(
            name,
            method,
            nb::arg("axis") = nb::none(),
            nb::arg("out") = nb::none(),
            nb::arg("keepdims") = false,
            nb::kw_only(),
            nb::arg("where").none() = true,
            doc,
            nb::sig(sig)
        );
    };
    bind(
        "all",
        &Array::template logical_reduce<true>,
        "Test whether all selected elements are nonzero. Empty reductions are true.\n\n"
        "Reduce over one axis, a tuple of axes, or the whole array by default. "
        "Use keepdims to retain reduced axes with size one. NumPy handles the "
        "optional output array (out) and broadcast mask (where).\n\n"
        ".. versionadded:: 0.6",
        "def all(self, axis: int | tuple[int, ...] | None = None, "
        "out: NDArray[Any] | None = None, keepdims: bool = False, *, "
        "where: object = True) -> bool | NDArray[Any]"
    );
    bind(
        "any",
        &Array::template logical_reduce<false>,
        "Test whether any selected element is nonzero. Empty reductions are false.\n\n"
        "Reduce over one axis, a tuple of axes, or the whole array by default. "
        "Use keepdims to retain reduced axes with size one. NumPy handles the "
        "optional output array (out) and broadcast mask (where).\n\n"
        ".. versionadded:: 0.6",
        "def any(self, axis: int | tuple[int, ...] | None = None, "
        "out: NDArray[Any] | None = None, keepdims: bool = False, *, "
        "where: object = True) -> bool | NDArray[Any]"
    );
}

//! Mark Python-exposed parameter which does *not* support implicit conversion on call.
//! An optional name parameter can be passed to overwrite the implicit parameter name.
#define NB_NARG(...) nb::arg(__VA_ARGS__).noconvert()

//! Mark a special double-underscore nanobind operator (e.g., `__add__`) that implements
//! an arithmetic operation. In Python, when a bound function with this annotation is
//! called with incompatible arguments, it will return `NotImplemented` rather than
//! raising a `TypeError` which is the default. No implicit conversion will be attempted
//! on the operand (`NB_NARG()`).
#define NB_OP(...) nb::is_operator(), NB_NARG(__VA_ARGS__)

template <typename Array, typename T>
static nb::object promote_ndarray(const nb::ndarray<nb::c_contig>& src, const T& self)
{
    if constexpr (std::is_same_v<decltype(self.spec()), APyFixedSpec>) {
        return nb::cast(Array::from_array(src, self.int_bits(), self.frac_bits()));
    } else {
        const auto [exp_bits, man_bits, bias, subnormals] = self.spec();
        return nb::cast(Array::from_array(src, exp_bits, man_bits, bias, subnormals));
    }
}

// Convert once, then let the existing scalar/array and real/complex overloads
// handle broadcasting, result formats and the order of the operands.
template <class Real, class Complex, class T>
void bind_ndarray_arithmetic(nb::class_<T>& cls)
{
    using Result = std::conditional_t<
        std::is_same_v<array_variant_t<T>, Complex>,
        Complex,
        std::variant<Real, Complex>>;
    using Input = nb::typed<nb::handle, nb::ndarray<>>;
    auto bind = [&](const char* name, auto op, bool reflected) {
        cls.def(
            name,
            [op, reflected](nb::pointer_and_handle<T> self, Input other)
                -> nb::typed<nb::object, Result> {
                // A raw buffer (e.g. bytes) is not a numeric array. Accept read-only
                // inputs and let nanobind make a contiguous copy for strided views.
                nb::ndarray<nb::ro, nb::c_contig, nb::device::cpu> input;
                if (!nb::try_cast(other, input) || !nb::hasattr(other, "dtype")
                    || input.ndim() == 0) {
                    return nb::not_implemented();
                }
                const auto code
                    = static_cast<nb::dlpack::dtype_code>(input.dtype().code);
                // Both dtypes widen exactly to a supported from_array input.
                if (code == nb::dlpack::dtype_code::Bool
                    || (code == nb::dlpack::dtype_code::Float
                        && input.dtype().bits == 16)) {
                    using Floats
                        = nb::ndarray<const float, nb::c_contig, nb::device::cpu>;
                    input = decltype(input)(nb::cast<Floats>(other));
                }
                const nb::ndarray<nb::c_contig> src(input);
                const auto array = code == nb::dlpack::dtype_code::Complex
                    ? promote_ndarray<Complex>(src, *self.p)
                    : promote_ndarray<Real>(src, *self.p);
                return reflected ? op(array, self.h) : op(self.h, array);
            },
            NB_OP()
        );
    };
    bind("__add__", std::plus<> {}, false);
    bind("__radd__", std::plus<> {}, true);
    bind("__sub__", std::minus<> {}, false);
    bind("__rsub__", std::minus<> {}, true);
    bind("__mul__", std::multiplies<> {}, false);
    bind("__rmul__", std::multiplies<> {}, true);
    bind("__truediv__", std::divides<> {}, false);
    bind("__rtruediv__", std::divides<> {}, true);
}

inline constexpr char bitwise_and_doc[]
    = "Return the bitwise AND after extending both operands to a common format.\n\n"
      ".. versionadded:: 0.6";
inline constexpr char bitwise_or_doc[]
    = "Return the bitwise OR after extending both operands to a common format.\n\n"
      ".. versionadded:: 0.6";
inline constexpr char bitwise_xor_doc[]
    = "Return the bitwise XOR after extending both operands to a common format.\n\n"
      ".. versionadded:: 0.6";
inline constexpr char bitwise_not_doc[]
    = "Invert the bits of both the real and imaginary parts.\n\n"
      ".. versionadded:: 0.6";

//! Bitwise operations are commutative. Broadcast scalars as one-element arrays
//! so that their format is preserved until the common format is determined.
template <class Array> void bind_array_bitwise(nb::class_<Array>& cls)
{
    using Scalar = scalar_variant_t<Array>;
    auto bind = [&](const char* name, const char* reflected, auto op, const char* doc) {
        auto with_scalar = [op](const Array& lhs, const Scalar& rhs) {
            Array value(APyBufferForOverwrite {}, { 1 }, rhs.spec());
            rhs.copy_n_to(value._data.begin(), value._itemsize);
            return op(lhs, value);
        };
        cls.def(
               name,
               [op](const Array& lhs, const Array& rhs) { return op(lhs, rhs); },
               NB_OP(),
               doc
        )
            .def(name, with_scalar, NB_OP(), doc)
            .def(reflected, with_scalar, NB_OP(), doc);
    };
    bind("__and__", "__rand__", std::bit_and<> {}, bitwise_and_doc);
    bind("__or__", "__ror__", std::bit_or<> {}, bitwise_or_doc);
    bind("__xor__", "__rxor__", std::bit_xor<> {}, bitwise_xor_doc);
}

//! Short-hand C++ arithmetic functors with Python dunder-function naming scheme.
#define STD_ADD std::plus
#define STD_SUB std::minus
#define STD_MUL std::multiplies
#define STD_DIV std::divides
#define STD_EQ std::equal_to
#define STD_NE std::not_equal_to

#endif
