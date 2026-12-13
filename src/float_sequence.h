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

#endif // _FLOAT_SEQUENCE_H
