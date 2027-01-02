#include "apytypes_context.h"
#include "apyfloat_util.h"
#include "apytypes_common.h"

// Python object access through Pybind
#include <nanobind/nanobind.h>
#include <nanobind/stl/function.h>
#include <stdexcept>
#include <vector>
namespace nb = nanobind;

namespace {

// Each entry needs its own snapshot, even when the same context object is
// nested or shared between threads. The active settings are thread-local too.
template <typename State> class ContextStack {
    std::vector<std::pair<const ContextManager*, State>> entries;

public:
    void push(const ContextManager* owner, const State& state)
    {
        entries.emplace_back(owner, state);
    }

    State pop(const ContextManager* owner)
    {
        if (entries.empty() || entries.back().first != owner) {
            throw std::runtime_error("Context is not active or exited out of order");
        }
        auto state = entries.back().second;
        entries.pop_back();
        return state;
    }
};

template <typename Mode> struct FloatState {
    Mode mode;
    std::uint64_t seed = get_rnd64_fp_seed();
    std::mt19937_64 engine = get_rnd64_fp_engine();

    void restore_rng() const
    {
        set_rnd64_fp_seed(seed);
        set_rnd64_fp_engine(engine);
    }
};

thread_local ContextStack<ComplexDivisionMode> division_stack;
thread_local ContextStack<APyFixedCastOption> cast_stack;
thread_local ContextStack<OverflowMode> conversion_stack;
thread_local ContextStack<FloatState<QuantizationMode>> quantization_stack;
thread_local ContextStack<std::optional<APyFixedAccumulatorOption>>
    fixed_accumulator_stack;
thread_local ContextStack<FloatState<std::optional<APyFloatAccumulatorOption>>>
    float_accumulator_stack;

} // namespace

void APyCFloatDivisionContext::enter_context()
{
    division_stack.push(this, get_complex_division_mode());
    set_complex_division_mode(mode);
}

void APyCFloatDivisionContext::exit_context()
{
    set_complex_division_mode(division_stack.pop(this));
}

/* ********************************************************************************** *
 * *                      Floating-point quantization context                       * *
 * ********************************************************************************** */

APyFloatQuantizationContext::APyFloatQuantizationContext(
    const QuantizationMode& new_mode, std::optional<std::uint64_t> seed
)
    : context_mode { new_mode }
    , context_seed { seed ? *seed : std::random_device {}() }
    , context_engine { context_seed }
{
}

void APyFloatQuantizationContext::enter_context()
{
    quantization_stack.push(this, { get_float_quantization_mode() });
    set_float_quantization_mode(context_mode);
    set_rnd64_fp_seed(context_seed);
    set_rnd64_fp_engine(context_engine);
}

void APyFloatQuantizationContext::exit_context()
{
    const auto previous = quantization_stack.pop(this);
    set_float_quantization_mode(previous.mode);
    previous.restore_rng();
}

/* ********************************************************************************** *
 * *                            Fixed-point cast context                            * *
 * ********************************************************************************** */

void APyFixedConversionContext::enter_context()
{
    conversion_stack.push(this, get_fixed_conversion_overflow_mode());
    set_fixed_conversion_overflow_mode(mode);
}

void APyFixedConversionContext::exit_context()
{
    set_fixed_conversion_overflow_mode(conversion_stack.pop(this));
}

APyFixedCastContext::APyFixedCastContext(
    std::optional<QuantizationMode> quantization, std::optional<OverflowMode> overflow
)
    : context_qntz_mode(quantization)
    , context_overflow_mode(overflow)
{
    if (!quantization.has_value() && !overflow.has_value()) {
        std::string msg = "Quantization mode or overflow mode must be specified";
        throw nb::value_error(msg.c_str());
    }
}

void APyFixedCastContext::enter_context()
{
    const auto previous_mode = get_fixed_cast_mode();
    cast_stack.push(this, previous_mode);

    // Setup the new cast context which *may* be dependent on the current cast mode
    APyFixedCastOption context_mode {
        context_qntz_mode.value_or(previous_mode.quantization),
        context_overflow_mode.value_or(previous_mode.overflow)
    };
    set_fixed_cast_mode(context_mode);
}

void APyFixedCastContext::exit_context() { set_fixed_cast_mode(cast_stack.pop(this)); }

/* ********************************************************************************** *
 * *                       Floating-point accumulator context                       * *
 * ********************************************************************************** */

APyFloatAccumulatorContext::APyFloatAccumulatorContext(
    std::optional<int> exp_bits,
    std::optional<int> man_bits,
    std::optional<exp_t> bias,
    std::optional<QuantizationMode> quantization,
    std::optional<std::uint64_t> seed,
    DotSize dot_size,
    std::size_t accumulators,
    AccumulatorDistribution distribution,
    AccumulatorReduction reduction,
    std::optional<bool> subnormals
)
    : inherit_quantization(!quantization)
{
    if (!exp_bits.has_value() || !man_bits.has_value()) {
        throw nb::value_error(
            "Both the exponent bits and mantissa bits must be specified."
        );
    }
    check_exponent_format(exp_bits.value(), "APyFloatAccumulatorContext");
    check_mantissa_format(man_bits.value(), "APyFloatAccumulatorContext");
    if (const auto* width = std::get_if<std::size_t>(&dot_size); width && !*width) {
        throw nb::value_error("dot_size must be positive");
    }
    if (!accumulators) {
        throw nb::value_error("accumulators must be positive");
    }

    context_mode.dot_size = dot_size;
    context_mode.accumulators = accumulators;
    context_mode.distribution = distribution;
    context_mode.reduction = reduction;
    context_mode.exp_bits = exp_bits.value();
    context_mode.man_bits = man_bits.value();
    context_mode.bias = bias;
    context_mode.subnormals = subnormals;
    context_mode.quantization = quantization.value_or(QuantizationMode::RND_CONV);
    context_mode.seed = seed ? *seed : std::random_device {}();
    context_mode.rng_engine.seed(context_mode.seed);
}

void APyFloatAccumulatorContext::enter_context()
{
    float_accumulator_stack.push(this, { get_accumulator_mode_float() });
    auto active = context_mode;
    if (inherit_quantization) {
        active.quantization = get_float_quantization_mode();
    }
    set_accumulator_mode_float(active);
    set_rnd64_fp_seed(active.seed);
    set_rnd64_fp_engine(active.rng_engine);
}

void APyFloatAccumulatorContext::exit_context()
{
    const auto previous = float_accumulator_stack.pop(this);
    set_accumulator_mode_float(previous.mode);
    previous.restore_rng();
}

/* ********************************************************************************** *
 * *                         Fixed-point accumulator context                        * *
 * ********************************************************************************** */

APyFixedAccumulatorContext::APyFixedAccumulatorContext(
    std::optional<int> int_bits,
    std::optional<int> frac_bits,
    std::optional<QuantizationMode> quantization,
    std::optional<OverflowMode> overflow,
    std::optional<int> bits
)
{
    context_mode.bits = bits_from_optional(bits, int_bits, frac_bits);
    context_mode.int_bits = int_bits.has_value() ? *int_bits : *bits - *frac_bits;
    context_mode.quantization = quantization.value_or(QuantizationMode::TRN);
    context_mode.overflow = overflow.value_or(OverflowMode::WRAP);
}

void APyFixedAccumulatorContext::enter_context()
{
    fixed_accumulator_stack.push(this, get_accumulator_mode_fixed());
    set_accumulator_mode_fixed(context_mode);
}

void APyFixedAccumulatorContext::exit_context()
{
    set_accumulator_mode_fixed(fixed_accumulator_stack.pop(this));
}
