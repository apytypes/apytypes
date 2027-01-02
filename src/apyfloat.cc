#include "apyfloat.h"
#include "apyfixed.h"
#include "apyfloat_util.h"
#include "apytypes_util.h"
#include "ieee754.h"
#include "python_util.h"

// Python object access through Nanobind
#include <nanobind/nanobind.h>
#include <tuple>
#include <variant>
namespace nb = nanobind;

#include <algorithm>
#include <cassert>
#include <cmath>
#include <fmt/format.h>
#include <limits>

/* **********************************************************************************
 * * Constructors                                                                   *
 * **********************************************************************************
 */

void APyFloat::create_in_place(
    APyFloat* apyfloat,
    int sign,
    exp_t exp,
    man_t man,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> bias,
    bool subnormals
)
{
    check_exponent_format(exp_bits, "APyFloat.__init__");
    check_mantissa_format(man_bits, "APyFloat.__init__");

    new (apyfloat) APyFloat(sign, exp, man, exp_bits, man_bits, bias, subnormals);
}

APyFloat::APyFloat(
    bool sign,
    exp_t exp,
    man_t man,
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    std::optional<exp_t> bias,
    bool subnormals
)
    : exp_bits(exp_bits)
    , man_bits(man_bits)
    , bias(bias ? *bias : ieee_bias())
    , subnormals(subnormals)
    , sign(sign)
    , exp(exp)
    , man(!subnormals && !exp ? 0 : man)
{
}

APyFloat::APyFloat(
    bool sign,
    exp_t exp,
    man_t man,
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    exp_t bias,
    bool subnormals
)
    : exp_bits(exp_bits)
    , man_bits(man_bits)
    , bias(bias)
    , subnormals(subnormals)
    , sign(sign)
    , exp(exp)
    , man(!subnormals && !exp ? 0 : man)
{
}

APyFloat::APyFloat(
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    std::optional<exp_t> bias,
    bool subnormals
)
    : exp_bits(exp_bits)
    , man_bits(man_bits)
    , bias(bias ? *bias : ieee_bias())
    , subnormals(subnormals)
    , sign(false)
    , exp(0)
    , man(0)
{
}

APyFloat::APyFloat(
    std::uint8_t exp_bits, std::uint8_t man_bits, exp_t bias, bool subnormals
)
    : exp_bits(exp_bits)
    , man_bits(man_bits)
    , bias(bias)
    , subnormals(subnormals)
    , sign(false)
    , exp(0)
    , man(0)
{
}

APyFloat::APyFloat(
    const APyFloatData& data,
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    exp_t bias,
    bool subnormals
)
    : exp_bits(exp_bits)
    , man_bits(man_bits)
    , bias(bias)
    , subnormals(subnormals)
    , sign(data.sign)
    , exp(data.exp)
    , man(!subnormals && !data.exp ? 0 : data.man)
{
}

/* **********************************************************************************
 * * Methods for conversions                                                        *
 * **********************************************************************************
 */

APyFloat APyFloat::from_number(
    const nb::object& py_obj,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> bias,
    bool subnormals
)
{
    if (auto integer = integer_scalar(py_obj)) {
        return APyFloat::from_integer(*integer, exp_bits, man_bits, bias, subnormals);
    } else if (PyFloat_Check(py_obj.ptr())) {
        return APyFloat::from_double(
            PyFloat_AS_DOUBLE(py_obj.ptr()), exp_bits, man_bits, bias, subnormals
        );
    } else if (nb::isinstance<APyFixed>(py_obj)) {
        const auto d = static_cast<APyFixed>(nb::cast<APyFixed>(py_obj));
        return APyFloat::from_fixed(d, exp_bits, man_bits, bias, subnormals);
    } else if (nb::isinstance<APyFloat>(py_obj)) {
        const auto d = static_cast<APyFloat>(nb::cast<APyFloat>(py_obj));
        return d.cast(
            exp_bits, man_bits, bias, QuantizationMode::RND_CONV, subnormals
        ); // TIES_EVEN
    } else {
        const nb::type_object type = nb::cast<nb::type_object>(py_obj.type());
        const nb::str type_string = nb::str(type);
        throw std::domain_error(
            std::string("Non supported type: ") + type_string.c_str()
        );
    }
}

APyFloat APyFloat::from_double(
    double value, int exp_bits, int man_bits, std::optional<exp_t> bias, bool subnormals
)
{
    check_exponent_format(exp_bits, "APyFloat.from_float");
    check_mantissa_format(man_bits, "APyFloat.from_float");

    const APyFloatSpec dst { std::uint8_t(exp_bits),
                             std::uint8_t(man_bits),
                             bias ? *bias : ieee_bias(exp_bits),
                             subnormals };
    APyFloatData data;
    floating_point_from_double(value, dst, data);
    return APyFloat(data, dst.exp_bits, dst.man_bits, dst.bias, dst.subnormals);
}

APyFloat APyFloat::from_integer(
    const nb::int_ value,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> opt_bias,
    bool subnormals
)
{
    check_exponent_format(exp_bits, "APyFloat.from_integer");
    check_mantissa_format(man_bits, "APyFloat.from_integer");

    const exp_t bias = opt_bias ? *opt_bias : ieee_bias(exp_bits);
    // Binary64 represents this entire integer interval exactly. Round only once,
    // to the destination format, without allocating an intermediate APyFixed.
    int overflow;
    const auto n = PyLong_AsLongLongAndOverflow(value.ptr(), &overflow);
    if (n == -1 && PyErr_Occurred()) {
        throw nb::python_error();
    }
    constexpr auto exact = 1LL << 53;
    if (!overflow && n >= -exact && n <= exact) {
        const APyFloatSpec dst {
            std::uint8_t(exp_bits), std::uint8_t(man_bits), bias, subnormals
        };
        APyFloatData data;
        floating_point_from_double(double(n), dst, data);
        return APyFloat(data, dst.exp_bits, dst.man_bits, bias, subnormals);
    }

    APyFixed apyfixed = APyFixed::from_unspecified_integer(value);
    APyFloatData data = floating_point_from_fixed_point(
        std::begin(apyfixed._data), // src_cbegin
        std::end(apyfixed._data),   // src_cend_it
        apyfixed.bits(),            // bits
        apyfixed.int_bits(),        // int_bits
        exp_bits,                   // exp_bits
        man_bits,                   // man_bits
        bias,
        QuantizationMode::RND_CONV,
        subnormals
    );

    return APyFloat {
        data, std::uint8_t(exp_bits), std::uint8_t(man_bits), bias, subnormals
    };
}

APyFloat APyFloat::comparison_integer(const nb::int_& value)
{
    int overflow;
    const auto n = PyLong_AsLongLongAndOverflow(value.ptr(), &overflow);
    if (n == -1 && PyErr_Occurred()) {
        throw nb::python_error();
    }
    constexpr auto exact = 1LL << 53;
    if (!overflow && n >= -exact && n <= exact) {
        return from_double(double(n), 11, 52);
    }

    // One extra bit, jammed if any lower bit was set, distinguishes an
    // integer between two representable values from either endpoint.
    constexpr auto bits = _MAN_LIMIT_BITS + 1;
    const auto fixed = APyFixed::from_unspecified_integer(value);
    const auto data = floating_point_from_fixed_point(
        fixed._data.begin(),
        fixed._data.end(),
        fixed.bits(),
        fixed.int_bits(),
        32,
        bits,
        1,
        QuantizationMode::JAM_UNBIASED
    );
    return APyFloat(data, 32, bits, 1);
}

APyFloat APyFloat::from_fixed(
    const APyFixed& apyfixed,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> opt_bias,
    bool subnormals
)
{
    check_exponent_format(exp_bits, "APyFloat.from_fixed");
    check_mantissa_format(man_bits, "APyFloat.from_fixed");

    const exp_t bias = opt_bias ? *opt_bias : APyFloat::ieee_bias(exp_bits);
    APyFloatData data = floating_point_from_fixed_point(
        std::begin(apyfixed._data), // src_cbegin
        std::end(apyfixed._data),   // src_cend_it
        apyfixed.bits(),            // bits
        apyfixed.int_bits(),        // int_bits
        exp_bits,                   // exp_bits
        man_bits,                   // man_bits
        bias,
        QuantizationMode::RND_CONV,
        subnormals
    );

    return APyFloat {
        data, std::uint8_t(exp_bits), std::uint8_t(man_bits), bias, subnormals
    };
}

APyFloat APyFloat::cast(
    std::optional<int> new_exp_bits,
    std::optional<int> new_man_bits,
    std::optional<exp_t> new_bias,
    std::optional<QuantizationMode> arg_qntz,
    std::optional<bool> new_subnormals
) const
{
    const auto actual_exp_bits = new_exp_bits.value_or(exp_bits);
    const auto actual_man_bits = new_man_bits.value_or(man_bits);
    check_exponent_format(actual_exp_bits, "APyFloat.cast");
    check_mantissa_format(actual_man_bits, "APyFloat.cast");

    const auto actual_bias = new_bias.value_or(
        new_subnormals && !new_exp_bits && !new_man_bits ? bias
                                                         : ieee_bias(actual_exp_bits)
    );
    const auto qntz = arg_qntz ? *arg_qntz : get_float_quantization_mode();
    return checked_cast(
        actual_exp_bits,
        actual_man_bits,
        actual_bias,
        qntz,
        new_subnormals.value_or(subnormals)
    );
}

APyFloat APyFloat::checked_cast(
    std::uint8_t new_exp_bits,
    std::uint8_t new_man_bits,
    exp_t new_bias,
    QuantizationMode qntz,
    bool new_subnormals
) const
{
    APyFloat res(new_exp_bits, new_man_bits, new_bias, new_subnormals);
    APyFloatData data = floating_point_cast(
        get_data(), spec(), res.spec(), qntz, get_qntz_func(qntz)
    );
    res.set_data(data);
    return res;
}

double APyFloat::to_double() const
{
    double res {};
    const APyFloat apytypes_d = checked_cast(11, 52, 1023, QuantizationMode::RND_CONV);
    set_sign_of_double(res, apytypes_d.sign);
    set_exp_of_double(res, apytypes_d.exp);
    set_man_of_double(res, apytypes_d.man);
    return res;
}

APyFloat::operator double() const { return to_double(); }

// Function to create a Python fractions.Fraction object
nb::object APyFloat::to_fraction() const
{
    if (is_nan()) {
        throw std::domain_error("Cannot convert NaN to Fraction");
    }
    if (is_inf()) {
        throw std::overflow_error("Cannot convert infinity to Fraction");
    }
    return to_fixed().to_fraction();
}

// Function to create a (numerator-denominator)-tuple
nb::object APyFloat::as_integer_ratio() const
{
    if (is_nan()) {
        throw std::domain_error("Cannot convert NaN to Fraction");
    }
    if (is_inf()) {
        throw std::overflow_error("Cannot convert infinity to Fraction");
    }
    return to_fixed().as_integer_ratio();
}

APyFloat APyFloat::from_bits(
    nb::int_ python_long_int_bit_pattern,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> bias,
    bool subnormals
)
{
    check_exponent_format(exp_bits, "APyFloat.from_bits");
    check_mantissa_format(man_bits, "APyFloat.from_bits");

    APyFloat f(exp_bits, man_bits, bias, subnormals);
    return f.update_from_bits(python_long_int_bit_pattern);
}

//! Create a floating-point object with the value one.
APyFloat APyFloat::one(
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    std::optional<exp_t> bias,
    bool subnormals
)
{
    return from_double(1.0, exp_bits, man_bits, bias, subnormals);
}

APyFloat& APyFloat::update_from_bits(nb::int_ python_long_int_bit_pattern)
{
    auto data_vec = python_long_to_limb_vec(python_long_int_bit_pattern);
    std::uint64_t low = limb_vector_to_uint64(data_vec, 0);
    const int exp_man_bits = man_bits + exp_bits;
    man = low & man_mask();

    low >>= man_bits;
    if (exp_man_bits < 64) {
        exp = low & exp_mask();
        sign = (low >> exp_bits) & 1;
    } else {       // Two 64-bit numbers needed (potentially)
        exp = low; // Sign will not be present here
        const int exp_bits_done = 64 - man_bits;
        const int bits_left = exp_man_bits - 64;

        std::uint64_t high = 0;
        if constexpr (APY_LIMB_SIZE_BITS == 64) {
            if (data_vec.size() > 1) {
                high = limb_vector_to_uint64(data_vec, 1);
            }
        } else { // APY_LIMB_SIZE_BITS == 32
            if (data_vec.size() > 2) {
                high = limb_vector_to_uint64(data_vec, 2);
            }
        }

        exp |= (high << exp_bits_done) & exp_mask();
        sign = (high >> bits_left) & 1;
    }
    if (!subnormals && !exp)
        man = 0;
    return *this;
}

nb::int_ APyFloat::to_bits() const
{
    return apyfloat_to_bits({ sign, exp, man }, exp_bits, man_bits);
}

int APyFloat::hdl_slice_bound_or_default(
    const nb::object& bound, int default_value, const char* bound_name
)
{
    if (bound.is_none()) {
        return default_value;
    }

    try {
        return nb::cast<int>(bound);
    } catch (const nb::cast_error&) {
        PyErr_Format(
            PyExc_TypeError,
            "APyFloat.__getitem__: slice %s must be int or None",
            bound_name
        );
        throw nb::python_error();
    }
}

int APyFloat::get_bit_value(int index) const
{
    if (index < -man_bits || index > exp_bits) {
        PyErr_Format(
            PyExc_IndexError,
            "APyFloat bit index %d out of range [%d, %d]",
            index,
            -man_bits,
            exp_bits
        );
        throw nb::python_error();
    }

    if (index < 0) {
        const int mantissa_bit_index = index + man_bits;
        return (man >> mantissa_bit_index) & man_t(1);
    }

    if (index == exp_bits) {
        return sign;
    }

    return (exp >> index) & exp_t(1);
}

nb::int_ APyFloat::get_hdl_bit_range(const nb::slice& index) const
{
    nb::object start_obj = index.attr("start");
    nb::object stop_obj = index.attr("stop");
    nb::object step_obj = index.attr("step");

    if (!step_obj.is_none()) {
        PyErr_SetString(
            PyExc_ValueError,
            "APyFloat.__getitem__: HDL-style slices do not support an explicit step"
        );
        throw nb::python_error();
    }

    const int min_index = -man_bits;
    const int max_index = exp_bits;

    const int msb = hdl_slice_bound_or_default(start_obj, max_index, "start");
    const int lsb = hdl_slice_bound_or_default(stop_obj, min_index, "stop");

    if (msb < min_index || msb > max_index) {
        PyErr_Format(
            PyExc_IndexError,
            "APyFloat slice start %d out of range [%d, %d]",
            msb,
            min_index,
            max_index
        );
        throw nb::python_error();
    }

    if (lsb < min_index || lsb > max_index) {
        PyErr_Format(
            PyExc_IndexError,
            "APyFloat slice stop %d out of range [%d, %d]",
            lsb,
            min_index,
            max_index
        );
        throw nb::python_error();
    }

    if (msb < lsb) {
        PyErr_Format(
            PyExc_ValueError,
            "APyFloat.__getitem__: invalid HDL-style slice [%d:%d], expected start >= "
            "stop",
            msb,
            lsb
        );
        throw nb::python_error();
    }

    const int result_bits = msb - lsb + 1;
    const int source_lsb_raw = lsb + man_bits;

    // Build the raw bit layout directly from APyFloat fields:
    // [mantissa (LSBs)] [exponent] [sign]
    const std::uint64_t man_field = std::uint64_t(man & man_mask());
    const std::uint64_t exp_field = std::uint64_t(exp & exp_mask());
    std::uint64_t raw_lo64 = man_field;
    std::uint64_t raw_hi64 = 0;

    // man_bits is always <= 61
    raw_lo64 |= exp_field << man_bits;
    if ((man_bits + exp_bits) > 64) {
        raw_hi64 |= exp_field >> (64 - man_bits);
    }

    const int sign_raw_index = man_bits + exp_bits;
    if (sign) {
        if (sign_raw_index < 64) {
            raw_lo64 |= std::uint64_t(1) << sign_raw_index;
        } else {
            raw_hi64 |= std::uint64_t(1) << (sign_raw_index - 64);
        }
    }

#if COMPILER_LIMB_SIZE == 64
    const auto mask_nbits = [](int n) -> std::uint64_t {
        if (n >= 64) {
            return ~std::uint64_t(0);
        }
        return (std::uint64_t(1) << n) - 1;
    };

    const auto extract_u64 = [&](int source_lsb, int width) -> std::uint64_t {
        if (source_lsb < 64) {
            const std::uint64_t lo = raw_lo64 >> source_lsb;
            if (source_lsb + width <= 64) {
                return lo & mask_nbits(width);
            }
            const std::uint64_t hi = raw_hi64 << (64 - source_lsb);
            return (lo | hi) & mask_nbits(width);
        }

        return (raw_hi64 >> (source_lsb - 64)) & mask_nbits(width);
    };

    // APyFloat has at most 97 bits, so the result fits in at most two 64-bit limbs.
    if (result_bits <= 64) {
        return nb::int_(extract_u64(source_lsb_raw, result_bits));
    }

    std::vector<apy_limb_t> result(2, apy_limb_t(0));
    result[0] = apy_limb_t(extract_u64(source_lsb_raw, 64));
    result[1] = apy_limb_t(extract_u64(source_lsb_raw + 64, result_bits - 64));

    return python_limb_vec_to_long(
        result.begin(), result.end(), false, static_cast<unsigned>(result_bits)
    );
#elif COMPILER_LIMB_SIZE == 32
    const auto mask_nbits = [](int n) -> std::uint64_t {
        if (n >= 64) {
            return ~std::uint64_t(0);
        }
        return (std::uint64_t(1) << n) - 1;
    };

    const auto extract_u64 = [&](int source_lsb, int width) -> std::uint64_t {
        if (source_lsb < 64) {
            const std::uint64_t lo = raw_lo64 >> source_lsb;
            if (source_lsb + width <= 64) {
                return lo & mask_nbits(width);
            }
            const std::uint64_t hi = raw_hi64 << (64 - source_lsb);
            return (lo | hi) & mask_nbits(width);
        }

        return (raw_hi64 >> (source_lsb - 64)) & mask_nbits(width);
    };

    // APyFloat has at most 97 bits, so the result fits in at most four 32-bit limbs.
    if (result_bits <= 32) {
        return nb::int_(std::uint32_t(extract_u64(source_lsb_raw, result_bits)));
    }

    if (result_bits <= 64) {
        return nb::int_(extract_u64(source_lsb_raw, result_bits));
    }

    const std::uint64_t lo64 = extract_u64(source_lsb_raw, 64);
    const std::uint64_t hi64 = extract_u64(source_lsb_raw + 64, result_bits - 64);

    std::vector<apy_limb_t> result(4, apy_limb_t(0));
    result[0] = apy_limb_t(lo64 & 0xFFFFFFFFu);
    result[1] = apy_limb_t(lo64 >> 32);
    result[2] = apy_limb_t(hi64 & 0xFFFFFFFFu);
    result[3] = apy_limb_t(hi64 >> 32);

    return python_limb_vec_to_long(
        result.begin(), result.end(), false, static_cast<unsigned>(result_bits)
    );
#else
#error "APyFloat.__getitem__: unsupported limb size configuration"
#endif
}

std::string APyFloat::str() const
{
    // NOTE: Python, unlike C++, unconditionally encodes the string of a floating-point
    // NaN without a minus sign.
    if (is_nan()) {
        return "nan";
    } else {
        return fmt::format("{:}", to_double());
    }
}

std::string APyFloat::repr() const
{
    std::string str = "APyFloat(sign=" + std::to_string(static_cast<int>(sign))
        + ", exp=" + std::to_string(exp) + ", man=" + std::to_string(man)
        + ", exp_bits=" + std::to_string(exp_bits)
        + ", man_bits=" + std::to_string(man_bits)
        + (bias == ieee_bias() ? std::string() : ", bias=" + std::to_string(bias))
        + (subnormals ? "" : ", subnormals=False") + ")";
    return str;
}

std::string APyFloat::latex() const
{
    if (is_nan()) {
        return "$\\textrm{NaN}$";
    } else if (is_inf()) {
        if (get_sign()) {
            return "$-\\infty$";
        } else {
            return "$\\infty$";
        }
    } else if (is_zero()) {
        if (get_sign()) {
            return "$-0$";
        } else {
            return "$0$";
        }
    }

    return fmt::format(
        "${} = {} = {}$",
        _latex_power_of_two_normalized(),
        _latex_power_of_two_integer(),
        to_fixed().to_string_dec()
    );
}

std::string APyFloat::_latex_power_of_two_normalized() const
{
    std::string str = (sign ? "-" : "");

    if (is_nan()) {
        return "\\textrm{NaN}";
    } else if (is_inf()) {
        return str + "\\infty";
    } else if (is_zero()) {
        return str + "0";
    }

    if (is_normal()) {
        str += "\\left(1 + ";
    }
    str += "\\frac{" + std::to_string(man) + "}{2^{" + std::to_string(man_bits) + "}}";
    if (is_normal()) {
        str += "\\right)";
    }
    str += "2^{";
    if (is_normal()) {
        str += std::to_string(exp);
    } else {
        str += "1";
    }
    str += "-" + std::to_string(bias) + "}";
    return str;
}

std::string APyFloat::_latex_power_of_two_integer() const
{
    std::string str = (sign ? "-" : "");

    if (is_nan()) {
        return "\\textrm{NaN}";
    } else if (is_inf()) {
        return str + "\\infty";
    } else if (is_zero()) {
        return str + "0";
    }

    str += std::to_string(true_man()) + "\\times 2^{"
        + std::to_string(true_exp() - man_bits) + "}";

    return str;
}

APyFixed APyFloat::to_fixed() const
{
    if (is_nan()) {
        throw nb::value_error("Cannot convert nan to fixed-point");
    } else if (is_inf()) {
        throw nb::value_error("Cannot convert inf to fixed-point");
    } else if (is_zero()) {
        return APyFixed(1, 1, std::vector<apy_limb_t>({ 0 }));
    }

    APyFixed res(man_bits + 2, 2, { UINT64_TO_LIMB(true_man()) });
    if (sign) {
        res = -res;
    }
    const exp_t exponent = true_exp();
    if (exponent <= 0) {
        res >>= -exponent;
    } else {
        res <<= exponent;
    }
    return res;
}

nb::int_ APyFloat::to_integer() const
{
    if (is_nan()) {
        throw nb::value_error("cannot convert float NaN to integer");
    }
    if (is_inf()) {
        PyErr_SetString(
            PyExc_OverflowError, "cannot convert float infinity to integer"
        );
        throw nb::python_error();
    }
    // is_zero covers the case when the bias is zero
    if (true_exp() < 0 || is_zero()) {
        return nb::int_(0);
    }

    const std::int64_t shift = true_exp() - man_bits;
    const nb::int_ significand(true_man());
    const nb::int_ shift_amount(shift < 0 ? -shift : shift);
    nb::object result
        = shift < 0 ? significand >> shift_amount : significand << shift_amount;
    if (sign) {
        result = -result;
    }
    return nb::cast<nb::int_>(result);
}

std::tuple<APyFloatSpec::Tuple, APyFloatData::Tuple> APyFloat::python_pickle() const
{
    return std::make_tuple(spec().to_tuple(), get_data().to_tuple());
}

void APyFloat::python_unpickle(
    APyFloat* apyfloat_ptr,
    const std::tuple<APyFloatSpec::Tuple, APyFloatData::Tuple>& state
)
{
    auto&& [spec, data] = state;
    auto&& [sign, exp, man] = data;
    const auto [exp_bits, man_bits, bias, subnormals] = APyFloatSpec::from_tuple(spec);
    check_exponent_format(exp_bits, "APyFloat.__setstate__");
    check_mantissa_format(man_bits, "APyFloat.__setstate__");
    new (apyfloat_ptr) APyFloat(sign, exp, man, exp_bits, man_bits, bias, subnormals);
}

/* ******************************************************************************
 * * Arithmetic operators                                                       *
 * ******************************************************************************
 */

namespace {
constexpr auto ties_even = QuantizationMode::RND_CONV;

template <bool Subtract>
APyFloatData
scalar_add_sub(const APyFloatSpec& s, const APyFloatData& x, const APyFloatData& y)
{
    APyFloatData z;
    _FloatingPointAddSubSameWl<Subtract>(s, s, s, ties_even)
        .template add_rounded<ties_even>(&x, &y, &z);
    return z;
}

APyFloatData
scalar_multiply(const APyFloatSpec& s, const APyFloatData& x, const APyFloatData& y)
{
    const man_t one = man_t(1) << s.man_bits;
    const exp_t max_exp = (1U << s.exp_bits) - 1;
    if (x.exp && y.exp && x.exp < max_exp && y.exp < max_exp && (x.man | y.man) < one
        && s.man_bits) {
        // The exact product is in [1, 4). Remove its leading bit and round
        // directly, without introducing the extra bits needed for subnormals.
        const man_t product = (one | x.man) * (one | y.man);
        const bool carry = product >= 2 * one * one;
        const auto exp = std::int64_t(x.exp) + y.exp - s.bias + carry;
        if (exp > 0 && exp < max_exp) {
            const int shift = s.man_bits + carry;
            man_t man = product - (one << shift);
            exp_t rounded_exp = exp_t(exp);
            _qntz_func<ties_even>(
                man,
                rounded_exp,
                max_exp,
                shift,
                x.sign != y.sign,
                one,
                (man_t(1) << (shift - 1)) - 1
            );
            return { x.sign != y.sign, rounded_exp, man };
        }
    }

    APyFloatData z;
    _FloatingPointMultiplierShort(s, s, s, ties_even)
        .multiply_rounded<ties_even>(&x, &y, &z);
    return z;
}

APyFloatData
scalar_divide(const APyFloatSpec& s, const APyFloatData& x, const APyFloatData& y)
{
    const exp_t max_exp = (1U << s.exp_bits) - 1;
    const man_t one = man_t(1) << s.man_bits;
    APyFloatData z;
    if (x.exp && y.exp && x.exp < max_exp && y.exp < max_exp && (x.man | y.man) < one) {
        const man_t mx = one | x.man;
        const man_t my = one | y.man;
        const auto exp = std::int64_t(x.exp) - y.exp + s.bias;
        const bool sign = x.sign != y.sign;
        if (s.man_bits < _MAN_T_SIZE_BITS / 2) {
            using Narrow = WordMantissaDivision<false>;
            if (Narrow::try_divide_normal(z, mx, my, exp, max_exp, sign, s)) {
                return z;
            }
        } else {
            using Wide = WordMantissaDivision<true>;
            if (Wide::try_divide_normal(z, mx, my, exp, max_exp, sign, s)) {
                return z;
            }
        }
    }

    FloatingPointDivider<>(s, s, s, ties_even)(x, y, z);
    return z;
}

template <class Kernel, unsigned MaxManBits, auto Compute>
APyFloat scalar_binary(const APyFloat& lhs, const APyFloat& rhs)
{
    const auto a = lhs.spec();
    const auto b = rhs.spec();
    const auto qntz = get_float_quantization_mode();
    if (qntz == ties_even && a.man_bits <= MaxManBits && a == b) {
        const auto z = Compute(a, lhs.get_data(), rhs.get_data());
        return APyFloat(z, a.exp_bits, a.man_bits, a.bias, a.subnormals);
    }

    const auto dst = promoted_float_spec(a, b);
    APyFloatData z;
    Kernel(a, b, dst, qntz)(lhs.get_data(), rhs.get_data(), z);
    return APyFloat(z, dst.exp_bits, dst.man_bits, dst.bias, dst.subnormals);
}
} // namespace

APyFloat APyFloat::operator+(const APyFloat& rhs) const
{
    return scalar_binary<
        FloatingPointAdder<>,
        _MAN_T_SIZE_BITS - 5,
        scalar_add_sub<false>>(*this, rhs);
}

APyFloat APyFloat::operator-(const APyFloat& rhs) const
{
    return scalar_binary<
        FloatingPointSubtractor<>,
        _MAN_T_SIZE_BITS - 5,
        scalar_add_sub<true>>(*this, rhs);
}

APyFloat& APyFloat::operator+=(const APyFloat& rhs)
{
    QuantizationMode qntz = get_float_quantization_mode();
    APyFloatData res_data;
    auto add = FloatingPointAdder<>(spec(), rhs.spec(), spec(), qntz);
    add(get_data(), rhs.get_data(), res_data);
    set_data(res_data);
    return *this;
}

APyFloat APyFloat::operator*(const APyFloat& rhs) const
{
    return scalar_binary<
        FloatingPointMultiplier<>,
        _MAN_LIMIT_BITS / 2,
        scalar_multiply>(*this, rhs);
}

APyFloat APyFloat::operator/(const APyFloat& rhs) const
{
    return scalar_binary<FloatingPointDivider<>, _MAN_LIMIT_BITS, scalar_divide>(
        *this, rhs
    );
}

/* ******************************************************************************
 * * Mathematical functions *
 * ******************************************************************************
 */

APyFloat APyFloat::pow(const APyFloat& x, const APyFloat& y)
{
    (void)x;
    (void)y;
    throw NotImplementedException(
        "Not implemented: APyFloat to the power of another APyFloat."
    );
}

APyFloat APyFloat::pown(const APyFloat& x, int n)
{
    if (n < 0) {
        throw NotImplementedException("Not implemented: power with negative integers.");
    }

    // Handling of special cases based on the 754-2019 standard
    if (x.is_nan() || (n == 1)) {
        return x;
    }

    if (n == 0) {
        return one(x.exp_bits, x.man_bits, x.bias, x.subnormals);
    }

    // Early exit for one of the most common cases
    if (n == 2) {
        return x * x;
    }

    const bool sign = x.sign && (n & 1);
    if (x.is_zero()) {
        return x.construct_zero(sign);
    }
    if (x.is_inf()) {
        return x.construct_inf(sign);
    }

    const auto mode = get_float_quantization_mode();
    const auto max_exp = x.max_exponent();
    const auto one_bit = x.leading_one();
    const auto mx = x.true_man();
    const auto result = [&](APyFloatData data) {
        return APyFloat(data, x.exp_bits, x.man_bits, x.bias, x.subnormals);
    };
    const auto overflow
        = [&]() { return result(float_overflow(sign, max_exp, one_bit, mode)); };
    const auto underflow
        = [&]() { return result(float_underflow(sign, x.man_bits, mode)); };

    // The integer significand is scaled by 2**(true_exp - man_bits),
    // including for subnormals. Normalize its exact power only once.
    const std::int64_t base_exp = x.true_exp() * n + x.bias;
    if (!x.man_bits || std::uint64_t(n) * bit_width(mx) <= _MAN_T_SIZE_BITS) {
        const auto power = ipow(mx, n);
        const int top = int(bit_width(power)) - 1;
        const auto exp = base_exp + top - std::int64_t(n) * x.man_bits;
        if (exp >= max_exp) {
            return overflow();
        }
        if (exp <= 0) {
            if (!x.subnormals)
                return result({ sign, 0, 0 });
            return result(round_subnormal(
                sign,
                power,
                top - x.man_bits + 1 - exp,
                max_exp,
                x.man_bits,
                mode,
                get_qntz_func(mode)
            ));
        }
        if (!x.man_bits) {
            // The significand is exactly one. TRN_MAG still adds a local ULP
            // for a negative result, carrying straight into the exponent.
            return result(
                { sign, exp_t(exp + (sign && mode == QuantizationMode::TRN_MAG)), 0 }
            );
        }
        APyFloatData out { sign, exp_t(exp), power ^ (man_t(1) << top) };
        const int shift = top - x.man_bits;
        const auto sticky = shift > 0 ? (man_t(1) << (shift - 1)) - 1 : 0;
        get_qntz_func(mode, true)(
            out.man, out.exp, max_exp, shift, sign, one_bit, sticky
        );
        return result(out);
    }

    const APyFixed significand(2 + x.man_bits, 2, { UINT64_TO_LIMB(mx) });
    auto power = significand.ipow(n);
    const int shift = power.int_bits() - int(power.leading_zeros()) - 1;
    auto exp = base_exp + shift;
    if (exp >= max_exp) {
        return overflow();
    }
    if (!x.subnormals && exp <= 0)
        return result({ sign, 0, 0 });
    const auto half_min_exp = -std::int64_t(x.man_bits);
    if (exp < half_min_exp) {
        if (mode != QuantizationMode::STOCH_WEIGHTED) {
            return underflow();
        }
        if (!weighted_passes_zeros(half_min_exp - exp)) {
            return result({ sign, 0, 0 });
        }
        exp = half_min_exp;
    }
    power >>= shift + (exp <= 0 ? 1 - int(exp) : 0);
    quantize_apymantissa(power, sign, x.man_bits, mode);
    auto man = power.get_lsbs();
    if (mode == QuantizationMode::TRN_MAG && sign) {
        ++man;
    }
    if (exp <= 0) {
        exp = man >= one_bit;
    } else if (man >= 2 * one_bit) {
        ++exp;
    }
    if (exp >= max_exp) {
        return overflow();
    }
    return result({ sign, exp_t(exp), man & (one_bit - 1) });
}

/* ******************************************************************************
 * * Binary logic operators *
 * ******************************************************************************
 */

APyFloat APyFloat::operator&(const APyFloat& rhs) const
{
    const FloatingPointLogic<floating_point_logic_and> op(spec(), rhs.spec());
    const auto [e, m, b, sub] = op.result;
    return APyFloat(op(get_data(), rhs.get_data()), e, m, b, sub);
}

APyFloat APyFloat::operator|(const APyFloat& rhs) const
{
    const FloatingPointLogic<floating_point_logic_or> op(spec(), rhs.spec());
    const auto [e, m, b, sub] = op.result;
    return APyFloat(op(get_data(), rhs.get_data()), e, m, b, sub);
}

APyFloat APyFloat::operator^(const APyFloat& rhs) const
{
    const FloatingPointLogic<floating_point_logic_xor> op(spec(), rhs.spec());
    const auto [e, m, b, sub] = op.result;
    return APyFloat(op(get_data(), rhs.get_data()), e, m, b, sub);
}

APyFloat APyFloat::operator~() const
{
    return APyFloat(
        !sign,
        ~exp & ((1ULL << exp_bits) - 1),
        ~man & ((1ULL << man_bits) - 1),
        exp_bits,
        man_bits,
        bias,
        subnormals
    );
}

/* ******************************************************************************
 * * Binary comparison operators *
 * ******************************************************************************
 */

bool APyFloat::operator==(const APyFloat& rhs) const
{
    return floating_point_equal(get_data(), spec(), rhs.get_data(), rhs.spec());
}

bool APyFloat::is_identical(const nb::object& other, bool ignore_zero_sign) const
{
    if (!nb::isinstance<APyFloat>(other)) {
        return false;
    } else {
        auto&& other_scalar = nb::cast<APyFloat>(other);
        if (ignore_zero_sign) {
            // If `ignore_zero_sign` is set, ignore the sign bit if results equals zero
            if (is_zero() && other_scalar.is_zero()) {
                return spec() == other_scalar.spec();
            }
        }

        return get_data() == other_scalar.get_data() && spec() == other_scalar.spec();
    }
}

bool APyFloat::operator!=(const APyFloat& rhs) const
{
    if (is_nan() || rhs.is_nan()) {
        return false;
    } else {
        return !(*this == rhs);
    }
}

bool APyFloat::operator<=(const APyFloat& rhs) const
{
    return (*this < rhs) || (*this == rhs);
}

bool APyFloat::operator<(const APyFloat& rhs) const
{
    return floating_point_less_than(get_data(), spec(), rhs.get_data(), rhs.spec());
}

bool APyFloat::operator>=(const APyFloat& rhs) const
{
    return (*this > rhs) || (*this == rhs);
}

bool APyFloat::operator>(const APyFloat& rhs) const { return rhs < *this; }

bool APyFloat::operator==(const double rhs) const
{
    APyFloat rhs_fp(fields_of_double(rhs), 11, 52, 1023);
    return (*this == rhs_fp);
}

bool APyFloat::operator!=(const double rhs) const
{
    APyFloat rhs_fp(fields_of_double(rhs), 11, 52, 1023);
    return (*this != rhs_fp);
}

bool APyFloat::operator<=(const double rhs) const
{
    APyFloat rhs_fp(fields_of_double(rhs), 11, 52, 1023);
    return (*this <= rhs_fp);
}

bool APyFloat::operator<(const double rhs) const
{
    APyFloat rhs_fp(fields_of_double(rhs), 11, 52, 1023);
    return (*this < rhs_fp);
}

bool APyFloat::operator>=(const double rhs) const
{
    APyFloat rhs_fp(fields_of_double(rhs), 11, 52, 1023);
    return (*this >= rhs_fp);
}

bool APyFloat::operator>(const double rhs) const
{
    APyFloat rhs_fp(fields_of_double(rhs), 11, 52, 1023);
    return (*this > rhs_fp);
}

bool APyFloat::operator==(const APyFixed& rhs) const
{
    if (is_max_exponent()) {
        return false;
    }
    return ((to_fixed()) == rhs);
}

bool APyFloat::operator!=(const APyFixed& rhs) const
{
    if (is_max_exponent()) {
        return true;
    }
    return ((to_fixed()) != rhs);
}

bool APyFloat::operator<=(const APyFixed& rhs) const
{
    if (is_max_exponent()) {
        if (man == 0) { // inf
            return sign;
        }
        return false;
    }

    return ((to_fixed()) <= rhs);
}

bool APyFloat::operator<(const APyFixed& rhs) const
{
    if (is_max_exponent()) {
        if (man == 0) { // inf
            return sign;
        }
        return false;
    }

    return ((to_fixed()) < rhs);
}

bool APyFloat::operator>=(const APyFixed& rhs) const
{
    if (is_max_exponent()) {
        if (man == 0) { // inf
            return !sign;
        }
        return false;
    }

    return ((to_fixed()) >= rhs);
}

bool APyFloat::operator>(const APyFixed& rhs) const
{
    if (is_max_exponent()) {
        if (man == 0) { // inf
            return !sign;
        }
        return false;
    }

    return ((to_fixed()) > rhs);
}

/* ******************************************************************************
 * * Helper functions *
 * ******************************************************************************
 */

APyFloat APyFloat::construct_zero(std::optional<bool> new_sign) const
{
    return APyFloat(
        new_sign.value_or(sign), 0, 0, exp_bits, man_bits, bias, subnormals
    );
}

APyFloat APyFloat::construct_inf(std::optional<bool> new_sign) const
{
    return construct_nan(new_sign, 0);
}

APyFloat
APyFloat::construct_nan(std::optional<bool> new_sign, man_t payload /*= 1*/) const
{
    return APyFloat(
        new_sign.value_or(sign),
        max_exponent(),
        payload,
        exp_bits,
        man_bits,
        bias,
        subnormals
    );
}

//! Add mantissa bits so that a number is no longer subnormal
APyFloat APyFloat::normalized() const
{
    if (!is_subnormal()) {
        return *this;
    }

    const auto [normalized_data, normalized_exp_bits, normalized_bias]
        = normalize(get_data(), spec());
    return APyFloat(
        normalized_data, normalized_exp_bits, man_bits, normalized_bias, subnormals
    );
}

/*
 * Convenience methods
 */
APyFloat APyFloat::cast_to_double(std::optional<QuantizationMode> qntz) const
{
    return checked_cast(
        11, 52, 1023, qntz ? *qntz : get_float_quantization_mode(), subnormals
    );
}

APyFloat APyFloat::cast_to_single(std::optional<QuantizationMode> qntz) const
{
    return checked_cast(
        8, 23, 127, qntz ? *qntz : get_float_quantization_mode(), subnormals
    );
}

APyFloat APyFloat::cast_to_half(std::optional<QuantizationMode> qntz) const
{
    return checked_cast(
        5, 10, 15, qntz ? *qntz : get_float_quantization_mode(), subnormals
    );
}

APyFloat APyFloat::cast_to_bfloat16(std::optional<QuantizationMode> qntz) const
{
    return checked_cast(
        8, 7, 127, qntz ? *qntz : get_float_quantization_mode(), subnormals
    );
}

APyFloat APyFloat::next_up() const
{
    if (is_zero()) {
        return APyFloat(
            0,
            !subnormals || man_bits == 0,
            subnormals && man_bits != 0,
            exp_bits,
            man_bits,
            bias,
            subnormals
        );
    } else if (is_nan()) {
        return *this;
    }

    if (sign) {
        const man_t new_man = man - 1; // Underflow is defined for unsigned numbers

        if (new_man >= leading_one()) {
            return APyFloat(
                1, exp - 1, man_mask(), exp_bits, man_bits, bias, subnormals
            );
        }
        return APyFloat(1, exp, new_man, exp_bits, man_bits, bias, subnormals);
    }

    if (is_max_exponent()) {
        return *this;
    }

    const man_t new_man = man + 1;

    if (new_man >= leading_one()) {
        return APyFloat(0, exp + 1, 0, exp_bits, man_bits, bias, subnormals);
    }
    return APyFloat(0, exp, new_man, exp_bits, man_bits, bias, subnormals);
}

APyFloat APyFloat::next_down() const
{
    // next_down(x) should behave as -next_up(-x)

    if (is_zero()) {
        return APyFloat(
            1,
            !subnormals || man_bits == 0,
            subnormals && man_bits != 0,
            exp_bits,
            man_bits,
            bias,
            subnormals
        );
    } else if (is_nan()) {
        return *this;
    }

    if (sign) {
        if (is_max_exponent()) {
            return *this;
        }

        const man_t new_man = man + 1;

        if (new_man >= leading_one()) {
            return APyFloat(1, exp + 1, 0, exp_bits, man_bits, bias, subnormals);
        }
        return APyFloat(1, exp, new_man, exp_bits, man_bits, bias, subnormals);
    }

    const man_t new_man = man - 1; // Underflow is defined for unsigned numbers

    if (new_man >= leading_one()) {
        return APyFloat(0, exp - 1, man_mask(), exp_bits, man_bits, bias, subnormals);
    }
    return APyFloat(0, exp, new_man, exp_bits, man_bits, bias, subnormals);
}

APyFloat
APyFloat::zero(int exp_bits, int man_bits, std::optional<exp_t> bias, bool subnormals)
{
    check_exponent_format(exp_bits, "APyFloat.zero");
    check_mantissa_format(man_bits, "APyFloat.zero");
    return APyFloat(0, 0, 0, exp_bits, man_bits, bias, subnormals);
}

APyFloat
APyFloat::inf(int exp_bits, int man_bits, std::optional<exp_t> bias, bool subnormals)
{
    check_exponent_format(exp_bits, "APyFloat.inf");
    check_mantissa_format(man_bits, "APyFloat.inf");
    const exp_t exp = (1 << exp_bits) - 1;
    return APyFloat(0, exp, 0, exp_bits, man_bits, bias, subnormals);
}

APyFloat
APyFloat::nan(int exp_bits, int man_bits, std::optional<exp_t> bias, bool subnormals)
{
    check_exponent_format(exp_bits, "APyFloat.nan");
    check_mantissa_format(man_bits, "APyFloat.nan");
    const exp_t exp = (1 << exp_bits) - 1;
    return APyFloat(0, exp, 1, exp_bits, man_bits, bias, subnormals);
}
