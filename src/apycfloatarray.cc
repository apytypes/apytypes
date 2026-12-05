#include "apycfloatarray.h"
#include "apycfixed.h"
#include "apycfloat_util.h"
#include "apyfloat_util.h"
#include "apyfloatarray.h"
#include "apytypes_common.h"
#include "apytypes_intrinsics.h"
#include "apytypes_util.h"
#include "simd_hints.h"

// Python object access through Nanobind
#include <nanobind/nanobind.h>
#include <nanobind/stl/complex.h> // std::complex<double> (with nanobind support)
#include <nanobind/stl/variant.h> // std::variant (with nanobind support)

#include <cmath> // std::isnan, std::signbit
#include <initializer_list>
#include <optional>
#include <utility>

/* ********************************************************************************** *
 * *                         Non-Python accessible constructors                     * *
 * ********************************************************************************** */

APyCFloatArray::APyCFloatArray(
    const std::vector<std::size_t>& shape,
    exp_t exp_bits,
    std::uint8_t man_bits,
    std::optional<exp_t> bias
)
    : APyArray(shape, /* itemsize= */ 2)
    , exp_bits(exp_bits)
    , man_bits(man_bits)
    , bias(bias ? *bias : ieee_bias(exp_bits))
{
}

APyCFloatArray::APyCFloatArray(const APyFloatArray& rhs)
    : APyArray(rhs._shape, /* itemsize= */ 2)
    , exp_bits(rhs.get_exp_bits())
    , man_bits(rhs.get_man_bits())
    , bias(rhs.get_bias())
{
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < _nitems; i++) {
        _data[2 * i] = rhs._data[i];
    }
}

/* ********************************************************************************** *
 * *                             Python constructors                                * *
 * ********************************************************************************** */

APyCFloatArray::APyCFloatArray(
    const nb::typed<nb::iterable, nb::any>& sign_seq,
    const nb::typed<nb::iterable, nb::any>& exp_seq,
    const nb::typed<nb::iterable, nb::any>& man_seq,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> bias
)
    : APyArray(
          python_iterable_extract_shape</* IS_COMPLEX_COLLAPSE= */ true>(
              sign_seq, "APyCFloatArray.__init__"
          ),
          /* itemsize= */ 2
      )
    , exp_bits { check_exponent_format(exp_bits, "APyCFloatArray.__init__") }
    , man_bits { check_mantissa_format(man_bits, "APyCFloatArray.__init__") }
    , bias { bias ? *bias : ieee_bias(exp_bits) }
{
    constexpr std::string_view NAME = "APyCFloatArray.__init__";

    const auto& signs_shape = _shape;
    const auto exps_shape
        = python_iterable_extract_shape</* IS_COMPLEX_COLLAPSE= */ true>(exp_seq, NAME);
    const auto mans_shape
        = python_iterable_extract_shape</* IS_COMPLEX_COLLAPSE= */ true>(man_seq, NAME);
    if (!((signs_shape == exps_shape) && (signs_shape == mans_shape))) {
        throw std::domain_error(
            fmt::format(
                "{}: shape mismatch, sign: {}, exp: {}, man: {}",
                NAME,
                tuple_string_from_vec(signs_shape),
                tuple_string_from_vec(exps_shape),
                tuple_string_from_vec(mans_shape)
            )
        );
    }

    auto is_ndarray = [](auto&& seq) { return nb::isinstance<nb::ndarray<>>(seq); };
    if (is_ndarray(sign_seq) || is_ndarray(exp_seq) || is_ndarray(man_seq)) {
        if (is_ndarray(sign_seq) && is_ndarray(exp_seq) && is_ndarray(man_seq)) {
            // If any input array is ndarray, than all input arrays *must* be ndarray
            auto&& ndarray_sign = nb::cast<nb::ndarray<nb::c_contig>>(sign_seq);
            auto&& ndarray_exp = nb::cast<nb::ndarray<nb::c_contig>>(exp_seq);
            auto&& ndarray_man = nb::cast<nb::ndarray<nb::c_contig>>(man_seq);
            _set_sign_bits_from_ndarray(ndarray_sign);
            _set_exp_bits_from_ndarray(ndarray_exp);
            _set_man_bits_from_ndarray(ndarray_man);

            return; // initialization completed
        }
        throw std::domain_error(
            "APyCFloatArray.__init__: if any input iterable is ndarray, than all input "
            "iterables must be ndarray"
        );
    }

    auto signs = python_iterable_walk<nb::int_, nb::bool_>(sign_seq, NAME);
    auto exps = python_iterable_walk<nb::int_>(exp_seq, NAME);
    auto mans = python_iterable_walk<nb::int_>(man_seq, NAME);

    // If the walked sequence of Python integers is
    APY_ASSERT(signs.size() == exps.size() && signs.size() == mans.size());
    APY_ASSERT(signs.size() == _nitems || signs.size() == 2 * _nitems);
    bool is_inner_dim_complex = (signs.size() == 2 * _nitems);

    std::size_t complex_multiplier = is_inner_dim_complex ? 1 : 2;
    for (std::size_t i = 0; i < signs.size(); ++i) {
        bool sign;
        if (nb::isinstance<nb::bool_>(signs[i])) {
            sign = static_cast<bool>(nb::cast<nb::bool_>(signs[i]));
        } else if (nb::isinstance<nb::int_>(signs[i])) {
            sign = static_cast<int>(nb::cast<nb::int_>(signs[i]));
        } else {
            APYTYPES_UNREACHABLE();
        }
        exp_t exp = static_cast<exp_t>(nb::cast<nb::int_>(exps[i]));
        man_t man = static_cast<man_t>(nb::cast<nb::int_>(mans[i]));

        _data[i * complex_multiplier] = { sign, exp, man };
    }
}

/* ********************************************************************************** *
 * *                            Static array creation                               * *
 * ********************************************************************************** */

APyCFloatArray APyCFloatArray::zeros(
    const PyShapeParam_t& shape,
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    std::optional<exp_t> bias
)
{
    std::vector<std::size_t> new_shape = cpp_shape_from_python_shape_like(shape);
    return APyCFloatArray(new_shape, exp_bits, man_bits, bias);
}

APyCFloatArray APyCFloatArray::ones(
    const PyShapeParam_t& shape,
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    std::optional<exp_t> bias
)
{
    return full(shape, APyCFloat::one(exp_bits, man_bits, bias));
}

APyCFloatArray APyCFloatArray::eye(
    const nb::int_& N,
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    std::optional<nb::int_> M,
    std::optional<exp_t> bias
)
{
    // Use N for both dimensions if M is not provided
    PyShapeTuple_t shape = PyShapeTuple_t(nb::make_tuple(N, M.value_or(N)));
    return diagonal(shape, APyCFloat::one(exp_bits, man_bits, bias));
}

APyCFloatArray APyCFloatArray::identity(
    const nb::int_& N,
    std::uint8_t exp_bits,
    std::uint8_t man_bits,
    std::optional<exp_t> bias
)
{
    return eye(N, exp_bits, man_bits, std::nullopt, bias);
}

//! Create an `APyCFloatArray` tensor object initialized with values from a sequence
//! of complex-like numbers
APyCFloatArray APyCFloatArray::from_numbers(
    const nb::typed<nb::iterable, nb::any>& number_seq,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> bias
)
{
    check_exponent_format(exp_bits, "APyCFloatArray.from_complex");
    check_mantissa_format(man_bits, "APyCFloatArray.from_complex");

    if (nb::isinstance<nb::ndarray<>>(number_seq)) {
        // Sequence is NDArray. Initialize using `from_array`
        auto ndarray = nb::cast<nb::ndarray<nb::c_contig>>(number_seq);
        return from_array(ndarray, exp_bits, man_bits, bias);
    }

    APyCFloatArray result(
        python_iterable_extract_shape<
            false,
            std::complex<double>,
            nb::float_,
            nb::int_,
            APyFixed,
            APyFloat,
            APyCFixed,
            APyCFloat>(number_seq, "APyCFloatArray.from_complex"),
        exp_bits,
        man_bits,
        bias
    );

    const auto py_objs = python_iterable_walk<
        std::complex<double>,
        nb::float_,
        nb::int_,
        APyFixed,
        APyFloat,
        APyCFixed,
        APyCFloat>(number_seq, "APyCFloatArray.from_complex");

    for (std::size_t i = 0; i < result._nitems; i++) {
        if (nb::isinstance<std::complex<double>>(py_objs[i])) {
            std::complex<double> cplx = nb::cast<std::complex<double>>(py_objs[i]);
            double re = cplx.real();
            double im = cplx.imag();
            auto&& fp_real = APyFloat::from_double(re, exp_bits, man_bits, result.bias);
            auto&& fp_imag = APyFloat::from_double(im, exp_bits, man_bits, result.bias);
            result._data[2 * i + 0] = fp_real.get_data();
            result._data[2 * i + 1] = fp_imag.get_data();
        } else if (nb::isinstance<nb::float_>(py_objs[i])) {
            double val = static_cast<double>(nb::cast<nb::float_>(py_objs[i]));
            auto&& fp = APyFloat::from_double(val, exp_bits, man_bits, result.bias);
            result._data[2 * i] = fp.get_data();
        } else if (nb::isinstance<nb::int_>(py_objs[i])) {
            auto&& obj = nb::cast<nb::int_>(py_objs[i]);
            auto&& fp = APyFloat::from_integer(obj, exp_bits, man_bits, result.bias);
            result._data[2 * i] = fp.get_data();
        } else if (nb::isinstance<APyFixed>(py_objs[i])) {
            auto&& fx = nb::cast<APyFixed>(py_objs[i]);
            auto&& fp = APyFloat::from_fixed(fx, exp_bits, man_bits, bias);
            result._data[2 * i] = fp.get_data();
        } else if (nb::isinstance<APyFloat>(py_objs[i])) {
            auto&& obj = nb::cast<APyFloat>(py_objs[i]);
            auto&& fp = obj.cast(exp_bits, man_bits, bias, QuantizationMode::RND_CONV);
            result._data[2 * i] = fp.get_data();
        } else if (nb::isinstance<APyCFixed>(py_objs[i])) {
            auto&& cfx = nb::cast<APyCFixed>(py_objs[i]);
            auto&& re = cfx.get_real();
            auto&& im = cfx.get_imag();
            auto&& fp_real = APyFloat::from_fixed(re, exp_bits, man_bits, result.bias);
            auto&& fp_imag = APyFloat::from_fixed(im, exp_bits, man_bits, result.bias);
            result._data[2 * i + 0] = fp_real.get_data();
            result._data[2 * i + 1] = fp_imag.get_data();
        } else if (nb::isinstance<APyCFloat>(py_objs[i])) {
            auto&& obj = nb::cast<APyCFloat>(py_objs[i]);
            auto&& cfp = obj.cast(exp_bits, man_bits, bias, QuantizationMode::RND_CONV);
            result._data[2 * i + 0] = cfp.real();
            result._data[2 * i + 1] = cfp.imag();
        } else {
            APYTYPES_UNREACHABLE();
        }
    }

    return result;
}

APyCFloatArray APyCFloatArray::from_array(
    const nb::ndarray<nb::c_contig>& ndarray,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> bias
)
{
    check_exponent_format(exp_bits, "APyCFloatArray.from_array");
    check_mantissa_format(man_bits, "APyCFloatArray.from_array");

    if (ndarray.ndim() == 0) {
        throw nb::value_error(
            "APyCFloatArray.from_array: zero-dimensional arrays not supported"
        );
    }

    std::vector<std::size_t> shape(ndarray.ndim(), 0);
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < ndarray.ndim(); i++) {
        shape[i] = ndarray.shape(i);
    }

    APyCFloatArray result(shape, exp_bits, man_bits, bias);
    result._set_values_from_ndarray(ndarray);
    return result;
}

void APyCFloatArray::_set_values_from_ndarray(const nb::ndarray<nb::c_contig>& ndarray)
{
    // Scalar casters
    APyFloat re_caster(11, 52, 1023);
    APyFloat im_caster(11, 52, 1023);

#define CHECK_AND_SET_VALUES_FROM_COMPLEX_NPTYPE(__TYPE__)                             \
    do {                                                                               \
        if (ndarray.dtype() == nb::dtype<__TYPE__>()) {                                \
            auto view = ndarray.view<__TYPE__, nb::ndim<1>>();                         \
            for (std::size_t i = 0; i < ndarray.size(); i++) {                         \
                double re = static_cast<std::complex<double>>(view.data()[i]).real();  \
                double im = static_cast<std::complex<double>>(view.data()[i]).imag();  \
                re_caster.set_data(                                                    \
                    { sign_of_double(re),                                              \
                      exp_t(exp_of_double(re)),                                        \
                      man_of_double(re) }                                              \
                );                                                                     \
                im_caster.set_data(                                                    \
                    { sign_of_double(im),                                              \
                      exp_t(exp_of_double(im)),                                        \
                      man_of_double(im) }                                              \
                );                                                                     \
                APyFloat re_fp = re_caster.cast_from_double(exp_bits, man_bits, bias); \
                APyFloat im_fp = im_caster.cast_from_double(exp_bits, man_bits, bias); \
                _data[2 * i + 0] = re_fp.get_data();                                   \
                _data[2 * i + 1] = im_fp.get_data();                                   \
            }                                                                          \
            return; /* Conversion completed, exit `_set_values_from_ndarray()` */      \
        }                                                                              \
    } while (0)

#define CHECK_AND_SET_VALUES_FROM_FLOATING_NPTYPE(__TYPE__)                            \
    do {                                                                               \
        if (ndarray.dtype() == nb::dtype<__TYPE__>()) {                                \
            auto view = ndarray.view<__TYPE__, nb::ndim<1>>();                         \
            for (std::size_t i = 0; i < ndarray.size(); i++) {                         \
                double val = static_cast<double>(view.data()[i]);                      \
                re_caster.set_data(                                                    \
                    { sign_of_double(val),                                             \
                      exp_t(exp_of_double(val)),                                       \
                      man_of_double(val) }                                             \
                );                                                                     \
                APyFloat fp = re_caster.cast_from_double(exp_bits, man_bits, bias);    \
                _data[2 * i + 0] = fp.get_data();                                      \
                _data[2 * i + 1] = { 0, 0, 0 };                                        \
            }                                                                          \
            return; /* Conversion completed, exit `_set_values_from_ndarray()` */      \
        }                                                                              \
    } while (0)

#define CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(__TYPE__)                                 \
    do {                                                                               \
        if (ndarray.dtype() == nb::dtype<__TYPE__>()) {                                \
            auto view = ndarray.view<__TYPE__, nb::ndim<1>>();                         \
            for (std::size_t i = 0; i < ndarray.size(); i++) {                         \
                /* TODO: This should probably not cast to `double`... */               \
                double val = static_cast<double>(view.data()[i]);                      \
                re_caster.set_data(                                                    \
                    { sign_of_double(val),                                             \
                      exp_t(exp_of_double(val)),                                       \
                      man_of_double(val) }                                             \
                );                                                                     \
                APyFloat fp = re_caster.cast_from_double(exp_bits, man_bits, bias);    \
                _data[2 * i + 0] = fp.get_data();                                      \
                _data[2 * i + 1] = { 0, 0, 0 };                                        \
            }                                                                          \
            return; /* Conversion completed, exit `_set_values_from_ndarray()` */      \
        }                                                                              \
    } while (0)

    CHECK_AND_SET_VALUES_FROM_COMPLEX_NPTYPE(std::complex<double>);
    CHECK_AND_SET_VALUES_FROM_COMPLEX_NPTYPE(std::complex<float>);
    CHECK_AND_SET_VALUES_FROM_FLOATING_NPTYPE(double);
    CHECK_AND_SET_VALUES_FROM_FLOATING_NPTYPE(float);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::int64_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::int32_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::int16_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::int8_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::uint64_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::uint32_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::uint16_t);
    CHECK_AND_SET_VALUES_FROM_INT_NPTYPE(std::uint8_t);

#undef CHECK_AND_SET_VALUES_FROM_COMPLEX_NPTYPE
#undef CHECK_AND_SET_VALUES_FROM_FLOATING_NPTYPE
#undef CHECK_AND_SET_VALUES_FROM_INT_NPTYPE

    // None of the `CHECK_AND_SET_VALUES_FROM_*_NPTYPE` succeeded. Unsupported type,
    // throw an error. If possible, it would be nice to show a string representation of
    // the `dtype`. Seems hard to achieve with nanobind, but please fix this if you
    // find out how this can be achieved.
    throw nb::type_error(
        "APyCFloatArray.from_array: unsupported `dtype`, expecting complex or float "
        "or integer"
    );
}

void APyCFloatArray::_set_sign_bits_from_ndarray(const nb::ndarray<nb::c_contig>& array)
{
    APY_ASSERT(array.ndim() == _ndim || array.ndim() - 1 == _ndim);

    if (_check_and_set_sign_bits_from_ndarray<bool>(array))
        return;
    if (_check_and_set_sign_bits_from_ndarray<std::int64_t>(array))
        return;
    if (_check_and_set_sign_bits_from_ndarray<std::int32_t>(array))
        return;
    if (_check_and_set_sign_bits_from_ndarray<std::int16_t>(array))
        return;
    if (_check_and_set_sign_bits_from_ndarray<std::int8_t>(array))
        return;
    if (_check_and_set_sign_bits_from_ndarray<std::uint64_t>(array))
        return;
    if (_check_and_set_sign_bits_from_ndarray<std::uint32_t>(array))
        return;
    if (_check_and_set_sign_bits_from_ndarray<std::uint16_t>(array))
        return;
    if (_check_and_set_sign_bits_from_ndarray<std::uint8_t>(array))
        return;

    // None of the `_check_and_set_sign_bits_from_ndarray` succeeded. Unsupported type,
    // throw an error. If possible, it would be nice to show a string representation of
    // the `dtype`. Seems hard to achieve with nanobind, but please fix this if you find
    // out how this can be achieved.
    throw nb::type_error(
        "APyCFloatArray::_set_sign_bits_from_ndarray(): "
        "unsupported `dtype`, expecting bool or integer"
    );
}

void APyCFloatArray::_set_exp_bits_from_ndarray(const nb::ndarray<nb::c_contig>& array)
{
    APY_ASSERT(array.ndim() == _ndim || array.ndim() - 1 == _ndim);

    if (_check_and_set_exp_bits_from_ndarray<std::int64_t>(array))
        return;
    if (_check_and_set_exp_bits_from_ndarray<std::int32_t>(array))
        return;
    if (_check_and_set_exp_bits_from_ndarray<std::int16_t>(array))
        return;
    if (_check_and_set_exp_bits_from_ndarray<std::int8_t>(array))
        return;
    if (_check_and_set_exp_bits_from_ndarray<std::uint64_t>(array))
        return;
    if (_check_and_set_exp_bits_from_ndarray<std::uint32_t>(array))
        return;
    if (_check_and_set_exp_bits_from_ndarray<std::uint16_t>(array))
        return;
    if (_check_and_set_exp_bits_from_ndarray<std::uint8_t>(array))
        return;

    // None of the `_check_and_set_sign_bits_from_ndarray` succeeded. Unsupported type,
    // throw an error. If possible, it would be nice to show a string representation of
    // the `dtype`. Seems hard to achieve with nanobind, but please fix this if you find
    // out how this can be achieved.
    throw nb::type_error(
        "APyCFloatArray::_set_exp_bits_from_ndarray(): "
        "unsupported `dtype`, expecting integer"
    );
}

void APyCFloatArray::_set_man_bits_from_ndarray(const nb::ndarray<nb::c_contig>& array)
{
    APY_ASSERT(array.ndim() == _ndim || array.ndim() - 1 == _ndim);

    if (_check_and_set_man_bits_from_ndarray<std::int64_t>(array))
        return;
    if (_check_and_set_man_bits_from_ndarray<std::int32_t>(array))
        return;
    if (_check_and_set_man_bits_from_ndarray<std::int16_t>(array))
        return;
    if (_check_and_set_man_bits_from_ndarray<std::int8_t>(array))
        return;
    if (_check_and_set_man_bits_from_ndarray<std::uint64_t>(array))
        return;
    if (_check_and_set_man_bits_from_ndarray<std::uint32_t>(array))
        return;
    if (_check_and_set_man_bits_from_ndarray<std::uint16_t>(array))
        return;
    if (_check_and_set_man_bits_from_ndarray<std::uint8_t>(array))
        return;

    // None of the `_check_and_set_sign_bits_from_ndarray` succeeded. Unsupported type,
    // throw an error. If possible, it would be nice to show a string representation of
    // the `dtype`. Seems hard to achieve with nanobind, but please fix this if you find
    // out how this can be achieved.
    throw nb::type_error(
        "APyCFloatArray::_set_man_bits_from_ndarray(): "
        "unsupported `dtype`, expecting integer"
    );
}

APyCFloatArray APyCFloatArray::from_bits(
    const nb::typed<nb::iterable, nb::any>& seq,
    int exp_bits,
    int man_bits,
    std::optional<exp_t> bias
)
{
    check_exponent_format(exp_bits, "APyCFloatArray.from_bits");
    check_mantissa_format(man_bits, "APyCFloatArray.from_bits");

    if (nb::isinstance<nb::ndarray<>>(seq)) {
        const auto ndarray = nb::cast<nb::ndarray<nb::c_contig>>(seq);

        APY_ASSERT(ndarray.ndim() > 0);
        std::vector<std::size_t> shape(ndarray.ndim(), 0);
        VECTORIZE_LOOP
        for (std::size_t i = 0; i < ndarray.ndim(); i++) {
            shape[i] = ndarray.shape(i);
        }

        bool is_inner_dim_complex = false;
        if (shape[ndarray.ndim() - 1] == 2) {
            is_inner_dim_complex = true;
            shape.pop_back();
        }

        APyCFloatArray result(shape, exp_bits, man_bits, bias);

        result._set_bits_from_ndarray(ndarray, is_inner_dim_complex);
        return result;
    }

    APyCFloatArray result(
        python_iterable_extract_shape</* IS_COMPLEX_COLLAPSE = */ true>(
            seq, "APyCFloatArray.from_bits"
        ),
        exp_bits,
        man_bits,
        bias
    );

    // 1D vector of Python int objects (`nb::int_` objects)
    auto python_objs = python_iterable_walk<nb::int_>(seq, "APyCFloatArray.from_bits");

    // If the walked sequence of Python integers is
    APY_ASSERT(
        python_objs.size() == result._nitems || python_objs.size() == 2 * result._nitems
    );
    bool is_inner_dim_complex = (python_objs.size() == 2 * result._nitems);

    APyFloat f(exp_bits, man_bits, result.bias);
    if (is_inner_dim_complex) {
        for (std::size_t i = 0; i < 2 * result._nitems; i++) {
            if (nb::isinstance<nb::int_>(python_objs[i])) {
                result._data[i]
                    = f.update_from_bits(nb::cast<nb::int_>(python_objs[i])).get_data();
            } else {
                throw std::domain_error("Invalid Python objects in sequence");
            }
        }
    } else {
        for (std::size_t i = 0; i < result._nitems; i++) {
            if (nb::isinstance<nb::int_>(python_objs[i])) {
                result._data[2 * i]
                    = f.update_from_bits(nb::cast<nb::int_>(python_objs[i])).get_data();
            } else {
                throw std::domain_error("Invalid Python objects in sequence");
            }
        }
    }
    return result;
}

void APyCFloatArray::_set_bits_from_ndarray(
    const nb::ndarray<nb::c_contig>& ndarray, bool is_inner_dim_complex
)
{
    // Double value used for converting.
    APyFloat f(exp_bits, man_bits, bias);

#define CHECK_AND_SET_BITS_FROM_NPTYPE(__TYPE__)                                       \
    do {                                                                               \
        if (ndarray.dtype() == nb::dtype<__TYPE__>()) {                                \
            const auto ndarray_view = ndarray.view<__TYPE__, nb::ndim<1>>();           \
            if (is_inner_dim_complex) {                                                \
                for (std::size_t i = 0; i < ndarray.size(); i++) {                     \
                    const auto bits                                                    \
                        = static_cast<std::uint64_t>(ndarray_view.data()[i]);          \
                    f.update_from_bits(bits);                                          \
                    _data[i] = f.get_data();                                           \
                }                                                                      \
            } else {                                                                   \
                for (std::size_t i = 0; i < ndarray.size(); i++) {                     \
                    const auto bits                                                    \
                        = static_cast<std::uint64_t>(ndarray_view.data()[i]);          \
                    f.update_from_bits(bits);                                          \
                    _data[2 * i] = f.get_data();                                       \
                    _data[2 * i + 1] = { 0, 0, 0 };                                    \
                }                                                                      \
            }                                                                          \
            return; /* Conversion completed, exit function */                          \
        }                                                                              \
    } while (0)

    // Each `CHECK_AND_SET_BITS_FROM_NPTYPE` checks the dtype of `ndarray` and
    // converts all the data if it matches. If successful,
    // `CHECK_AND_SET_BITS_FROM_NPTYPES` returns. Otherwise, the next attempted
    // conversion will take place
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::int64_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::int32_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::int16_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::int8_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::uint64_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::uint32_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::uint16_t);
    CHECK_AND_SET_BITS_FROM_NPTYPE(std::uint8_t);

#undef CHECK_AND_SET_BITS_FROM_NPTYPE

    // None of the `CHECK_AND_VALUES_FROM_NPTYPE` succeeded. Unsupported type, throw
    // an error. If possible, it would be nice to show a string representation of
    // the `dtype`. Seems hard to achieve with nanobind, but please fix this if you
    // find out how this can be achieved.
    throw nb::type_error(
        "APyCFloatArray::_set_bits_from_ndarray(): "
        "unsupported `dtype` expecting integer"
    );
}

template <typename DTYPE>
bool APyCFloatArray::_check_and_set_sign_bits_from_ndarray(
    const nb::ndarray<nb::c_contig>& ndarray_sign
)
{
    bool is_complex_collapse = ndarray_sign.shape(ndarray_sign.ndim() - 1) == 2;
    std::size_t data_offset = is_complex_collapse ? 1 : 2;

    if (ndarray_sign.dtype() == nb::dtype<DTYPE>()) {
        auto&& ndarray_view = ndarray_sign.view<DTYPE, nb::ndim<1>>();
        for (std::size_t i = 0; i < ndarray_sign.size(); i++) {
            _data[i * data_offset].sign = bool(DTYPE((ndarray_view.data()[i])));
        }
        return true;
    }
    return false;
}

template <typename DTYPE>
bool APyCFloatArray::_check_and_set_exp_bits_from_ndarray(
    const nb::ndarray<nb::c_contig>& ndarray_exp
)
{
    bool is_complex_collapse = ndarray_exp.shape(ndarray_exp.ndim() - 1) == 2;
    std::size_t data_offset = is_complex_collapse ? 1 : 2;

    if (ndarray_exp.dtype() == nb::dtype<DTYPE>()) {
        auto&& ndarray_view = ndarray_exp.view<DTYPE, nb::ndim<1>>();
        for (std::size_t i = 0; i < ndarray_exp.size(); i++) {
            std::uint64_t bits = std::uint64_t(ndarray_view.data()[i]);
            bits &= ((1ULL) << exp_bits) - 1;
            _data[i * data_offset].exp = bits;
        }
        return true;
    }
    return false;
}

template <typename DTYPE>
bool APyCFloatArray::_check_and_set_man_bits_from_ndarray(
    const nb::ndarray<nb::c_contig>& ndarray_man
)
{
    bool is_complex_collapse = ndarray_man.shape(ndarray_man.ndim() - 1) == 2;
    std::size_t data_offset = is_complex_collapse ? 1 : 2;

    if (ndarray_man.dtype() == nb::dtype<DTYPE>()) {
        auto&& ndarray_view = ndarray_man.view<DTYPE, nb::ndim<1>>();
        for (std::size_t i = 0; i < ndarray_man.size(); i++) {
            std::uint64_t bits = std::uint64_t(ndarray_view.data()[i]);
            bits &= ((1ULL) << man_bits) - 1;
            _data[i * data_offset].man = bits;
        }
        return true;
    }
    return false;
}

/* ********************************************************************************** *
 * *                            Public member functions                             * *
 * ********************************************************************************** */

std::string APyCFloatArray::repr() const
{
    const auto sign_fmt = [](auto cbegin_it, auto) -> std::string {
        int real_sign = int(cbegin_it->sign);
        int imag_sign = int((cbegin_it + 1)->sign);
        return fmt::format("({}, {})", real_sign, imag_sign);
    };
    const auto exp_fmt = [](auto cbegin_it, auto) -> std::string {
        return fmt::format("({}, {})", cbegin_it->exp, (cbegin_it + 1)->exp);
    };
    const auto man_fmt = [](auto cbegin_it, auto) -> std::string {
        return fmt::format("({}, {})", cbegin_it->man, (cbegin_it + 1)->man);
    };

    std::initializer_list<formatter_t> formatters { sign_fmt, exp_fmt, man_fmt };
    std::vector<std::string> kw_args { fmt::format("exp_bits={}", exp_bits),
                                       fmt::format("man_bits={}", man_bits) };
    if (bias != ieee_bias(exp_bits)) {
        kw_args.push_back(fmt::format("bias={}", bias));
    }

    return array_repr(formatters, kw_args);
}

std::variant<
    nb::list,
    nb::ndarray<nb::numpy, std::uint64_t>,
    nb::ndarray<nb::numpy, std::uint32_t>,
    nb::ndarray<nb::numpy, std::uint16_t>,
    nb::ndarray<nb::numpy, std::uint8_t>>
APyCFloatArray::to_bits(bool numpy) const
{
    using RESULT_TYPE = std::variant<
        nb::list,
        nb::ndarray<nb::numpy, std::uint64_t>,
        nb::ndarray<nb::numpy, std::uint32_t>,
        nb::ndarray<nb::numpy, std::uint16_t>,
        nb::ndarray<nb::numpy, std::uint8_t>>;

    if (numpy) {
        if (get_bits() <= 8) {
            return RESULT_TYPE(
                std::in_place_type<nb::ndarray<nb::numpy, std::uint8_t>>,
                to_bits_ndarray<nb::numpy, std::uint8_t>()
            );
        } else if (get_bits() <= 16) {
            return RESULT_TYPE(
                std::in_place_type<nb::ndarray<nb::numpy, std::uint16_t>>,
                to_bits_ndarray<nb::numpy, std::uint16_t>()
            );
        } else if (get_bits() <= 32) {
            return RESULT_TYPE(
                std::in_place_type<nb::ndarray<nb::numpy, std::uint32_t>>,
                to_bits_ndarray<nb::numpy, std::uint32_t>()
            );
        } else {
            return RESULT_TYPE(
                std::in_place_type<nb::ndarray<nb::numpy, std::uint64_t>>,
                to_bits_ndarray<nb::numpy, std::uint64_t>()
            );
        }
    } else {
        auto it = std::cbegin(_data);
        return RESULT_TYPE(
            std::in_place_type<nb::list>, to_bits_python_recursive_descent(0, it)
        );
    }
}

template <typename NB_ARRAY_TYPE, typename INT_TYPE>
nb::ndarray<NB_ARRAY_TYPE, INT_TYPE> APyCFloatArray::to_bits_ndarray() const
{
    constexpr std::size_t INT_TYPE_SIZE_BITS = 8 * sizeof(INT_TYPE);
    if (get_bits() > int(INT_TYPE_SIZE_BITS)) {
        throw nb::value_error(
            fmt::format(
                "APyCFloatArray::to_bits_ndarray(): only supports <= {}-bit elements",
                INT_TYPE_SIZE_BITS
            )
                .c_str()
        );
    }

    INT_TYPE* result_data = new INT_TYPE[_data.size()];
    for (std::size_t i = 0; i < _data.size(); i++) {
        result_data[i] = to_bits_uint64(_data[i], exp_bits, man_bits);
    }

    // Delete `result_data` when the `owner` capsule expires
    nb::capsule owner(result_data, [](void* p) noexcept { delete[] (INT_TYPE*)p; });

    std::vector<size_t> result_shape(_shape.begin(), _shape.end());
    result_shape.push_back(2); // Split real and imaginary bit patterns

    return nb::ndarray<NB_ARRAY_TYPE, INT_TYPE>(
        result_data, ndim() + 1, result_shape.data(), owner
    );
}

nb::list APyCFloatArray::to_bits_python_recursive_descent(
    std::size_t dim, std::vector<APyFloatData>::const_iterator& it
) const
{
    nb::list result;
    if (dim == ndim() - 1) {
        // Most inner dimension: append data
        for (std::size_t i = 0; i < _shape[dim]; i++) {
            const auto complex_data = nb::make_tuple(
                apyfloat_to_bits(*it, exp_bits, man_bits),
                apyfloat_to_bits(*(it + 1), exp_bits, man_bits)
            );
            result.append(complex_data);
            it += 2;
        }
    } else {
        // We need to go deeper...
        for (std::size_t i = 0; i < _shape[dim]; i++) {
            result.append(to_bits_python_recursive_descent(dim + 1, it));
        }
    }
    return result;
}

std::string APyCFloatArray::to_string_dec() const
{
    const auto formatter = [spec = spec()](auto cbegin_it, auto) -> std::string {
        const APyFloatData& re = *(cbegin_it + 0);
        const APyFloatData& im = *(cbegin_it + 1);
        return complex_floating_point_to_str_dec(re, im, spec);
    };

    return array_format(formatter, 88, false);
}

std::string APyCFloatArray::to_string(int base) const
{
    switch (base) {
    case 10:
        return to_string_dec();
    default:
        auto msg
            = fmt::format("APyCFloatArray.__str__: base={} is not supported", base);
        throw nb::value_error(msg.c_str());
    }
}

nb::ndarray<nb::numpy, std::complex<double>> APyCFloatArray::to_numpy(
    std::optional<nb::object> dtype, std::optional<bool> copy
) const
{
    (void)dtype;

    ComplexFloatingPointToDouble<vector_const_iterator> converter(spec());
    return nb::ndarray<nb::numpy, std::complex<double>>(
        to_ndarray<std::complex<double>>(converter, "to_numpy", copy)
    );
}

bool APyCFloatArray::is_identical(const nb::object& other, bool ignore_zero_sign) const
{
    if (!nb::isinstance<APyCFloatArray>(other)) {
        return false;
    } else {
        auto&& other_arr = nb::cast<APyCFloatArray>(other);
        if (!is_same_spec(other_arr) || _shape != other_arr._shape) {
            return false;
        }

        for (std::size_t i = 0; i < _data.size(); i++) {
            // If `ignore_zero_sign` is set, ignore the sign bit if results equals zero
            if (ignore_zero_sign && is_zero(_data[i]) && is_zero(other_arr._data[i])) {
                continue;
            }

            if (_data[i] != other_arr._data[i]) {
                return false;
            }
        }
    }

    return true;
}

//! Python pickling
std::tuple<
    APyFloatSpec::Tuple,
    std::vector<std::size_t>,
    std::vector<APyFloatData::Tuple>>
APyCFloatArray::python_pickle() const
{
    std::vector<APyFloatData::Tuple> data(2 * _nitems);
    auto to_tuple = [](const APyFloatData& data) { return data.to_tuple(); };
    std::transform(std::begin(_data), std::end(_data), std::begin(data), to_tuple);
    return std::make_tuple(spec().to_tuple(), shape(), data);
}

//! Python un-pickling
void APyCFloatArray::python_unpickle(
    APyCFloatArray* apycfloatarray,
    const std::tuple<
        APyFloatSpec::Tuple,
        std::vector<std::size_t>,
        std::vector<APyFloatData::Tuple>>& state
)
{
    auto&& [spec, shape, data] = state;
    auto&& [exp_bits, man_bits, bias] = spec;
    APyCFloatArray fp_res(shape, exp_bits, man_bits, bias);
    auto from_tuple = [](auto&& tuple) { return APyFloatData::from_tuple(tuple); };
    std::transform(
        std::begin(data), std::end(data), std::begin(fp_res._data), from_tuple
    );
    new (apycfloatarray) APyCFloatArray(fp_res);
}

//! Return complex conjugate
APyCFloatArray APyCFloatArray::conj() const
{
    APyCFloatArray res = *this;
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < _nitems; i++) {
        res._data[2 * i + 1].sign ^= true;
    }
    return res;
}

//! Return hermitian transpose
APyCFloatArray APyCFloatArray::hermitian_transpose() const
{
    APyCFloatArray res = transpose(std::nullopt);
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < _nitems; i++) {
        res._data[2 * i + 1].sign ^= true;
    }
    return res;
}

//! Return real part
APyFloatArray APyCFloatArray::get_real() const
{
    APyFloatArray res(_shape, exp_bits, man_bits, bias);
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < _nitems; i++) {
        res._data[i] = _data[2 * i];
    }
    return res;
}

//! Return imaginary part
APyFloatArray APyCFloatArray::get_imag() const
{
    APyFloatArray res(_shape, exp_bits, man_bits, bias);
    VECTORIZE_LOOP
    for (std::size_t i = 0; i < _nitems; i++) {
        res._data[i] = _data[2 * i + 1];
    }
    return res;
}

/* ********************************************************************************** *
 * *                          Arithmetic member functions                           * *
 * ********************************************************************************** */

APyCFloatArray APyCFloatArray::operator+(const APyCFloatArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::plus<>>(rhs, "__add__");
    }

    const std::uint8_t res_exp_bits = std::max(exp_bits, rhs.exp_bits);
    const std::uint8_t res_man_bits = std::max(man_bits, rhs.man_bits);
    const exp_t res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    const QuantizationMode& qntz = get_float_quantization_mode();
    APyCFloatArray res(_shape, res_exp_bits, res_man_bits, res_bias);

    // Perform addition
    auto add = FloatingPointAdder<>(spec(), rhs.spec(), res.spec(), qntz);
    add(&_data[0], &rhs._data[0], &res._data[0], 2 * res._nitems);

    return res;
}

APyCFloatArray APyCFloatArray::operator+(const APyCFloat& rhs) const
{
    const std::uint8_t res_exp_bits = std::max(exp_bits, rhs.exp_bits);
    const std::uint8_t res_man_bits = std::max(man_bits, rhs.man_bits);
    const exp_t res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    const QuantizationMode& qntz = get_float_quantization_mode();
    APyCFloatArray res(_shape, res_exp_bits, res_man_bits, res_bias);

    // Perform addition
    auto add = ComplexFloatingPointAdder<1, 0, 1>(spec(), rhs.spec(), res.spec(), qntz);
    add(&_data[0], &rhs._data[0], &res._data[0], res._nitems);
    return res;
}

APyCFloatArray APyCFloatArray::operator+() const { return *this; }

APyCFloatArray APyCFloatArray::operator-(const APyCFloatArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::minus<>>(rhs, "__sub__");
    }

    const std::uint8_t res_exp_bits = std::max(exp_bits, rhs.exp_bits);
    const std::uint8_t res_man_bits = std::max(man_bits, rhs.man_bits);
    const exp_t res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    const QuantizationMode& qntz = get_float_quantization_mode();
    APyCFloatArray res(_shape, res_exp_bits, res_man_bits, res_bias);

    // Perform subtraction
    auto sub = FloatingPointSubtractor<>(spec(), rhs.spec(), res.spec(), qntz);
    sub(&_data[0], &rhs._data[0], &res._data[0], 2 * res._nitems);

    return res;
}

APyCFloatArray APyCFloatArray::operator-(const APyCFloat& rhs) const
{
    const std::uint8_t res_exp_bits = std::max(exp_bits, rhs.exp_bits);
    const std::uint8_t res_man_bits = std::max(man_bits, rhs.man_bits);
    const exp_t res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    const QuantizationMode& qntz = get_float_quantization_mode();
    APyCFloatArray res(_shape, res_exp_bits, res_man_bits, res_bias);

    // Perform subtraction
    ComplexFloatingPointSubtractor<1, 0, 1> sub(spec(), rhs.spec(), res.spec(), qntz);
    sub(&_data[0], &rhs._data[0], &res._data[0], res._nitems);
    return res;
}

APyCFloatArray APyCFloatArray::operator-() const
{
    APyCFloatArray res(*this);
    for (auto&& fp : res._data) {
        fp.sign = !fp.sign;
    }
    return res;
}

APyCFloatArray APyCFloatArray::rsub(const APyCFloat& lhs) const
{
    const std::uint8_t res_exp_bits = std::max(exp_bits, lhs.get_exp_bits());
    const std::uint8_t res_man_bits = std::max(man_bits, lhs.get_man_bits());
    const exp_t res_bias = calc_bias(res_exp_bits, spec(), lhs.spec());
    const QuantizationMode& qntz = get_float_quantization_mode();
    APyCFloatArray res(_shape, res_exp_bits, res_man_bits, res_bias);

    // Perform subtraction
    ComplexFloatingPointSubtractor<0, 1, 1> sub(lhs.spec(), spec(), res.spec(), qntz);
    sub(&lhs._data[0], &_data[0], &res._data[0], _nitems);

    return res;
}

APyCFloatArray APyCFloatArray::operator*(const APyCFloatArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::multiplies<>>(rhs, "__mul__");
    }

    const std::uint8_t res_exp_bits = std::max(exp_bits, rhs.exp_bits);
    const std::uint8_t res_man_bits = std::max(man_bits, rhs.man_bits);
    const exp_t res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    const QuantizationMode& qntz = get_float_quantization_mode();
    APyCFloatArray res(_shape, res_exp_bits, res_man_bits, res_bias);

    // Perform multiplication
    auto mul = ComplexFloatingPointMultiplier<>(spec(), rhs.spec(), res.spec(), qntz);
    mul(&_data[0], &rhs._data[0], &res._data[0], res._nitems);

    return res;
}

APyCFloatArray APyCFloatArray::operator*(const APyCFloat& rhs) const
{
    const std::uint8_t res_exp_bits = std::max(exp_bits, rhs.exp_bits);
    const std::uint8_t res_man_bits = std::max(man_bits, rhs.man_bits);
    const exp_t res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    const QuantizationMode& qntz = get_float_quantization_mode();
    APyCFloatArray res(_shape, res_exp_bits, res_man_bits, res_bias);

    // Perform multiplication
    auto mul
        = ComplexFloatingPointMultiplier<1, 0, 1>(spec(), rhs.spec(), res.spec(), qntz);
    mul(&_data[0], &rhs._data[0], &res._data[0], res._nitems);

    return res;
}

APyCFloatArray APyCFloatArray::operator/(const APyCFloatArray& rhs) const
{
    if (_shape != rhs._shape) {
        return try_broadcast_and_then<std::divides<>>(rhs, "__truediv__");
    }

    const std::uint8_t res_exp_bits = std::max(exp_bits, rhs.exp_bits);
    const std::uint8_t res_man_bits = std::max(man_bits, rhs.man_bits);
    const exp_t res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    const QuantizationMode& qntz = get_float_quantization_mode();
    APyCFloatArray res(_shape, res_exp_bits, res_man_bits, res_bias);

    // Perform division
    auto div = ComplexFloatingPointDivider<>(spec(), rhs.spec(), res.spec(), qntz);
    div(&_data[0], &rhs._data[0], &res._data[0], res._nitems);

    return res;
}

APyCFloatArray APyCFloatArray::operator/(const APyCFloat& rhs) const
{
    const std::uint8_t res_exp_bits = std::max(exp_bits, rhs.exp_bits);
    const std::uint8_t res_man_bits = std::max(man_bits, rhs.man_bits);
    const exp_t res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    const QuantizationMode& qntz = get_float_quantization_mode();
    APyCFloatArray res(_shape, res_exp_bits, res_man_bits, res_bias);

    // Perform subtraction
    ComplexFloatingPointDivider<1, 0, 1> div(spec(), rhs.spec(), res.spec(), qntz);
    div(&_data[0], &rhs._data[0], &res._data[0], res._nitems);
    return res;
}

APyCFloatArray APyCFloatArray::rdiv(const APyCFloat& lhs) const
{
    const std::uint8_t res_exp_bits = std::max(exp_bits, lhs.get_exp_bits());
    const std::uint8_t res_man_bits = std::max(man_bits, lhs.get_man_bits());
    const exp_t res_bias = calc_bias(res_exp_bits, spec(), lhs.spec());
    const QuantizationMode& qntz = get_float_quantization_mode();
    APyCFloatArray res(_shape, res_exp_bits, res_man_bits, res_bias);

    // Perform division
    ComplexFloatingPointDivider<0, 1, 1> div(lhs.spec(), spec(), res.spec(), qntz);
    div(&lhs._data[0], &_data[0], &res._data[0], _nitems);

    return res;
}

template <typename T>
ThirdPartyArray<bool> APyCFloatArray::operator==(const T& rhs) const
{
    auto is_zero
        = [](auto begin, auto) { return ::is_zero(*begin) && ::is_zero(*(begin + 1)); };
    return make_third_party_ndarray(
        (*this - rhs).template to_ndarray<bool>(is_zero, "__eq__"), get_array_library()
    );
}

template <typename T>
ThirdPartyArray<bool> APyCFloatArray::operator!=(const T& rhs) const
{
    auto is_non_zero = [](auto begin, auto) {
        return !(::is_zero(*begin) && ::is_zero(*(begin + 1)));
    };
    return make_third_party_ndarray(
        (*this - rhs).template to_ndarray<bool>(is_non_zero, "__ne__"),
        get_array_library()
    );
}

using ComparissonArray = ThirdPartyArray<bool>;

// Explicit instantiation of needed comparison functions
template ComparissonArray APyCFloatArray::operator==(const APyCFloatArray& rhs) const;
template ComparissonArray APyCFloatArray::operator==(const APyCFloat& rhs) const;
template ComparissonArray APyCFloatArray::operator!=(const APyCFloatArray& rhs) const;
template ComparissonArray APyCFloatArray::operator!=(const APyCFloat& rhs) const;

/* ********************************************************************************** *
 * *                             Other member functions                             * *
 * ********************************************************************************** */

APyCFloatArray APyCFloatArray::cast(
    std::optional<int> new_exp_bits,
    std::optional<int> new_man_bits,
    std::optional<exp_t> new_bias,
    std::optional<QuantizationMode> quantization
) const
{
    const auto actual_exp_bits = new_exp_bits.value_or(exp_bits);
    const auto actual_man_bits = new_man_bits.value_or(man_bits);

    check_exponent_format(actual_exp_bits, "APyCFloatArray.cast");
    check_mantissa_format(actual_man_bits, "APyCFloatArray.cast");

    return _cast(
        actual_exp_bits,
        actual_man_bits,
        new_bias ? *new_bias : APyFloat::ieee_bias(actual_exp_bits),
        quantization ? *quantization : get_float_quantization_mode()
    );
}

APyCFloatArray
APyCFloatArray::cast_to_double(std::optional<QuantizationMode> quantization) const
{
    return _cast(
        11, 52, 1023, quantization ? *quantization : get_float_quantization_mode()
    );
}

APyCFloatArray
APyCFloatArray::cast_to_single(std::optional<QuantizationMode> quantization) const
{
    return _cast(
        8, 23, 127, quantization ? *quantization : get_float_quantization_mode()
    );
}

APyCFloatArray
APyCFloatArray::cast_to_half(std::optional<QuantizationMode> quantization) const
{
    return _cast(
        5, 10, 15, quantization ? *quantization : get_float_quantization_mode()
    );
}

APyCFloatArray
APyCFloatArray::cast_to_bfloat16(std::optional<QuantizationMode> quantization) const
{
    return _cast(
        8, 7, 127, quantization ? *quantization : get_float_quantization_mode()
    );
}

APyCFloatArray APyCFloatArray::_cast(
    std::uint8_t new_exp_bits,
    std::uint8_t new_man_bits,
    exp_t new_bias,
    QuantizationMode quantization
) const
{
    // If same bit specifiers, return a copy of this.
    if (new_exp_bits == exp_bits && new_man_bits == man_bits && new_bias == bias) {
        return *this;
    }

    APyCFloatArray result(_shape, new_exp_bits, new_man_bits, new_bias);

    const exp_t SRC_MAX_EXP = (1ULL << exp_bits) - 1;
    const exp_t DST_MAX_EXP = (1ULL << new_exp_bits) - 1;
    const int SPEC_MAN_BITS_DELTA = new_man_bits - man_bits;
    const std::int64_t BIAS_DELTA = std::int64_t(bias) - std::int64_t(new_bias);

    // Use the faster method only if the destination covers the source exponent range.
    if (new_exp_bits >= exp_bits && new_man_bits >= man_bits && new_bias >= bias
        && new_bias - bias <= DST_MAX_EXP - SRC_MAX_EXP) {
        for (std::size_t i = 0; i < _data.size(); i++) {
            result._data[i] = array_floating_point_cast_no_quant(
                _data[i],
                spec(),
                SRC_MAX_EXP,
                DST_MAX_EXP,
                SPEC_MAN_BITS_DELTA,
                BIAS_DELTA
            );
        }
        return result;
    }

    const auto quantization_func = get_qntz_func(quantization);
    const man_t SRC_LEADING_ONE = (1ULL << man_bits);
    const man_t DST_LEADING_ONE = (1ULL << new_man_bits);
    const man_t SRC_HIDDEN_ONE = (1ULL << man_bits);

    if (SPEC_MAN_BITS_DELTA >= 0) {
        for (std::size_t i = 0; i < _data.size(); i++) {
            result._data[i] = array_floating_point_cast_pos_man_delta(
                _data[i],
                spec(),
                result.spec(),
                quantization,
                quantization_func,
                SRC_MAX_EXP,
                DST_MAX_EXP,
                SRC_LEADING_ONE,
                DST_LEADING_ONE,
                SPEC_MAN_BITS_DELTA,
                SRC_HIDDEN_ONE,
                BIAS_DELTA
            );
        }
    } else {
        const int SPEC_MAN_BITS_DELTA_REV = -SPEC_MAN_BITS_DELTA;
        const man_t FINAL_STICKY = (1ULL << (SPEC_MAN_BITS_DELTA_REV - 1)) - 1;
        for (std::size_t i = 0; i < _data.size(); i++) {
            result._data[i] = array_floating_point_cast_neg_man_delta(
                _data[i],
                spec(),
                result.spec(),
                quantization,
                quantization_func,
                SRC_MAX_EXP,
                DST_MAX_EXP,
                SRC_LEADING_ONE,
                DST_LEADING_ONE,
                SPEC_MAN_BITS_DELTA_REV,
                SRC_HIDDEN_ONE,
                FINAL_STICKY,
                BIAS_DELTA
            );
        }
    }

    return result;
}

std::variant<APyCFloatArray, APyCFloat>
APyCFloatArray::sum(const std::optional<PyShapeParam_t>& py_axis) const
{
    // Extract axes to sum over
    std::vector<std::size_t> axes = cpp_axes_from_python(py_axis, _ndim);

    // Accumulation function
    auto&& qntz = get_float_quantization_mode();
    ComplexFloatingPointAdder<> add(spec(), spec(), spec(), qntz);

    auto accumulate
        = [&](auto acc_it, auto src_it) { add(&*acc_it, &*src_it, &*acc_it); };

    return array_fold(
        axes,         // axes
        accumulate,   // fold function
        std::nullopt, // initial fold data

        /* bit-specifier args: */
        exp_bits,
        man_bits,
        bias
    );
}

APyCFloatArray APyCFloatArray::cumsum(std::optional<nb::int_> py_axis) const
{
    std::optional<std::size_t> axes = py_axis.has_value()
        ? std::optional<std::size_t>(nb::cast<std::size_t>(*py_axis))
        : std::nullopt;

    if (axes.has_value() && axes >= _ndim) {
        std::string msg = fmt::format(
            "APyCFloatArray.cumsum: axis {} out of range (ndim = {})", *axes, _ndim
        );
        throw nb::index_error(msg.c_str());
    }

    // Accumulation function
    auto&& qntz = get_float_quantization_mode();
    ComplexFloatingPointAdder<> add(spec(), spec(), spec(), qntz);
    auto accumulate
        = [&](auto acc_it, auto src_it) { add(&*acc_it, &*src_it, &*acc_it); };

    return array_fold_cumulative(
        axes,               // axes
        accumulate,         // fold function
        [](auto, auto) { }, // post-processing function
        std::nullopt,       // initial fold data

        /*  bit-specifier args: */
        exp_bits,
        man_bits,
        bias
    );
}

std::variant<APyCFloatArray, APyCFloat>
APyCFloatArray::nansum(const std::optional<PyShapeParam_t>& py_axis) const
{
    // Extract axes to sum over
    std::vector<std::size_t> axes = cpp_axes_from_python(py_axis, _ndim);

    // Accumulation function
    auto&& qntz = get_float_quantization_mode();
    ComplexFloatingPointAdder<> add(spec(), spec(), spec(), qntz);

    auto accumulate = [&](auto acc_it, auto src_it) {
        if (!is_nan(*(src_it + 0), spec()) && !is_nan(*(src_it + 1), spec())) {
            add(&*acc_it, &*src_it, &*acc_it);
        }
    };

    return array_fold(
        axes,         // axes
        accumulate,   // fold function
        std::nullopt, // initial fold data

        /* bit-specifier args: */
        exp_bits,
        man_bits,
        bias
    );
}

APyCFloatArray APyCFloatArray::nancumsum(std::optional<nb::int_> py_axis) const
{
    std::optional<std::size_t> axes = py_axis.has_value()
        ? std::optional<std::size_t>(nb::cast<std::size_t>(*py_axis))
        : std::nullopt;

    if (axes.has_value() && axes >= _ndim) {
        std::string msg = fmt::format(
            "APyCFloatArray.cumsum: axis {} out of range (ndim = {})", *axes, _ndim
        );
        throw nb::index_error(msg.c_str());
    }

    // Accumulation function
    auto&& qntz = get_float_quantization_mode();
    ComplexFloatingPointAdder<> add(spec(), spec(), spec(), qntz);
    auto accumulate = [&](auto acc_it, auto src_it) {
        if (!is_nan(*(src_it + 0), spec()) && !is_nan(*(src_it + 1), spec())) {
            add(&*acc_it, &*src_it, &*acc_it);
        }
    };

    return array_fold_cumulative(
        axes,               // axes
        accumulate,         // fold function
        [](auto, auto) { }, // post-processing function
        std::nullopt,       // initial fold data

        /*  bit-specifier args: */
        exp_bits,
        man_bits,
        bias
    );
}

std::variant<APyCFloatArray, APyCFloat>
APyCFloatArray::prod(const std::optional<PyShapeParam_t>& py_axis) const
{
    // Extract axes to sum over
    std::vector<std::size_t> axes = cpp_axes_from_python(py_axis, _ndim);

    // Fold function
    auto&& qntz = get_float_quantization_mode();
    ComplexFloatingPointMultiplier<> mul(spec(), spec(), spec(), qntz);
    auto fold_func
        = [&](auto acc_it, auto src_it) { mul(&*acc_it, &*src_it, &*acc_it); };

    APyCFloat init_one = APyCFloat::one(exp_bits, man_bits, bias);
    return array_fold(
        axes,      // axes
        fold_func, // fold function
        init_one,  // initial fold data

        /* bit-specifier args: */
        exp_bits,
        man_bits,
        bias
    );
}

APyCFloatArray APyCFloatArray::cumprod(std::optional<nb::int_> py_axis) const
{
    std::optional<std::size_t> axes = py_axis.has_value()
        ? std::optional<std::size_t>(nb::cast<std::size_t>(*py_axis))
        : std::nullopt;

    if (axes.has_value() && axes >= _ndim) {
        std::string msg = fmt::format(
            "APyCFloatArray.cumsum: axis {} out of range (ndim = {})", *axes, _ndim
        );
        throw nb::index_error(msg.c_str());
    }

    // Fold function
    auto&& qntz = get_float_quantization_mode();
    ComplexFloatingPointMultiplier<> mul(spec(), spec(), spec(), qntz);
    auto fold_func
        = [&](auto acc_it, auto src_it) { mul(&*acc_it, &*src_it, &*acc_it); };

    APyCFloat init_one = APyCFloat::one(exp_bits, man_bits, bias);
    return array_fold_cumulative(
        axes,               // axes
        fold_func,          // fold function
        [](auto, auto) { }, // post-processing function
        init_one,           // initial fold data

        /*  bit-specifier args: */
        exp_bits,
        man_bits,
        bias
    );
}

std::variant<APyCFloatArray, APyCFloat>
APyCFloatArray::nanprod(const std::optional<PyShapeParam_t>& py_axis) const
{
    // Extract axes to sum over
    std::vector<std::size_t> axes = cpp_axes_from_python(py_axis, _ndim);

    // Fold function
    auto&& qntz = get_float_quantization_mode();
    ComplexFloatingPointMultiplier<> mul(spec(), spec(), spec(), qntz);
    auto fold_func = [&](auto acc_it, auto src_it) {
        if (!is_nan(*(src_it + 0), spec()) && !is_nan(*(src_it + 1), spec())) {
            mul(&*acc_it, &*src_it, &*acc_it);
        }
    };

    APyCFloat init_one = APyCFloat::one(exp_bits, man_bits, bias);
    return array_fold(
        axes,      // axes
        fold_func, // fold function
        init_one,  // initial fold data

        /* bit-specifier args: */
        exp_bits,
        man_bits,
        bias
    );
}

APyCFloatArray APyCFloatArray::nancumprod(std::optional<nb::int_> py_axis) const
{
    std::optional<std::size_t> axes = py_axis.has_value()
        ? std::optional<std::size_t>(nb::cast<std::size_t>(*py_axis))
        : std::nullopt;

    if (axes.has_value() && axes >= _ndim) {
        std::string msg = fmt::format(
            "APyCFloatArray.cumsum: axis {} out of range (ndim = {})", *axes, _ndim
        );
        throw nb::index_error(msg.c_str());
    }

    // Fold function
    auto&& qntz = get_float_quantization_mode();
    ComplexFloatingPointMultiplier<> mul(spec(), spec(), spec(), qntz);
    auto fold_func = [&](auto acc_it, auto src_it) {
        if (!is_nan(*(src_it + 0), spec()) && !is_nan(*(src_it + 1), spec())) {
            mul(&*acc_it, &*src_it, &*acc_it);
        }
    };

    APyCFloat init_one = APyCFloat::one(exp_bits, man_bits, bias);
    return array_fold_cumulative(
        axes,               // axes
        fold_func,          // fold function
        [](auto, auto) { }, // post-processing function
        init_one,           // initial fold data

        /*  bit-specifier args: */
        exp_bits,
        man_bits,
        bias
    );
}

std::variant<APyCFloatArray, APyCFloat>
APyCFloatArray::matmul(const APyCFloatArray& rhs) const
{
    APY_ASSERT(ndim() >= 1);
    APY_ASSERT(rhs.ndim() >= 1);

    using RESULT_TYPE = std::variant<APyCFloatArray, APyCFloat>;
    if (ndim() == 1 && rhs.ndim() == 1) {
        if (_shape[0] == rhs._shape[0]) {
            // Dimensionality for a standard scalar inner product checks out.
            // Perform the checked inner product.
            return RESULT_TYPE(
                std::in_place_type<APyCFloat>, checked_inner_product(rhs)
            );
        }
    } else if (ndim() == 2 && (rhs.ndim() == 1 || rhs.ndim() == 2)) {
        if (_shape[1] == rhs._shape[0]) {
            // Dimensionality for a standard 2D matrix multiplication checks out.
            // Perform the checked 2D matrix
            return RESULT_TYPE(
                std::in_place_type<APyCFloatArray>, checked_2d_matmul(rhs)
            );
        }
    } else if (ndim() == 1 && rhs.ndim() == 2) {
        if (_shape[0] == rhs._shape[0]) {
            // Dimensionality for a vector-matrix multiplication checks out. Perform the
            // checked 2D matrix
            return RESULT_TYPE(
                std::in_place_type<APyCFloatArray>, checked_2d_matmul(rhs)
            );
        }
    }

    // Unsupported `__matmul__` dimensionality, raise exception
    throw std::length_error(
        fmt::format(
            "APyCFloatArray.__matmul__: input shape mismatch, lhs: {}, rhs: {}",
            tuple_string_from_vec(_shape),
            tuple_string_from_vec(rhs._shape)
        )
    );
}

APyCFloatArray APyCFloatArray::outer_product(const APyCFloatArray& rhs) const
{
    if (_ndim != 1 || rhs._ndim != 1) {
        std::string err_msg = fmt::format(
            "{}.outer: both `self` and `rhs` must be 1-D but "
            "`self.ndim`: {}, `rhs.ndim`: {}",
            ARRAY_NAME,
            _ndim,
            rhs._ndim
        );
        throw nb::value_error(err_msg.c_str());
    }

    const std::uint8_t res_exp_bits = std::max(exp_bits, rhs.exp_bits);
    const std::uint8_t res_man_bits = std::max(man_bits, rhs.man_bits);
    const exp_t res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    APyCFloatArray res(
        { _shape[0], rhs._shape[0] }, res_exp_bits, res_man_bits, res_bias
    );

    constexpr std::size_t SRC1_INCR = 0;
    constexpr std::size_t SRC2_INCR = 1;
    constexpr std::size_t DST_INCR = 1;
    const QuantizationMode& qntz = get_float_quantization_mode();
    auto mul = ComplexFloatingPointMultiplier<SRC1_INCR, SRC2_INCR, DST_INCR>(
        spec(), rhs.spec(), res.spec(), qntz
    );

    for (std::size_t y = 0; y < _shape[0]; y++) {
        auto src1 = _data.data() + 2 * y;
        auto src2 = rhs._data.data();
        auto dst = res._data.data() + 2 * y * rhs._shape[0];
        mul(src1, src2, dst, rhs._shape[0]);
    }

    return res;
}

// Evaluate the inner between two vectors. This method assumes that the shape of
// both `*this` and `rhs` are equally long. Anything else is undefined behaviour.
APyCFloat APyCFloatArray::checked_inner_product(const APyCFloatArray& rhs) const
{
    const std::optional<APyFloatAccumulatorOption> mode = get_accumulator_mode_float();
    const QuantizationMode& qntz
        = mode.has_value() ? mode->quantization : get_float_quantization_mode();
    std::uint8_t res_exp_bits;
    std::uint8_t res_man_bits;
    exp_t res_bias;
    if (mode.has_value()) {
        res_exp_bits = mode->exp_bits;
        res_man_bits = mode->man_bits;
        res_bias = mode->bias.has_value() ? *mode->bias : ieee_bias(res_exp_bits);
    } else {
        res_exp_bits = std::max(exp_bits, rhs.exp_bits);
        res_man_bits = std::max(man_bits, rhs.man_bits);
        res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    }

    APyCFloat result(res_exp_bits, res_man_bits, res_bias);

    auto inner_product
        = ComplexFloatingPointInnerProduct(spec(), rhs.spec(), result.spec(), qntz);

    // dst = A x b
    APyFloatData sum[2] = {};
    inner_product(
        &_data[0],     // src1, a: [1 x N]
        &rhs._data[0], // src2, b: [N x 1]
        sum,           // dst
        _shape[0]      // N
    );
    result._data[0] = sum[0];
    result._data[1] = sum[1];
    return result;
}

// Evaluate the matrix product between two 2D matrices. This method assumes that the
// shape of `*this` and `rhs` have been checked to match a 2d matrix multiplication.
APyCFloatArray APyCFloatArray::checked_2d_matmul(const APyCFloatArray& rhs) const
{
    // Dimensions used in repeated inner products: A @ b, A: [M x N], b: [N x 1]
    const std::size_t M = (_ndim > 1) ? _shape[0] : 1;
    const std::size_t N = (_ndim > 1) ? _shape[1] : _shape[0];
    const std::size_t res_cols = rhs._ndim > 1 ? rhs._shape[1] : 1;

    // Resulting shape
    const std::vector<std::size_t> res_shape = (_ndim > 1 && rhs._ndim > 1)
        ? std::vector<std::size_t> { _shape[0], rhs._shape[1] }               // 2-D
        : std::vector<std::size_t> { _ndim > 1 ? _shape[0] : rhs._shape[1] }; // 1-D

    // Resulting bit-specifiers
    const std::optional<APyFloatAccumulatorOption> mode = get_accumulator_mode_float();
    const QuantizationMode& qntz
        = mode.has_value() ? mode->quantization : get_float_quantization_mode();
    std::uint8_t res_exp_bits;
    std::uint8_t res_man_bits;
    exp_t res_bias;
    if (mode.has_value()) {
        res_exp_bits = mode->exp_bits;
        res_man_bits = mode->man_bits;
        res_bias = mode->bias.has_value() ? *mode->bias : ieee_bias(res_exp_bits);
    } else {
        res_exp_bits = std::max(exp_bits, rhs.exp_bits);
        res_man_bits = std::max(man_bits, rhs.man_bits);
        res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    }

    // Determine if threadpool should be used or not.
    const bool use_threadpool = is_mac_with_threadpool_justified(M * N * res_cols);
    const std::size_t n_threads = use_threadpool ? thread_pool.get_thread_count() : 1;

    // Resulting tensor
    APyCFloatArray res(res_shape, res_exp_bits, res_man_bits, res_bias);

    // Specialized inner product functor
    ComplexFloatingPointInnerProduct inner_prod(spec(), rhs.spec(), res.spec(), qntz);
    ComplexFloatingPointInnerProduct* inner_prod_ptr = &inner_prod;

    // RHS column cache
    const std::size_t n_col_elements = 2 * rhs._shape[0];
    std::vector<APyFloatData> cache_col(n_threads * n_col_elements);

    // THe matmul task
    auto matmul_task = [&](std::size_t x) {
        const std::size_t thread_i = ThisThread::get_index().value_or(0);
        const auto current_col = cache_col.data() + n_col_elements * thread_i;
        auto&& inner_product = inner_prod_ptr[thread_i];

        // Copy column from `rhs` and use as the current working column. As reading
        // columns from `rhs` is cache-inefficient, we like to do this only once for
        // each element in the resulting matrix.
        for (std::size_t row = 0; row < rhs._shape[0]; row++) {
            std::copy_n(
                rhs._data.begin() + (x + row * res_cols) * rhs._itemsize,
                rhs._itemsize,
                current_col + row * rhs._itemsize
            );
        }

        // dst = A x b
        inner_product(
            _data.data(),             // src1, A: [M x N]
            current_col,              // src2, b: [N x 1]
            res._data.data() + 2 * x, // dst
            N,                        // N
            M,                        // M
            res_cols                  // DST_STEP
        );
    };

    if (n_threads > 1) {
        std::vector<ComplexFloatingPointInnerProduct> cache_inner_prod(
            n_threads, inner_prod
        );
        inner_prod_ptr = cache_inner_prod.data();
        thread_pool.detach_loop(0, res_cols, matmul_task);
        thread_pool.wait();
    } else {
        for (std::size_t i = 0; i < res_cols; i++) {
            matmul_task(i);
        }
    }

    return res;
}

//! Perform a linear convolution with `other` using `mode`
APyCFloatArray APyCFloatArray::convolve(
    const APyCFloatArray& rhs, const ConvolutionMode conv_mode
) const
{
    if (ndim() != 1 || rhs.ndim() != 1) {
        auto msg = fmt::format(
            "can only convolve 1D arrays (lhs.ndim = {}, rhs.ndim = {})",
            ndim(),
            rhs.ndim()
        );
        throw nanobind::value_error(msg.c_str());
    }

    // Find the shorter array of `*this` and `other` based on length.
    bool swap = _shape[0] < rhs._shape[0];

    // Make a reverse copy of the shorter array
    APyCFloatArray b_cpy = swap ? *this : rhs;
    multi_limb_reverse(std::begin(b_cpy._data), std::end(b_cpy._data), 2);

    // Let `a` be a pointer to the longer array, and let `b` be a pointer to the reverse
    // copy of the shorter array.
    const APyCFloatArray* a = swap ? &rhs : this;
    const APyCFloatArray* b = &b_cpy;

    // Extract convolution properties
    auto [len, n_left, n_right] = get_conv_lengths(conv_mode, a, b);

    // Create result vector
    const std::optional<APyFloatAccumulatorOption> mode = get_accumulator_mode_float();
    const QuantizationMode& qntz
        = mode.has_value() ? mode->quantization : get_float_quantization_mode();
    std::uint8_t res_exp_bits;
    std::uint8_t res_man_bits;
    exp_t res_bias;
    if (mode.has_value()) {
        res_exp_bits = mode->exp_bits;
        res_man_bits = mode->man_bits;
        res_bias = mode->bias.has_value() ? *mode->bias : ieee_bias(res_exp_bits);
    } else {
        res_exp_bits = std::max(exp_bits, rhs.exp_bits);
        res_man_bits = std::max(man_bits, rhs.man_bits);
        res_bias = calc_bias(res_exp_bits, spec(), rhs.spec());
    }
    APyCFloatArray result({ len }, res_exp_bits, res_man_bits, res_bias);

    // Loop working variables
    std::size_t n = b->_shape[0] - n_left;
    auto dst = std::begin(result._data);
    auto src1 = std::cbegin(a->_data);
    auto src2 = std::cbegin(b->_data) + 2 * n_left;

    const APyFloatSpec& lhs_spec = swap ? rhs.spec() : spec();
    const APyFloatSpec& rhs_spec = swap ? spec() : rhs.spec();
    const APyFloatSpec& res_spec = result.spec();
    auto inner_product
        = ComplexFloatingPointInnerProduct(lhs_spec, rhs_spec, res_spec, qntz);

    // `b` limits length of the inner product length
    for (std::size_t i = 0; i < n_left; i++) {
        inner_product(&*src1, &*src2, &*dst, n);
        src2 -= 2;
        dst += 2;
        n++;
    }

    // full inner product length
    for (std::size_t i = 0; i < a->_shape[0] - b->_shape[0] + 1; i++) {
        inner_product(&*src1, &*src2, &*dst, n);
        src1 += 2;
        dst += 2;
    }

    // `a` limits length of the inner product length
    for (std::size_t i = 0; i < n_right; i++) {
        n--;
        inner_product(&*src1, &*src2, &*dst, n);
        src1 += 2;
        dst += 2;
    }

    return result;
}
