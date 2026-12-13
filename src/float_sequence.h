#ifndef _FLOAT_SEQUENCE_H
#define _FLOAT_SEQUENCE_H

#include "apyfloat.h"
#include "apyfloat_util.h"
#include "python_util.h"

// Convert a real leaf without routing integers or APyTypes values through binary64.
inline bool
try_convert_real_leaf(nb::handle item, const APyFloatSpec& spec, APyFloatData& value)
{
    const auto [exp_bits, man_bits, bias] = spec;
    if (nb::isinstance<nb::float_>(item)) {
        floating_point_from_double(PyFloat_AsDouble(item.ptr()), spec, value);
    } else if (nb::isinstance<nb::int_>(item)) {
        const auto num = nb::borrow<nb::int_>(item);
        value = APyFloat::from_integer(num, exp_bits, man_bits, bias).get_data();
    } else if (nb::isinstance<APyFixed>(item)) {
        const auto& num = nb::cast<const APyFixed&>(item);
        value = APyFloat::from_fixed(num, exp_bits, man_bits, bias).get_data();
    } else if (nb::isinstance<APyFloat>(item)) {
        const auto& num = nb::cast<const APyFloat&>(item);
        value
            = num.cast(exp_bits, man_bits, bias, QuantizationMode::RND_CONV).get_data();
    } else {
        return false;
    }
    return true;
}

// The first branch establishes the rank and extents. Check each sibling against
// that shape as its leaves are appended; iterators need not be restartable.
template <typename AppendLeaf>
void append_float_sequence(
    nb::handle sequence,
    const AppendLeaf& append_leaf,
    std::vector<std::size_t>& shape,
    std::string_view name,
    std::size_t depth = 0,
    bool infer_shape = true
)
{
    auto ragged = [name] {
        return std::domain_error(fmt::format("{}: inhomogeneous sequence shape", name));
    };
    if (infer_shape) {
        shape.push_back(0);
    } else if (depth == shape.size()) {
        throw ragged();
    }

    if (Py_EnterRecursiveCall(" while traversing floating-point array input")) {
        throw nb::python_error();
    }
    struct RecursionGuard {
        ~RecursionGuard() { Py_LeaveRecursiveCall(); }
    } guard;

    std::size_t count = 0;
    for (nb::handle item : sequence) {
        ++count;
        if (append_leaf(item)) {
            if (depth + 1 != shape.size()) {
                throw ragged();
            }
        } else if (is_iterable_and_exclude<nb::str, nb::set, nb::dict>(item)) {
            append_float_sequence(
                item, append_leaf, shape, name, depth + 1, infer_shape && count == 1
            );
        } else {
            throw nb::type_error(
                fmt::format(
                    "{}: unexpected type when traversing iterable sequence: {}",
                    name,
                    nb::repr(item.type()).c_str()
                )
                    .c_str()
            );
        }
    }

    if (infer_shape) {
        shape[depth] = count;
    } else if (shape[depth] != count) {
        throw ragged();
    }
}

#endif // _FLOAT_SEQUENCE_H
