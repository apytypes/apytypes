#include "apycfloat.h"
#include "apycfixed.h"
#include "apycfloat_util.h"
#include "apyfloat.h"
#include "apyfloat_util.h"
#include "apytypes_common.h"
#include "ieee754.h"

#include <nanobind/nanobind.h>
#include <nanobind/stl/array.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/variant.h>

#include <cmath>
#include <fmt/format.h>
#include <variant>

/* ********************************************************************************** *
 * *                       More C++ accessible constructors                         * *
 * ********************************************************************************** */

APyCFloat::APyCFloat(
    std::uint8_t exp_bits, std::uint8_t man_bits, exp_t bias, bool subnormals
)
    : exp_bits(exp_bits)
    , man_bits(man_bits)
    , bias(bias)
    , subnormals(subnormals)
    , _data {}
{
}

APyCFloat::APyCFloat(
    const APyFloatData& real_data,
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    exp_t bias,
    bool subnormals
)
    : exp_bits(exp_bits)
    , man_bits(man_bits)
    , bias(bias)
    , subnormals(subnormals)
    , _data { spec().canonical(real_data) }
{
}

APyCFloat::APyCFloat(
    const APyFloatData& real_data,
    const APyFloatData& imag_data,
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    exp_t bias,
    bool subnormals
)
    : exp_bits(exp_bits)
    , man_bits(man_bits)
    , bias(bias)
    , subnormals(subnormals)
    , _data { spec().canonical(real_data), spec().canonical(imag_data) }
{
}

/* ********************************************************************************** *
 * *                       Python accessible constructions                          * *
 * ********************************************************************************** */

APyCFloat::APyCFloat(
    const nb::int_& exp_bits,
    const nb::int_& man_bits,
    const std::optional<nb::int_>& bias,
    bool subnormals
)
    : exp_bits(check_exponent_format(static_cast<int>(exp_bits), "APyCFloat.__init__"))
    , man_bits(check_mantissa_format(static_cast<int>(man_bits), "APyCFloat.__init__"))
    , bias(bias.has_value() ? static_cast<int>(*bias) : ieee_bias(APyCFloat::exp_bits))
    , subnormals(subnormals)
    , _data {}
{
}

APyCFloat::APyCFloat(
    const std::variant<nb::bool_, nb::int_>& sign,
    const nb::int_& exp,
    const nb::int_& man,
    const nb::int_& exp_bits,
    const nb::int_& man_bits,
    const std::optional<nb::int_>& bias,
    bool subnormals
)
    : APyCFloat(exp_bits, man_bits, bias, subnormals)
{
    exp_t real_exp = static_cast<exp_t>(exp);
    man_t real_man = static_cast<man_t>(man);
    bool real_sign;
    if (std::holds_alternative<nb::bool_>(sign)) {
        real_sign = nb::cast<bool>(std::get<nb::bool_>(sign));
    } else { /* std::holds_alternative<nb::int_>(sign) */
        real_sign = nb::cast<int>(std::get<nb::int_>(sign));
    }
    real() = spec().canonical({ real_sign, real_exp, real_man });
}

APyCFloat::APyCFloat(
    const nb::typed<
        nb::tuple,
        std::variant<nb::bool_, nb::int_>,
        std::variant<nb::bool_, nb::int_>>& sign_tuple,
    const nb::typed<nb::tuple, nb::int_, nb::int_>& exp_tuple,
    const nb::typed<nb::tuple, nb::int_, nb::int_>& man_tuple,
    const nb::int_& exp_bits,
    const nb::int_& man_bits,
    const std::optional<nb::int_>& bias,
    bool subnormals
)
    : APyCFloat(exp_bits, man_bits, bias, subnormals)
{
    // Sanitize input: all tuples have equally many items
    if (sign_tuple.size() != exp_tuple.size()
        || sign_tuple.size() != man_tuple.size()) {
        throw nb::value_error(
            "APyCFloat.__init__: different sized initialization tuples"
        );
    }
    std::size_t n_tuple_elements = sign_tuple.size();

    // Sanitize input: at least a single element in all tuples
    if (n_tuple_elements == 0) {
        throw nb::value_error(
            "APyCFloat.__init__: less than one element in initialization tuples"
        );
    }

    // Sanitize input: no more than two values in all tuples
    if (n_tuple_elements > 2) {
        throw nb::value_error(
            "APyCFloat.__init__: more than two elements in initialization tuples"
        );
    }

    // Sign extraction helper (extract from `nb::int_` or `nb::bool_`)
    auto GET_SIGN = [](auto&& obj) -> bool {
        nb::bool_ b_sign;
        nb::int_ i_sign;
        if (nb::try_cast<nb::bool_>(obj, b_sign)) {
            return bool(b_sign);
        } else if (nb::try_cast<nb::int_>(obj, i_sign)) {
            return bool(int(i_sign));
        } else {
            throw nb::value_error("APyCFloat.__init__: sign is non-bool/non-integer");
        }
    };

    bool re_sign, im_sign;
    nb::int_ re_exp, re_man, im_exp, im_man;

    re_sign = GET_SIGN(sign_tuple[0]);
    if (!nb::try_cast<nb::int_>(exp_tuple[0], re_exp)) {
        throw nb::value_error("APyCFloat.__init__: exponent is non-integer");
    }
    if (!nb::try_cast<nb::int_>(man_tuple[0], re_man)) {
        throw nb::value_error("APyCFloat.__init__: mantissa is non-integer");
    }
    real() = spec().canonical(
        { re_sign, static_cast<exp_t>(re_exp), static_cast<man_t>(re_man) }
    );

    if (n_tuple_elements == 2) {
        // Two elements in all tuples, also initialize the imaginary part
        im_sign = GET_SIGN(sign_tuple[1]);
        if (!nb::try_cast<nb::int_>(exp_tuple[1], im_exp)) {
            throw nb::value_error("APyCFloat.__init__: exponent is non-integer");
        }
        if (!nb::try_cast<nb::int_>(man_tuple[1], im_man)) {
            throw nb::value_error("APyCFloat.__init__: mantissa is non-integer");
        }
        imag() = spec().canonical(
            { im_sign, static_cast<exp_t>(im_exp), static_cast<man_t>(im_man) }
        );
    }
}

/* ********************************************************************************** *
 * *                      Static conversion from other types                        * *
 * ********************************************************************************** */

APyCFloat APyCFloat::from_number(
    const nb::object& py_obj,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> bias,
    bool subnormals
)
{
    if (auto integer = integer_scalar(py_obj)) {
        return APyCFloat::from_integer(*integer, exp_bits, man_bits, bias, subnormals);
    } else if (nb::isinstance<nb::float_>(py_obj)) {
        double val = static_cast<double>(nb::cast<nb::float_>(py_obj));
        return APyCFloat::from_double(val, exp_bits, man_bits, bias, subnormals);
    } else if (nb::isinstance<APyCFloat>(py_obj)) {
        // Cast both components directly, without rounding through binary64.
        const auto& fp = nb::cast<const APyCFloat&>(py_obj);
        return fp.cast(
            exp_bits, man_bits, bias, QuantizationMode::RND_CONV, subnormals
        );
    } else if (nb::isinstance<std::complex<double>>(py_obj)) {
        std::complex<double> cplx = nb::cast<std::complex<double>>(py_obj);
        return APyCFloat::from_complex(cplx, exp_bits, man_bits, bias, subnormals);
    } else if (nb::isinstance<APyFloat>(py_obj)) {
        check_exponent_format(exp_bits, "APyCFloat.from_number");
        check_mantissa_format(man_bits, "APyCFloat.from_number");
        const exp_t res_bias = bias ? *bias : ieee_bias(exp_bits);
        APyFloatSpec spec {
            std::uint8_t(exp_bits), std::uint8_t(man_bits), res_bias, subnormals
        };
        APyFloat fp = nb::cast<APyFloat>(py_obj);
        if (spec != fp.spec()) {
            fp = fp.cast(
                exp_bits, man_bits, res_bias, QuantizationMode::RND_CONV, subnormals
            );
        }
        return APyCFloat(fp.get_data(), exp_bits, man_bits, res_bias, subnormals);
    } else if (nb::isinstance<APyFixed>(py_obj)) {
        const APyFixed& fx = nb::cast<const APyFixed&>(py_obj);
        return APyCFloat::from_fixed(fx, exp_bits, man_bits, bias, subnormals);
    } else if (nb::isinstance<APyCFixed>(py_obj)) {
        const APyCFixed& fx = nb::cast<const APyCFixed&>(py_obj);
        return APyCFloat::from_fixed(fx, exp_bits, man_bits, bias, subnormals);
    } else {
        // Last resort, try casting the Python object to a `std::complex`. This is
        // useful since the Python type `numpy.complex128` does not match any nanobind
        // type.
        std::complex<double> cplx;
        if (nb::try_cast<std::complex<double>>(py_obj, cplx)) {
            return APyCFloat::from_complex(cplx, exp_bits, man_bits, bias, subnormals);
        } else {
            const nb::type_object type = nb::cast<nb::type_object>(py_obj.type());
            const nb::str type_string = nb::str(type);
            throw std::domain_error(
                std::string("Non supported type: ") + type_string.c_str()
            );
        }
    }
}

APyCFloat APyCFloat::from_double(
    double value, int exp_bits, int man_bits, std::optional<exp_t> bias, bool subnormals
)
{
    check_exponent_format(exp_bits, "APyCFloat.from_float");
    check_mantissa_format(man_bits, "APyCFloat.from_float");

    const APyFloatSpec dst { std::uint8_t(exp_bits),
                             std::uint8_t(man_bits),
                             bias ? *bias : ieee_bias(exp_bits),
                             subnormals };
    APyFloatData re;
    floating_point_from_double(value, dst, re);
    return APyCFloat(re, dst.exp_bits, dst.man_bits, dst.bias, dst.subnormals);
}

APyCFloat APyCFloat::from_integer(
    const nb::int_& value,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> bias,
    bool subnormals
)
{
    check_exponent_format(exp_bits, "APyCFloat.from_integer");
    check_mantissa_format(man_bits, "APyCFloat.from_integer");

    const exp_t res_bias = bias ? *bias : ieee_bias(exp_bits);
    return APyCFloat(
        APyFloat::from_integer(value, exp_bits, man_bits, res_bias, subnormals)
            .get_data(),
        exp_bits,
        man_bits,
        res_bias,
        subnormals
    );
}

APyCFloat APyCFloat::from_complex(
    std::complex<double> value,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> bias,
    bool subnormals
)
{
    check_exponent_format(exp_bits, "APyCFloat.from_complex");
    check_mantissa_format(man_bits, "APyCFloat.from_complex");

    const APyFloatSpec dst { std::uint8_t(exp_bits),
                             std::uint8_t(man_bits),
                             bias ? *bias : ieee_bias(exp_bits),
                             subnormals };
    const exp_t max_exp = (1u << dst.exp_bits) - 1;
    const int shift = dst.man_bits - 52;
    APyFloatData re, im;
    checked_floating_point_from_double(value.real(), dst, max_exp, shift, re);
    checked_floating_point_from_double(value.imag(), dst, max_exp, shift, im);
    return APyCFloat(re, im, dst.exp_bits, dst.man_bits, dst.bias, dst.subnormals);
}

APyCFloat APyCFloat::from_fixed(
    const APyCFixed& fixed,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> opt_bias,
    bool subnormals
)
{
    check_exponent_format(exp_bits, "APyCFloat.from_fixed");
    check_mantissa_format(man_bits, "APyCFloat.from_fixed");

    const exp_t bias = opt_bias ? *opt_bias : ieee_bias(exp_bits);
    APyFloatData re = floating_point_from_fixed_point(
        fixed.real_cbegin(), // src_cbegin
        fixed.real_cend(),   // src_cend
        fixed.bits(),        // bits
        fixed.int_bits(),    // int_bits
        exp_bits,            // exp_bits
        man_bits,            // man_bits
        bias,
        QuantizationMode::RND_CONV,
        subnormals
    );
    APyFloatData im = floating_point_from_fixed_point(
        fixed.imag_cbegin(), // src_cbegin
        fixed.imag_cend(),   // src_cend
        fixed.bits(),        // bits
        fixed.int_bits(),    // int_bits
        exp_bits,            // exp_bits
        man_bits,            // man_bits
        bias,
        QuantizationMode::RND_CONV,
        subnormals
    );

    return APyCFloat(re, im, exp_bits, man_bits, bias, subnormals);
}

APyCFloat APyCFloat::from_fixed(
    const APyFixed& fixed,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> opt_bias,
    bool subnormals
)
{
    check_exponent_format(exp_bits, "APyCFloat.from_fixed");
    check_mantissa_format(man_bits, "APyCFloat.from_fixed");

    const exp_t bias = opt_bias ? *opt_bias : ieee_bias(exp_bits);
    APyFloatData re = floating_point_from_fixed_point(
        std::begin(fixed._data), // src_cbegin_it
        std::end(fixed._data),   // src_cend_it
        fixed.bits(),            // bits
        fixed.int_bits(),        // int_bits
        exp_bits,                // exp_bits
        man_bits,                // man_bits
        bias,
        QuantizationMode::RND_CONV,
        subnormals
    );

    return APyCFloat(re, exp_bits, man_bits, bias, subnormals);
}

APyCFloat APyCFloat::from_bits(
    const nb::tuple& python_long_int_bit_pattern,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> opt_bias,
    bool subnormals
)
{
    check_exponent_format(exp_bits, "APyCFloat.from_bits");
    check_mantissa_format(man_bits, "APyCFloat.from_bits");
    const exp_t bias = opt_bias ? *opt_bias : ieee_bias(exp_bits);

    APyFloatData real, imag {};

    if (python_long_int_bit_pattern.size() == 0) {
        throw nb::value_error(
            "APyCFloat.from_bits: tuple initializer with zero elements"
        );
    }
    if (python_long_int_bit_pattern.size() == 1) {
        // Single element, real part
        nb::int_ real_bits;
        if (nb::try_cast<nb::int_>(python_long_int_bit_pattern[0], real_bits)) {
            real = APyFloat::from_bits(real_bits, exp_bits, man_bits, bias, subnormals)
                       .get_data();
        } else {
            throw nb::value_error(
                "APyCFloat.from_bits: tuple initializer with non-integer element"
            );
        }
    } else if (python_long_int_bit_pattern.size() == 2) {
        // Two elements, real followed by imaginary part
        nb::int_ real_bits, imag_bits;
        if (nb::try_cast<nb::int_>(python_long_int_bit_pattern[0], real_bits)) {
            real = APyFloat::from_bits(real_bits, exp_bits, man_bits, bias, subnormals)
                       .get_data();
        } else {
            throw nb::value_error(
                "APyCFloat.from_bits: tuple initializer with non-integer element"
            );
        }
        if (nb::try_cast<nb::int_>(python_long_int_bit_pattern[1], imag_bits)) {
            imag = APyFloat::from_bits(imag_bits, exp_bits, man_bits, bias, subnormals)
                       .get_data();
        } else {
            throw nb::value_error(
                "APyCFloat.from_bits: tuple initializer with non-integer element"
            );
        }
    } else {
        throw nb::value_error(
            "APyCFloat.from_bits: tuple initializer with more than two elements"
        );
    }

    return APyCFloat(real, imag, exp_bits, man_bits, bias, subnormals);
}

/* ********************************************************************************** *
 * *                        Binary comparison operators                             * *
 * ********************************************************************************** */

bool APyCFloat::operator==(const APyCFloat& rhs) const
{
    return APyFloat(real(), exp_bits, man_bits, bias, subnormals)
        == APyFloat(rhs.real(), rhs.exp_bits, rhs.man_bits, rhs.bias, rhs.subnormals)
        && APyFloat(imag(), exp_bits, man_bits, bias, subnormals)
        == APyFloat(rhs.imag(), rhs.exp_bits, rhs.man_bits, rhs.bias, rhs.subnormals);
}

bool APyCFloat::operator!=(const APyCFloat& rhs) const { return !(*this == rhs); }

bool APyCFloat::operator==(const APyFloat& rhs) const
{
    return ::is_zero(imag())
        && APyFloat(real(), exp_bits, man_bits, bias, subnormals) == rhs;
}

bool APyCFloat::operator!=(const APyFloat& rhs) const { return !(*this == rhs); }

bool APyCFloat::operator==(double rhs) const
{
    APyFloat rhs_fp(fields_of_double(rhs), 11, 52, 1023);
    return (*this == rhs_fp);
}

bool APyCFloat::operator!=(double rhs) const { return !(*this == rhs); }

bool APyCFloat::operator==(const APyCFixed& rhs) const
{
    if (is_max_exponent(real(), spec()) || is_max_exponent(imag(), spec())) {
        return false;
    }

    return get_real().to_fixed() == rhs.get_real()
        && get_imag().to_fixed() == rhs.get_imag();
}

bool APyCFloat::operator!=(const APyCFixed& rhs) const { return !(*this == rhs); }

bool APyCFloat::operator==(const APyFixed& rhs) const
{
    if (is_max_exponent(real(), spec())) {
        return false;
    }

    return ::is_zero(imag()) && (get_real().to_fixed() == rhs);
}

bool APyCFloat::operator!=(const APyFixed& rhs) const { return !(*this == rhs); }

/* ********************************************************************************** *
 * *                        Binary arithmetic operators                             * *
 * ********************************************************************************** */

APyCFloat APyCFloat::operator+(const APyCFloat& rhs) const
{
    APyCFloat res(promoted_float_spec(spec(), rhs.spec()));
    QuantizationMode qntz = get_float_quantization_mode();

    // Perform the addition
    FloatingPointAdder<> add(spec(), rhs.spec(), res.spec(), qntz);
    add(_data, rhs._data, res._data, /* nitems = */ 2);

    return res;
}

APyCFloat APyCFloat::operator-(const APyCFloat& rhs) const
{
    APyCFloat res(promoted_float_spec(spec(), rhs.spec()));
    QuantizationMode qntz = get_float_quantization_mode();

    // Perform the subtraction
    FloatingPointSubtractor<> sub(spec(), rhs.spec(), res.spec(), qntz);
    sub(_data, rhs._data, res._data, /* nitems = */ 2);

    return res;
}

APyCFloat APyCFloat::operator*(const APyCFloat& rhs) const
{
    APyCFloat res(promoted_float_spec(spec(), rhs.spec()));
    QuantizationMode qntz = get_float_quantization_mode();

    // Perform the product
    ComplexFloatingPointMultiplier<> complex_mul(spec(), rhs.spec(), res.spec(), qntz);
    complex_mul(_data, rhs._data, res._data);

    return res;
}

APyCFloat APyCFloat::operator/(const APyCFloat& rhs) const
{
    APyCFloat res(promoted_float_spec(spec(), rhs.spec()));
    QuantizationMode qntz = get_float_quantization_mode();

    // Perform the division
    ComplexFloatingPointDivider<> complex_div(spec(), rhs.spec(), res.spec(), qntz);
    complex_div(_data, rhs._data, res._data);

    return res;
}

APyCFloat APyCFloat::operator-() const
{
    APyFloatData real_data = real();
    APyFloatData imag_data = imag();
    real_data.sign ^= 1;
    imag_data.sign ^= 1;
    return APyCFloat(real_data, imag_data, exp_bits, man_bits, bias, subnormals);
}

APyCFloat APyCFloat::operator&(const APyCFloat& rhs) const
{
    const FloatingPointLogic<floating_point_logic_and> op(spec(), rhs.spec());
    const auto [e, m, b, sub] = op.result;
    return APyCFloat(op(real(), rhs.real()), op(imag(), rhs.imag()), e, m, b, sub);
}

APyCFloat APyCFloat::operator|(const APyCFloat& rhs) const
{
    const FloatingPointLogic<floating_point_logic_or> op(spec(), rhs.spec());
    const auto [e, m, b, sub] = op.result;
    return APyCFloat(op(real(), rhs.real()), op(imag(), rhs.imag()), e, m, b, sub);
}

APyCFloat APyCFloat::operator^(const APyCFloat& rhs) const
{
    const FloatingPointLogic<floating_point_logic_xor> op(spec(), rhs.spec());
    const auto [e, m, b, sub] = op.result;
    return APyCFloat(op(real(), rhs.real()), op(imag(), rhs.imag()), e, m, b, sub);
}

APyCFloat APyCFloat::operator~() const
{
    APyFloatData real_data = real();
    real_data.sign = !real_data.sign;
    real_data.exp = ~real_data.exp & ((1ULL << exp_bits) - 1);
    real_data.man = ~real_data.man & ((1ULL << man_bits) - 1);

    APyFloatData imag_data = imag();
    imag_data.sign = !imag_data.sign;
    imag_data.exp = ~imag_data.exp & ((1ULL << exp_bits) - 1);
    imag_data.man = ~imag_data.man & ((1ULL << man_bits) - 1);
    return APyCFloat(real_data, imag_data, exp_bits, man_bits, bias, subnormals);
}

/* ********************************************************************************** *
 * *                        Other public member functions                           * *
 * ********************************************************************************** */

APyCFloat APyCFloat::cast(
    std::optional<int> new_exp_bits,
    std::optional<int> new_man_bits,
    std::optional<exp_t> new_bias,
    std::optional<QuantizationMode> quantization,
    std::optional<bool> new_subnormals
) const
{
    const auto actual_exp_bits = new_exp_bits.value_or(exp_bits);
    const auto actual_man_bits = new_man_bits.value_or(man_bits);

    check_exponent_format(actual_exp_bits, "APyCFloat.cast");
    check_mantissa_format(actual_man_bits, "APyCFloat.cast");

    return checked_cast(
        actual_exp_bits,
        actual_man_bits,
        new_bias.value_or(
            new_subnormals && !new_exp_bits && !new_man_bits
                ? bias
                : ieee_bias(actual_exp_bits)
        ),
        quantization ? *quantization : get_float_quantization_mode(),
        new_subnormals.value_or(subnormals)
    );
}

APyCFloat APyCFloat::cast_to_double(std::optional<QuantizationMode> qntz) const
{
    return checked_cast(
        11, 52, 1023, qntz ? *qntz : get_float_quantization_mode(), subnormals
    );
}

APyCFloat APyCFloat::cast_to_single(std::optional<QuantizationMode> qntz) const
{
    return checked_cast(
        8, 23, 127, qntz ? *qntz : get_float_quantization_mode(), subnormals
    );
}

APyCFloat APyCFloat::cast_to_half(std::optional<QuantizationMode> qntz) const
{
    return checked_cast(
        5, 10, 15, qntz ? *qntz : get_float_quantization_mode(), subnormals
    );
}

APyCFloat APyCFloat::cast_to_bfloat16(std::optional<QuantizationMode> qntz) const
{
    return checked_cast(
        8, 7, 127, qntz ? *qntz : get_float_quantization_mode(), subnormals
    );
}

APyCFloat APyCFloat::checked_cast(
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    exp_t bias,
    QuantizationMode qntz,
    bool new_subnormals
) const
{
    const auto qntz_func = get_qntz_func(qntz);
    APyCFloat res(exp_bits, man_bits, bias, new_subnormals);
    res.real() = floating_point_cast(real(), spec(), res.spec(), qntz, qntz_func);
    res.imag() = floating_point_cast(imag(), spec(), res.spec(), qntz, qntz_func);
    return res;
}

std::string APyCFloat::repr() const
{
    return fmt::format(
        "APyCFloat(sign=({}, {}), exp=({}, {}), man=({}, {}), exp_bits={}, "
        "man_bits={}{}{})",
        real().sign ? '1' : '0',
        imag().sign ? '1' : '0',
        real().exp,
        imag().exp,
        real().man,
        imag().man,
        exp_bits,
        man_bits,
        bias == ieee_bias(exp_bits) ? "" : fmt::format(", bias={}", bias),
        subnormals ? "" : ", subnormals=False"
    );
}

std::string APyCFloat::latex() const
{
    const APyFloat real_val(real(), exp_bits, man_bits, bias, subnormals);
    const APyFloat imag_val(imag(), exp_bits, man_bits, bias, subnormals);

    const std::string real_normalized_str = real_val._latex_power_of_two_normalized();
    const std::string imag_normalized_str = imag_val._latex_power_of_two_normalized();
    const bool real_special
        = (real_val.is_inf() || real_val.is_nan() || real_val.is_zero());
    const bool imag_special
        = (imag_val.is_inf() || imag_val.is_nan() || imag_val.is_zero());

    if (real_special && imag_special) {
        // The space between '{} j' is important as it otherwise breaks the LaTeX code
        // for \\infty
        if (imag_normalized_str.substr(0, 1) == "-") {
            // The minus sign is included in the string for the imaginary part
            return fmt::format("${} {} j$", real_normalized_str, imag_normalized_str);
        }
        return fmt::format("${} + {} j$", real_normalized_str, imag_normalized_str);
    }
    const std::string real_integer_str = real_val._latex_power_of_two_integer();
    const std::string imag_integer_str = imag_val._latex_power_of_two_integer();
    const std::string real_dec_str
        = (real_special ? real_normalized_str : real_val.to_fixed().to_string_dec());
    const std::string imag_dec_str
        = (imag_special ? imag_normalized_str : imag_val.to_fixed().to_string_dec());

    if (imag_normalized_str.substr(0, 1) == "-") {
        // The minus sign is included in the string for the imaginary part
        return fmt::format(
            "${} {} j = {} {} j = {} {} j$",
            real_normalized_str,
            imag_normalized_str,
            real_integer_str,
            imag_integer_str,
            real_dec_str,
            imag_dec_str
        );
    }
    return fmt::format(
        "${} + {} j = {} + {} j = {} + {} j$",
        real_normalized_str,
        imag_normalized_str,
        real_integer_str,
        imag_integer_str,
        real_dec_str,
        imag_dec_str
    );
}

std::complex<double> APyCFloat::to_complex() const
{
    return std::complex<double>(
        APyFloat(real(), exp_bits, man_bits, bias, subnormals).to_double(),
        APyFloat(imag(), exp_bits, man_bits, bias, subnormals).to_double()
    );
}

nb::tuple APyCFloat::to_bits() const
{
    return nb::make_tuple(
        apyfloat_to_bits(real(), exp_bits, man_bits),
        apyfloat_to_bits(imag(), exp_bits, man_bits)
    );
}

std::string APyCFloat::to_string(int base) const
{
    switch (base) {
    case 10:
        return to_string_dec();
        break;
    default:
        auto msg = fmt::format("APyCFloat.__str__: base={} is not supported", base);
        throw nb::value_error(msg.c_str());
        break;
    }
}

std::string APyCFloat::to_string_dec() const
{
    auto&& cplx_str = complex_floating_point_to_str_dec(real(), imag(), spec());
    return fmt::format("({})", cplx_str);
}

std::string APyCFloat::to_string_hex() const
{
    throw NotImplementedException("APyCFloat::to_string_hex()");
}

std::string APyCFloat::to_string_oct() const
{
    throw NotImplementedException("APyCFloat::to_string_oct()");
}

bool APyCFloat::is_identical(const nb::object& other, bool ignore_zero_sign) const
{
    if (!nb::isinstance<APyCFloat>(other)) {
        return false;
    } else {
        auto&& other_scalar = nb::cast<APyCFloat>(other);
        if (ignore_zero_sign) {
            if (is_zero() && other_scalar.is_zero()) {
                return spec() == other_scalar.spec();
            } else if (::is_zero(real()) && ::is_zero(other_scalar.real())) {
                return spec() == other_scalar.spec() && imag() == other_scalar.imag();
            } else if (::is_zero(imag()) && ::is_zero(other_scalar.imag())) {
                return spec() == other_scalar.spec() && real() == other_scalar.real();
            }
        }

        return spec() == other_scalar.spec() && real() == other_scalar.real()
            && imag() == other_scalar.imag();
    }
}

APyFloat APyCFloat::get_real() const
{
    APyFloat result(exp_bits, man_bits, bias, subnormals);
    result.set_data(real());
    return result;
}

APyFloat APyCFloat::get_imag() const
{
    APyFloat result(exp_bits, man_bits, bias, subnormals);
    result.set_data(imag());
    return result;
}

APyCFloat APyCFloat::one(
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    std::optional<exp_t> bias,
    bool subnormals
)
{
    return from_double(1.0, exp_bits, man_bits, bias, subnormals);
}

std::tuple<APyFloatSpec::Tuple, std::array<APyFloatData::Tuple, 2>>
APyCFloat::python_pickle() const
{
    return std::make_tuple(
        spec().to_tuple(),
        std::array<APyFloatData::Tuple, 2> { _data[0].to_tuple(), _data[1].to_tuple() }
    );
}

void APyCFloat::python_unpickle(
    APyCFloat* apycfloat_ptr,
    const std::tuple<APyFloatSpec::Tuple, std::array<APyFloatData::Tuple, 2>>& state
)
{
    auto&& [spec, data] = state;
    const auto [exp_bits, man_bits, bias, subnormals] = APyFloatSpec::from_tuple(spec);
    check_exponent_format(exp_bits, "APyCFloat.__setstate__");
    check_mantissa_format(man_bits, "APyCFloat.__setstate__");
    auto&& re = APyFloatData::from_tuple(data[0]);
    auto&& im = APyFloatData::from_tuple(data[1]);
    new (apycfloat_ptr) APyCFloat(re, im, exp_bits, man_bits, bias, subnormals);
}

APyCFloat APyCFloat::conj() const
{
    APyCFloat res = *this;
    res.imag().sign ^= true;
    return res;
}
