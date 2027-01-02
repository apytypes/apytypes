#include "apytypes_context.h"
#include <nanobind/nanobind.h>
#include <nanobind/stl/function.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>

#include <new>

namespace nb = nanobind;

void bind_context_manager(nb::module_& m)
{
    nb::class_<ContextManager>(m, "ContextManager");
}

void context_enter_handler(ContextManager& cm) { cm.enter_context(); }

void context_exit_handler(
    ContextManager& cm,
    std::optional<nanobind::object> exc_type,
    std::optional<nanobind::object> exc_value,
    std::optional<nanobind::object> traceback
)
{
    (void)exc_type;
    (void)exc_value;
    (void)traceback;
    cm.exit_context();
}

void bind_quantization_context(nb::module_& m)
{
    nb::class_<APyCFloatDivisionContext, ContextManager>(
        m,
        "APyCFloatDivisionContext",
        "Temporarily select the complex floating-point division algorithm."
    )
        .def(nb::init<ComplexDivisionMode>(), nb::arg("mode"))
        .def("__enter__", &context_enter_handler)
        .def(
            "__exit__",
            &context_exit_handler,
            nb::arg("exc_type") = nb::none(),
            nb::arg("exc_value") = nb::none(),
            nb::arg("traceback") = nb::none()
        );

    nb::class_<APyFloatQuantizationContext, ContextManager>(
        m, "APyFloatQuantizationContext"
    )
        .def(
            nb::init<QuantizationMode, std::optional<std::uint64_t>>(),
            nb::arg("quantization"),
            nb::arg("seed") = nb::none()
        )

        .def("__enter__", &context_enter_handler)
        .def(
            "__exit__",
            &context_exit_handler,
            nb::arg("exc_type") = nb::none(),
            nb::arg("exc_value") = nb::none(),
            nb::arg("traceback") = nb::none()
        );
}

void bind_cast_context(nb::module_& m)
{
    nb::class_<APyFixedConversionContext, ContextManager>(
        m,
        "APyFixedConversionContext",
        "Temporarily set the overflow mode for fixed-point numeric constructors."
    )
        .def(nb::init<OverflowMode>(), nb::arg("overflow_mode"))
        .def("__enter__", &context_enter_handler)
        .def(
            "__exit__",
            &context_exit_handler,
            nb::arg("exc_type") = nb::none(),
            nb::arg("exc_value") = nb::none(),
            nb::arg("traceback") = nb::none()
        );

    nb::class_<APyFixedCastContext, ContextManager>(m, "APyFixedCastContext")
        .def(
            nb::init<std::optional<QuantizationMode>, std::optional<OverflowMode>>(),
            nb::arg("quantization") = nb::none(),
            nb::arg("overflow") = nb::none()
        )
        .def("__enter__", &context_enter_handler)
        .def(
            "__exit__",
            &context_exit_handler,
            nb::arg("exc_type") = nb::none(),
            nb::arg("exc_value") = nb::none(),
            nb::arg("traceback") = nb::none()
        );
}

namespace {

// Require plain Python integers, not bool, IntEnum or implicit conversions.
std::size_t parse_size(nb::handle value, const char* name)
{
    if (!PyLong_CheckExact(value.ptr())) {
        throw nb::type_error((std::string(name) + " must be an integer").c_str());
    }
    std::size_t size;
    if (!nb::try_cast(value, size, false)) {
        throw nb::value_error((std::string(name) + " is out of range").c_str());
    }
    return size;
}

DotSize parse_dot_size(nb::object value, nb::handle dot_size_type)
{
    if (value.is_none()) {
        return DotProductMode::SEPARATE;
    }
    if (value.type().is(dot_size_type)) {
        value = value.attr("value");
    }
    if (PyUnicode_CheckExact(value.ptr())) {
        const auto name = nb::cast<std::string>(value);
        if (name == "fma") {
            return std::size_t(1);
        }
        if (name == "full") {
            return DotProductMode::FULL;
        }
        throw nb::value_error(
            "dot_size must be 'fma', 'full', a positive integer or None"
        );
    }
    return parse_size(value, "dot_size");
}

template <typename Mode> Mode parse_mode(nb::handle value, const char* name)
{
    Mode mode;
    const bool is_string = PyUnicode_CheckExact(value.ptr());
    if (nb::try_cast(value, mode, is_string)) {
        return mode;
    }
    if (is_string) {
        throw nb::value_error((std::string("Invalid ") + name).c_str());
    }
    throw nb::type_error((std::string(name) + " must be a string or its enum").c_str());
}

} // namespace

void bind_accumulator_context(nb::module_& m)
{
    // Nanobind enums have homogeneous values; DotSize mixes an int and a string.
    nb::dict widths;
    widths["FMA"] = 1;
    widths["FULL"] = "full";
    nb::object dot_size_type = nb::module_::import_("enum").attr("Enum")(
        "DotSize", widths, nb::arg("module") = m.attr("__name__")
    );
    m.attr("DotSize") = dot_size_type;

    nb::enum_<AccumulatorDistribution>(m, "AccumulatorDistribution", nb::is_str())
        .str_value("INTERLEAVED", AccumulatorDistribution::INTERLEAVED, "interleaved")
        .str_value("BLOCKED", AccumulatorDistribution::BLOCKED, "blocked");
    nb::enum_<AccumulatorReduction>(m, "AccumulatorReduction", nb::is_str())
        .str_value("SEQUENTIAL", AccumulatorReduction::SEQUENTIAL, "sequential")
        .str_value("TREE", AccumulatorReduction::TREE, "tree");

    nb::class_<APyFixedAccumulatorContext, ContextManager>(
        m, "APyFixedAccumulatorContext"
    )
        .def(
            nb::init<
                std::optional<int>,
                std::optional<int>,
                std::optional<QuantizationMode>,
                std::optional<OverflowMode>,
                std::optional<int>>(),
            nb::arg("int_bits") = nb::none(),
            nb::arg("frac_bits") = nb::none(),
            nb::arg("quantization") = nb::none(),
            nb::arg("overflow") = nb::none(),
            nb::arg("bits") = nb::none()
        )
        .def("__enter__", &context_enter_handler)
        .def(
            "__exit__",
            &context_exit_handler,
            nb::arg("exc_type") = nb::none(),
            nb::arg("exc_value") = nb::none(),
            nb::arg("traceback") = nb::none()
        );

    using Context = APyFloatAccumulatorContext;
    nb::class_<Context, ContextManager>(m, "APyFloatAccumulatorContext")
        .def(
            "__init__",
            [dot_size_type](
                Context* self,
                std::optional<int> exp_bits,
                std::optional<int> man_bits,
                std::optional<exp_t> bias,
                std::optional<QuantizationMode> quantization,
                std::optional<std::uint64_t> seed,
                nb::object dot_size,
                nb::handle accumulators,
                nb::handle distribution,
                nb::handle reduction,
                std::optional<bool> subnormals
            ) {
                new (self) Context(
                    exp_bits,
                    man_bits,
                    bias,
                    quantization,
                    seed,
                    parse_dot_size(std::move(dot_size), dot_size_type),
                    parse_size(accumulators, "accumulators"),
                    parse_mode<AccumulatorDistribution>(distribution, "distribution"),
                    parse_mode<AccumulatorReduction>(reduction, "reduction"),
                    subnormals
                );
            },
            nb::arg("exp_bits") = nb::none(),
            nb::arg("man_bits") = nb::none(),
            nb::arg("bias") = nb::none(),
            nb::arg("quantization") = nb::none(),
            nb::arg("seed") = nb::none(),
            nb::kw_only(),
            nb::arg("dot_size") = nb::none(),
            nb::arg("accumulators") = 1,
            nb::arg("distribution") = "interleaved",
            nb::arg("reduction") = "sequential",
            nb::arg("subnormals") = nb::none(),
            nb::sig(
                "def __init__(self, exp_bits: int | None = None, "
                "man_bits: int | None = None, bias: int | None = None, "
                "quantization: QuantizationMode | None = None, seed: int | None = "
                "None, "
                "*, dot_size: DotSize | int | typing.Literal['fma', 'full'] | None = "
                "None, "
                "accumulators: int = 1, distribution: AccumulatorDistribution | "
                "typing.Literal['interleaved', 'blocked'] = 'interleaved', "
                "reduction: AccumulatorReduction | typing.Literal['sequential', "
                "'tree'] "
                "= 'sequential', subnormals: bool | None = None) -> None"
            )
        )
        .def_prop_ro(
            "subnormals",
            [](const Context& ctx) { return ctx.options().subnormals; },
            "Subnormal support in the accumulator, or None to inherit the promoted "
            "format."
        )
        .def_prop_ro(
            "dot_size",
            [](const Context& ctx) -> nb::object {
                const auto& size = ctx.options().dot_size;
                if (const auto* width = std::get_if<std::size_t>(&size)) {
                    return nb::int_(*width);
                }
                if (std::get<DotProductMode>(size) == DotProductMode::FULL) {
                    return nb::str("full");
                }
                return nb::none();
            },
            nb::sig("def dot_size(self) -> int | typing.Literal['full'] | None"),
            "Number of fused products per update, ``'full'``, or "
            "``None`` for separate operations.\n\n"
            ".. versionadded:: 0.6"
        )
        .def_prop_ro(
            "accumulators",
            [](const Context& ctx) { return ctx.options().accumulators; },
            "Number of independent partial sums.\n\n"
            ".. versionadded:: 0.6"
        )
        .def_prop_ro(
            "distribution",
            [](const Context& ctx) { return ctx.options().distribution; },
            "How updates are assigned to partial sums.\n\n"
            ".. versionadded:: 0.6"
        )
        .def_prop_ro(
            "reduction",
            [](const Context& ctx) { return ctx.options().reduction; },
            "Order in which partial sums are combined.\n\n"
            ".. versionadded:: 0.6"
        )
        .def("__enter__", &context_enter_handler)
        .def(
            "__exit__",
            &context_exit_handler,
            nb::arg("exc_type") = nb::none(),
            nb::arg("exc_value") = nb::none(),
            nb::arg("traceback") = nb::none()
        );
}
