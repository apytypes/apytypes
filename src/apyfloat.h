#ifndef _APYFLOAT_H
#define _APYFLOAT_H

#include "apyfixed.h"
#include "apytypes_common.h"

// Python object access through Nanobind
#include <nanobind/nanobind.h>

#include <cassert>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>

//! A floating-point scalar class with configurable format
class APyFloat {

    /* ****************************************************************************** *
     * *                              APyFloat data fields                          * *
     * ****************************************************************************** */

private:
    static int hdl_slice_bound_or_default(
        const nb::object& bound, int default_value, const char* bound_name
    );

    // Bit specifiers and exponent bias
    std::uint8_t exp_bits, man_bits;
    exp_t bias;
    bool subnormals;

    // Data of the `APyFloat`
    bool sign;
    exp_t exp;
    man_t man;

    /* ****************************************************************************** *
     * *                              CRTP methods                                  * *
     * ****************************************************************************** */

public:
    //! Copy `n` items from `it` into `*this`
    template <typename RANDOM_ACCESS_ITERATOR>
    void
    copy_n_from(RANDOM_ACCESS_ITERATOR src_it, [[maybe_unused]] std::size_t n) noexcept
    {
        using iterator_value_type =
            typename std::iterator_traits<RANDOM_ACCESS_ITERATOR>::value_type;
        static_assert(std::is_same_v<iterator_value_type, APyFloatData>);
        APY_ASSERT(n == 1);
        sign = src_it->sign;
        man = src_it->man;
        exp = src_it->exp;
    }

    //! Copy `n` items from `*this` into `it`
    template <typename RANDOM_ACCESS_ITERATOR>
    void copy_n_to(
        RANDOM_ACCESS_ITERATOR dst_it, [[maybe_unused]] std::size_t n
    ) const noexcept
    {
        using iterator_value_type =
            typename std::iterator_traits<RANDOM_ACCESS_ITERATOR>::value_type;
        static_assert(std::is_same_v<iterator_value_type, APyFloatData>);
        APY_ASSERT(n == 1);
        dst_it->sign = sign;
        dst_it->man = man;
        dst_it->exp = exp;
    }

    //! Test if two floating-point numbers have the same bit specifiers
    APY_INLINE bool is_same_spec(const APyFloat& other) const
    {
        return man_bits == other.man_bits && exp_bits == other.exp_bits
            && bias == other.bias && subnormals == other.subnormals;
    }

    explicit APyFloat(APyFloatSpec format)
        : APyFloat(format.exp_bits, format.man_bits, format.bias, format.subnormals)
    {
    }

    //! Return the bit specification
    APY_INLINE APyFloatSpec spec() const noexcept
    {
        return { exp_bits, man_bits, bias, subnormals };
    }

    /* ****************************************************************************** *
     * *                              Constructors                                  * *
     * ****************************************************************************** */

public:
    //! Constructor with optional bias, all fields are set.
    //! If no bias is given, an IEEE-like bias will be used.
    explicit APyFloat(
        bool sign,
        exp_t exp,
        man_t man,
        std::uint8_t exp_bits,
        std::uint8_t man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true
    );
    //! Constructor setting all fields, no optionals
    APyFloat(
        bool sign,
        exp_t exp,
        man_t man,
        std::uint8_t exp_bits,
        std::uint8_t man_bits,
        exp_t bias,
        bool subnormals = true
    );
    //! Constructor setting data fields using a struct, mostly used by `APyFloatArray`
    APyFloat(
        const APyFloatData& data,
        std::uint8_t exp_bits,
        std::uint8_t man_bits,
        exp_t bias,
        bool subnormals = true
    );
    //! Constructor where only the format is specified, with an optional bias. Data
    //! fields are initialized to zero. If no bias is given, an IEEE-like bias will be
    //! used.
    APyFloat(
        std::uint8_t exp_bits,
        std::uint8_t man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true
    );
    //! Constructor only specifying the format, data fields are initialized to zero
    APyFloat(
        std::uint8_t exp_bits, std::uint8_t man_bits, exp_t bias, bool subnormals = true
    );

private:
    APyFloat() = delete;

    /* ****************************************************************************** *
     * *                          Methods for conversion                            * *
     * ****************************************************************************** */

public:
    //! Factory function for Python interface
    static void create_in_place(
        APyFloat* apyfloat,
        int sign,
        exp_t exp,
        man_t man,
        int exp_bits,
        int man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true
    );

    //! Create APyFloat from Python object
    static APyFloat from_number(
        const nb::object& py_obj,
        int exp_bits,
        int man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true
    );
    //! Create APyFloat from double
    static APyFloat from_double(
        double value,
        int exp_bits,
        int man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true
    );
    //! Create APyFloat from Python integer
    static APyFloat from_integer(
        const nb::int_ value,
        int exp_bits,
        int man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true
    );
    //! Internal comparison operand, retaining a sticky bit beyond public precision.
    static APyFloat comparison_integer(const nb::int_& value);
    //! Create `APyFloat` from `APyFixed`
    static APyFloat from_fixed(
        const APyFixed& value,
        int exp_bits,
        int man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true
    );
    //! Cast to `double`
    double to_double() const;
    nb::int_ to_integer() const;
    //! Cast to `double`
    operator double() const;

    //! Create `APyFloat` from bit-representation
    static APyFloat from_bits(
        nanobind::int_ python_long_int_bit_pattern,
        int exp_bits,
        int man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true
    );

    //! Create an `APyFloat` with the stored value one
    static APyFloat
    one(std::uint8_t exp_bits,
        std::uint8_t man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true);

    //! Convert the underlying bit pattern to a Python long integer
    nanobind::int_ to_bits() const;

    //! Return a single raw bit from the floating-point bit pattern
    int get_bit_value(int index) const;

    //! Get an inclusive HDL-style bit range where the slice is interpreted as
    //! msb:lsb and both bounds are included.
    nb::int_ get_hdl_bit_range(const nb::slice& index) const;

    //! Convert to Fraction
    nb::object to_fraction() const;

    //! Convert to (numerator, denominator)-tuple
    nb::object as_integer_ratio() const;

    //! Cast method exposed to Python
    APyFloat cast(
        std::optional<int> exp_bits,
        std::optional<int> man_bits,
        std::optional<exp_t> bias = std::nullopt,
        std::optional<QuantizationMode> quantization = std::nullopt,
        std::optional<bool> new_subnormals = std::nullopt
    ) const;

    //! Core cast method when it is known that the bit widths are not the same
    APyFloat checked_cast(
        std::uint8_t exp_bits,
        std::uint8_t man_bits,
        exp_t bias,
        QuantizationMode quantization,
        bool new_subnormals = true
    ) const;

    //! String representation
    std::string str() const;
    //! Python representation
    std::string repr() const;

    //! LaTeX representation
    std::string latex() const;
    std::string _latex_power_of_two_normalized() const;
    std::string _latex_power_of_two_integer() const;

    //! Python pickling
    std::tuple<APyFloatSpec::Tuple, APyFloatData::Tuple> python_pickle() const;

    //! Python un-pickling
    static void python_unpickle(
        APyFloat* apyfloat_ptr,
        const std::tuple<APyFloatSpec::Tuple, APyFloatData::Tuple>& state
    );

    /* ****************************************************************************** *
     * *                                      Copy                                  * *
     * ****************************************************************************** */

    //! Copy scalar
    APyFloat python_copy() const { return *this; }
    //! Deepcopy scalar (same as copy here)
    APyFloat python_deepcopy(const nb::typed<nb::dict, nb::int_, nb::any>&) const
    {
        return *this;
    }

    /* ****************************************************************************** *
     * *                             Arithmetic operators                           * *
     * ****************************************************************************** */

public:
    //! Add two floating-point scalars
    APyFloat operator+(const APyFloat& rhs) const;
    //! Subtract two floating-point scalars
    APyFloat operator-(const APyFloat& rhs) const;
    //! Unary minus
    APY_INLINE APyFloat operator-() const noexcept
    {
        auto res = *this;
        res.sign = !sign;
        return res;
    }
    //! Unary plus
    APY_INLINE APyFloat operator+() const { return *this; };
    //! Multiple two floating-point scalars
    APyFloat operator*(const APyFloat& rhs) const;
    //! Divide two floating-point scalars
    APyFloat operator/(const APyFloat& rhs) const;
    //! Add and assign
    APyFloat& operator+=(const APyFloat& rhs);

    //! Bitwise AND between two floating-point scalars
    APyFloat operator&(const APyFloat& rhs) const;
    //! Bitwise OR between two floating-point scalars
    APyFloat operator|(const APyFloat& rhs) const;
    //! Bitwise Exclusive-OR (XOR) between two floating-point scalars
    APyFloat operator^(const APyFloat& rhs) const;
    //! Bitwise NOT
    APyFloat operator~() const;

    /* ****************************************************************************** *
     * *                         Mathematical functions                             * *
     * ****************************************************************************** */

public:
    //! Absolute value
    APY_INLINE APyFloat abs() const noexcept
    {
        auto res = *this;
        res.sign = false;
        return res;
    }
    //! Power function with another floating-point scalar as the exponent
    static APyFloat pow(const APyFloat& x, const APyFloat& y);
    //! Power function with integer exponent
    static APyFloat pown(const APyFloat& x, int n);

    /* ****************************************************************************** *
     * *                         Binary comparison operators                        * *
     * ****************************************************************************** */

public:
    //! Check if `*this` and `rhs` are equal
    bool operator==(const APyFloat& rhs) const;
    //! Check if `*this` and `rhs` are not equal
    bool operator!=(const APyFloat& rhs) const;
    //! Check if `*this` is less than or equal to `rhs`
    bool operator<=(const APyFloat& rhs) const;
    //! Check if `*this` is less than `rhs`
    bool operator<(const APyFloat& rhs) const;
    //! Check if `*this` is greater than or equal to `rhs`
    bool operator>=(const APyFloat& rhs) const;
    //! Check if `*this` is greater than `rhs`
    bool operator>(const APyFloat& rhs) const;
    //! Check if `*this` and `rhs` are equal, casting `rhs` to an `APyFloat`
    bool operator==(const double rhs) const;
    //! Check if `*this` and `rhs` are not equal, casting `rhs` to an `APyFloat`
    bool operator!=(const double rhs) const;
    //! Check if `*this` is less than or equal to `rhs`, casting `rhs` to an `APyFloat`
    bool operator<=(const double rhs) const;
    //! Check if `*this` is less than `rhs`, casting `rhs` to an `APyFloat`
    bool operator<(const double rhs) const;
    //! Check if `*this` is greater than or equal to `rhs`, casting `rhs` to an
    //! `APyFloat`
    bool operator>=(const double rhs) const;
    //! Check if `*this` is greater than `rhs`, casting `rhs` to an `APyFloat`
    bool operator>(const double rhs) const;
    //! Check if `*this` and `rhs` are equal, casting `*this` to an `APyFixed`
    bool operator==(const APyFixed& rhs) const;
    //! Check if `*this` and `rhs` are not equal, casting `*this` to an `APyFixed`
    bool operator!=(const APyFixed& rhs) const;
    //! Check if `*this` is less than or equal to `rhs`, casting `*this` to an
    //! `APyFixed`
    bool operator<=(const APyFixed& rhs) const;
    //! Check if `*this` is less than `rhs`, casting `*this` to an APyFixed
    bool operator<(const APyFixed& rhs) const;
    //! Check if `*this` is greater than or equal to `rhs`, casting `*this` to an
    //! `APyFixed`
    bool operator>=(const APyFixed& rhs) const;
    //! Check if `*this` is greater than `rhs`, casting `*this` to an `APyFixed`
    bool operator>(const APyFixed& rhs) const;

    /* ****************************************************************************** *
     * *                       Non-computational functions                          * *
     * ****************************************************************************** */

public:
    //! True if and only if value is normal (not zero, subnormal, infinite, or NaN).
    APY_INLINE bool is_normal() const
    {
        return !is_zero_exponent() && !is_max_exponent();
    }

    //! True if and only if value is zero, subnormal, or normal.
    APY_INLINE bool is_finite() const { return is_subnormal() || !is_max_exponent(); }

    //! True if and only if value is subnormal.
    APY_INLINE bool is_subnormal() const { return is_zero_exponent() && man != 0; }

    //! True if and only if value is zero.
    APY_INLINE bool is_zero() const { return is_zero_exponent() && man == 0; }

    //! True if and only if value is NaN.
    APY_INLINE bool is_nan() const { return man != 0 && is_max_exponent(); }

    //! True if and only if value is infinite.
    APY_INLINE bool is_inf() const { return man == 0 && is_max_exponent(); }

    //! True if and only if value is infinite or NaN.
    APY_INLINE bool is_max_exponent() const { return exp == max_exponent(); }

    //! True if and only if value is zero or subnormal.
    APY_INLINE bool is_zero_exponent() const { return exp == 0; }

    //! Return the stored sign
    APY_INLINE bool get_sign() const { return sign; }
    //! Return the stored mantissa, i.e. without leading one
    APY_INLINE man_t get_man() const { return man; }
    //! Return the stored exponent, i.e. with bias added
    APY_INLINE exp_t get_exp() const { return exp; }
    //! Return the bias
    APY_INLINE exp_t get_bias() const { return bias; }
    bool get_subnormals() const noexcept { return subnormals; }
    //! Return the bit width of the mantissa field
    APY_INLINE std::uint8_t get_man_bits() const { return man_bits; }
    //! Return the bit width of the exponent field
    APY_INLINE std::uint8_t get_exp_bits() const { return exp_bits; }
    //! Return the bit width of the entire floating-point format
    APY_INLINE std::uint8_t get_bits() const { return man_bits + exp_bits + 1; }
    //! Return all data fields packed in a struct
    APY_INLINE APyFloatData get_data() const noexcept { return { sign, exp, man }; }
    //! Return the mantissa with potential leading one
    APY_INLINE man_t true_man() const
    {
        return ((static_cast<man_t>(is_normal()) << man_bits) | man);
    }
    //! Return the mantissa with potential leading one
    APY_INLINE std::int64_t true_exp() const
    {
        return (std::int64_t)exp - (std::int64_t)bias + is_subnormal();
    }

    //! Set the data fields using a struct
    APY_INLINE void set_data(const APyFloatData& data)
    {
        sign = data.sign;
        exp = data.exp;
        man = data.man;
    }
    //! Set the sign
    APY_INLINE void set_sign(bool new_sign) { sign = new_sign; }

    //! Calculate the IEEE-like bias based on the number of exponent bits
    APY_INLINE static exp_t ieee_bias(std::uint8_t exp_bits)
    {
        return (1ULL << (exp_bits - 1)) - 1;
    }

    //! Set floating-point object to positive or negative zero
    APY_INLINE void set_to_zero(bool new_sign)
    {
        sign = new_sign;
        exp = 0;
        man = 0;
    }

    //! Set floating-point object to zero
    APY_INLINE void set_to_zero()
    {
        exp = 0;
        man = 0;
    }

    //! Set floating-point object to infinity
    APY_INLINE void set_to_inf()
    {
        exp = max_exponent();
        man = 0;
    }

    //! Set floating-point object to NaN
    APY_INLINE void set_to_nan()
    {
        exp = max_exponent();
        man = 1;
    }

    //! Factory method for creating a floating-point object in the same format
    //! with a value of positive or negative zero.
    APyFloat construct_zero(std::optional<bool> new_sign = std::nullopt) const;
    //! Factory method for creating a floating-point object in the same format
    //! with a value of positive or negative infinity.
    APyFloat construct_inf(std::optional<bool> new_sign = std::nullopt) const;
    //! Factory method for creating a floating-point object in the same format
    //! with a value of NaN.
    APyFloat
    construct_nan(std::optional<bool> new_sign = std::nullopt, man_t payload = 1) const;
    //! Factory method for creating a floating-point object in the same format
    //! with a value of positive zero.
    APyFloat get_zero() const { return construct_zero(); }
    //! Update data fields based on a bit pattern
    APyFloat& update_from_bits(nb::int_ python_long_int_bit_pattern);

    //! Test if two floating-point numbers are identical, i.e., has the same value, and
    //! the same format
    bool is_identical(const nb::object& other, bool ignore_zero_sign = false) const;

    //! Convert to a fixed-point object
    APyFixed to_fixed() const;

    /* ****************************************************************************** *
     * *                           Convenience methods                              * *
     * ****************************************************************************** */

public:
    //! Convenience method when target format is known to correspond to a
    //! double-precision floating-point
    APyFloat
    cast_to_double(std::optional<QuantizationMode> quantization = std::nullopt) const;
    //! Convenience method when target format is known to correspond to a
    //! single-precision floating-point
    APyFloat
    cast_to_single(std::optional<QuantizationMode> quantization = std::nullopt) const;
    //! Convenience method when target format is known to correspond to a half-precision
    //! floating-point
    APyFloat
    cast_to_half(std::optional<QuantizationMode> quantization = std::nullopt) const;
    //! Convenience method when target format is known to correspond to a 16-bit brain
    //! float
    APyFloat
    cast_to_bfloat16(std::optional<QuantizationMode> quantization = std::nullopt) const;
    //! Get the smallest floating-point number in the same format that compares greater.
    APyFloat next_up() const;
    //! Get the largest floating-point number in the same format that compares less.
    APyFloat next_down() const;
    //! Create an APyFloat object that is initialized to positive zero.
    static APyFloat zero(
        int exp_bits,
        int man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true
    );
    //! Create an APyFloat object that is initialized to positive infinity.
    static APyFloat
    inf(int exp_bits,
        int man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true);
    //! Create an APyFloat object that is initialized to NaN.
    static APyFloat
    nan(int exp_bits,
        int man_bits,
        std::optional<exp_t> bias = std::nullopt,
        bool subnormals = true);

    /* ****************************************************************************** *
     * *                              Helper functions                              * *
     * ****************************************************************************** */

public:
    //! Create a bit mask for the exponent field
    APY_INLINE exp_t exp_mask() const { return ((1ULL << exp_bits) - 1); }
    //! Calculate the maximum value for the exponent field
    APY_INLINE exp_t max_exponent() const
    {
        return ((1ULL << exp_bits) - 1);
    } // Max exponent with bias
    //! Calculate the IEEE-like bias for this particular format
    APY_INLINE exp_t ieee_bias() const { return ieee_bias(exp_bits); }
    //! Create a bit mask for the mantissa field
    APY_INLINE man_t man_mask() const { return (1ULL << man_bits) - 1; }
    //! Create a bit mask for the leading one
    APY_INLINE man_t leading_one() const { return (1ULL << man_bits); }

    //! Create a floating-point object that is normalized
    APyFloat normalized() const;

    /* ****************************************************************************** *
     * *                           Friends of `APyFloat`                            * *
     * ****************************************************************************** */

    template <typename T, typename ARRAY_TYPE> friend class APyArray;
};

#endif // _APYFLOAT_H
