#include "apytypes_common.h"
#include "apytypes_simd.h"
#include <nanobind/nanobind.h>

namespace nb = nanobind;

void bind_accumulator_context(nb::module_& m);
void bind_cast_context(nb::module_& m);
void bind_cfixed(nb::module_& m);
void bind_cfixed_array(nb::module_& m);
void bind_cfloat(nb::module_& m);
void bind_cfloat_array(nb::module_& m);
void bind_common(nb::module_& m);
void bind_context_manager(nb::module_& m);
void bind_fixed(nb::module_& m);
void bind_fixed_array(nb::module_& m);
void bind_float(nb::module_& m);
void bind_float_array(nb::module_& m);
void bind_quantization_context(nb::module_& m);

NB_MODULE(_apytypes, m)
{
    initialize_thread_pool();
    bind_common(m);
    bind_cfixed(m);
    bind_cfixed_array(m);
    bind_cfloat(m);
    bind_cfloat_array(m);
    bind_fixed(m);
    bind_fixed_array(m);
    bind_float(m);
    bind_float_array(m);
    bind_context_manager(m);
    bind_quantization_context(m);
    bind_accumulator_context(m);
    bind_cast_context(m);

    /*
     * Nanobind leak warnings are enabled by `NANOBIND_LEAK_WARNINGS` pre-processor
     * macro. Specified in meson.build.
     */
#if !defined(NANOBIND_LEAK_WARNINGS)
#error "CPP macro `NANOBIND_LEAK_WARNINGS` not specified"
#else
#if NANOBIND_LEAK_WARNINGS == 1
    nb::set_leak_warnings(true);
#else
    nb::set_leak_warnings(false);
#endif
#endif

} /* end NB_MODULE(_apytypes, m) */

void bind_common(nb::module_& m)
{
    nb::enum_<ComplexDivisionMode>(
        m, "ComplexDivisionMode", "Algorithms for complex floating-point division."
    )
        .value("SMITH", ComplexDivisionMode::SMITH, "Smith's ratio method (default).")
        .value(
            "MSVC", ComplexDivisionMode::MSVC, "Smith's method with MSVC tie breaking."
        )
        .value("GCC", ComplexDivisionMode::GCC, "GCC-style scaled ratio method.")
        .value("LLVM", ComplexDivisionMode::LLVM, "LLVM-style scaled conjugate method.")
        .value("DIRECT", ComplexDivisionMode::DIRECT, "Unscaled conjugate method.")
        .value("EXACT", ComplexDivisionMode::EXACT, "Round only the final components.");

    m.def(
         "get_complex_division_mode",
         &get_complex_division_mode,
         "Return the current thread's complex floating-point division mode."
    )
        .def(
            "set_complex_division_mode",
            &set_complex_division_mode,
            nb::arg("mode"),
            "Set the complex floating-point division mode for the current thread."
        );

    nb::enum_<QuantizationMode>(m, "QuantizationMode")
        /*
         * Floating point aliases, must come before base modes
         */
        .value(
            "TO_NEG",
            QuantizationMode::TRN,
            R"pbdoc(Alias. Round towards negative infinity.)pbdoc"
        )
        .value(
            "TO_ZERO",
            QuantizationMode::TRN_ZERO,
            R"pbdoc(Alias. Round towards zero.)pbdoc"
        )
        .value(
            "TO_POS",
            QuantizationMode::TRN_INF,
            R"pbdoc(Alias. Round towards positive infinity.)pbdoc"
        )
        .value(
            "TO_AWAY",
            QuantizationMode::TRN_AWAY,
            R"pbdoc(Alias. Truncate away from zero.)pbdoc"
        )
        .value(
            "TIES_ZERO",
            QuantizationMode::RND_ZERO,
            R"pbdoc(Alias. Round to nearest, ties toward zero.)pbdoc"
        )
        .value(
            "TIES_AWAY",
            QuantizationMode::RND_INF,
            R"pbdoc(Alias. Round to nearest, ties away from zero.)pbdoc"
        )
        .value(
            "TIES_EVEN",
            QuantizationMode::RND_CONV,
            R"pbdoc(Alias. Round to nearest, ties to even.)pbdoc"
        )
        .value(
            "TIES_ODD",
            QuantizationMode::RND_CONV_ODD,
            R"pbdoc(Alias. Round to nearest, ties to odd.)pbdoc"
        )
        .value(
            "TIES_NEG",
            QuantizationMode::RND_MIN_INF,
            R"pbdoc(Alias. Round to nearest, ties towards negative infinity.)pbdoc"
        )
        .value(
            "TIES_POS",
            QuantizationMode::RND,
            R"pbdoc(Alias. Round to nearest, ties towards positive infinity.)pbdoc"
        )

        /*
         * Base quantization modes
         */
        .value(
            "TRN",
            QuantizationMode::TRN,
            R"pbdoc(Truncation (remove bits, round towards negative infinity)pbdoc"
        )
        .value(
            "TRN_ZERO",
            QuantizationMode::TRN_ZERO,
            R"pbdoc(Unbiased magnitude truncation (round towards zero).)pbdoc"
        )
        .value(
            "TRN_INF",
            QuantizationMode::TRN_INF,
            R"pbdoc(Round towards positive infinity.)pbdoc"
        )
        .value(
            "TRN_AWAY",
            QuantizationMode::TRN_AWAY,
            R"pbdoc(Truncate away from zero.)pbdoc"
        )
        .value(
            "TRN_MAG",
            QuantizationMode::TRN_MAG,
            R"pbdoc(
            Magnitude truncation (round towards zero), fixed-point friendly variant (add
            sign-bit).
            )pbdoc"
        )
        .value(
            "RND",
            QuantizationMode::RND,
            R"pbdoc(
            Round to nearest, ties towards positive infinity (standard 'round' for
            fixed-point).
            )pbdoc"
        )
        .value(
            "RND_ZERO",
            QuantizationMode::RND_ZERO,
            R"pbdoc(Round to nearest, ties toward zero.)pbdoc"
        )
        .value(
            "RND_INF",
            QuantizationMode::RND_INF,
            R"pbdoc(Round to nearest, ties away from zero.)pbdoc"
        )
        .value(
            "RND_MIN_INF",
            QuantizationMode::RND_MIN_INF,
            R"pbdoc(Round to nearest, ties toward negative infinity.)pbdoc"
        )
        .value(
            "RND_CONV",
            QuantizationMode::RND_CONV,
            R"pbdoc(Round to nearest, ties to even.)pbdoc"
        )
        .value(
            "RND_CONV_ODD",
            QuantizationMode::RND_CONV_ODD,
            R"pbdoc(Round to nearest, ties to odd.)pbdoc"
        )
        .value(
            "JAM",
            QuantizationMode::JAM,
            R"pbdoc(Jamming/von Neumann rounding. Set LSB to 1.)pbdoc"
        )
        .value(
            "JAM_UNBIASED",
            QuantizationMode::JAM_UNBIASED,
            R"pbdoc(
            Unbiased jamming/von Neumann rounding. Set LSB to 1 unless the previous LSB
            and all the removed bits are 0.
            )pbdoc"
        )
        .value(
            "STOCH_WEIGHTED",
            QuantizationMode::STOCH_WEIGHTED,
            R"pbdoc(
            Stochastic rounding. Probability depends on the bits to remove.
            )pbdoc"
        )
        .value(
            "STOCH_EQUAL",
            QuantizationMode::STOCH_EQUAL,
            R"pbdoc(Stochastic rounding with equal probability.)pbdoc"
        );

    // Nanobind returns the first name for each value (the floating-point alias).
    // Keep the last name for fixed-point casts without changing the float API.
    nb::dict fixed_modes;
    nb::object members = m.attr("QuantizationMode").attr("__members__");
    for (nb::handle mode : members.attr("values")()) {
        nb::object value = mode.attr("value");
        fixed_modes[value] = mode;
    }

    nb::enum_<OverflowMode>(m, "OverflowMode")
        .value(
            "WRAP",
            OverflowMode::WRAP,
            R"pbdoc(Two's complement overflow. Remove MSBs.)pbdoc"
        )
        .value(
            "SAT",
            OverflowMode::SAT,
            R"pbdoc(
            Saturate to the closest of most positive and most negative value.
            )pbdoc"
        )
        .value(
            "NUMERIC_STD",
            OverflowMode::NUMERIC_STD,
            R"pbdoc(
            Remove MSBs, but keep the most significant bit. As ieee.numeric_std resize
            for signed.
            )pbdoc"
        )
        .value(
            "ERROR",
            OverflowMode::ERROR,
            R"pbdoc(
            Raise :exc:`OverflowError` if the quantized value does not fit.

            .. versionadded:: 0.6
            )pbdoc"
        );

    nb::enum_<ThirdPartyArrayLibrary>(m, "ThirdPartyArrayLibrary")
        .value("NUMPY", ThirdPartyArrayLibrary::NUMPY, R"pbdoc(NumPy ndarray.)pbdoc")
        .value(
            "PYTORCH", ThirdPartyArrayLibrary::PYTORCH, R"pbdoc(PyTorch tensor.)pbdoc"
        )
        .value(
            "TENSORFLOW",
            ThirdPartyArrayLibrary::TENSORFLOW,
            R"pbdoc(TensorFlow tensor.)pbdoc"
        )
        .value("JAX", ThirdPartyArrayLibrary::JAX, R"pbdoc(JAX array.)pbdoc")
        .value("CUPY", ThirdPartyArrayLibrary::CUPY, R"pbdoc(CuPy array.)pbdoc");

    nb::enum_<ConvolutionMode>(m, "ConvolutionMode")
        .value(
            "FULL",
            ConvolutionMode::FULL,
            R"pbdoc(
            Full convolution for each point of overlap.

            The resulting single-dimensional shape will have length :code:`N + M - 1`.
            Boundary effects occurs for points where the sequences do not overlap
            completely.
            )pbdoc"
        )
        .value(
            "SAME",
            ConvolutionMode::SAME,
            R"pbdoc(
            Convolution of length :code:`max(M, N)`.

            Boundary effects still occur around the edges of the result.
            )pbdoc"
        )
        .value(
            "VALID",
            ConvolutionMode::VALID,
            R"pbdoc(
            Convolution for each point of full overlap.

            The resulting single-dimensional shape will have length :code:`max(M, N) -
            min(M, N) + 1`.
            )pbdoc"
        );

    m.def(
         "set_float_quantization_mode",
         &set_float_quantization_mode,
         nb::arg("mode"),
         R"pbdoc(
        Set current quantization context.

        Parameters
        ----------
        mode : :class:`QuantizationMode`
            The quantization mode to use.

        See Also
        --------
        get_float_quantization_mode
        )pbdoc"
    )
        .def("get_float_quantization_mode", &get_float_quantization_mode, R"pbdoc(
        Get current quantization context.

        Returns
        -------
        :class:`QuantizationMode`

        See Also
        --------
        set_float_quantization_mode
        )pbdoc")
        .def(
            "set_float_quantization_seed",
            &rst_default_rnd64_fp,
            nb::arg("seed"),
            R"pbdoc(
            Reset the floating-point default stochastic quantization engine.

            Parameters
            ----------
            seed : :class:`int`
                The quantization seed passed to the default engine.
        )pbdoc"
        )
        .def(
            "set_fixed_quantization_seed",
            &rst_default_rnd64_fx,
            nb::arg("seed"),
            R"pbdoc(
            Reset the fixed-point default stochastic quantization engine.

            Parameters
            ----------
            seed : :class:`int`
                The quantization seed passed to the default engine.
            )pbdoc"
        )
        .def(
            "get_float_quantization_seed",
            &get_rnd64_fp_seed,
            R"pbdoc(
            Return the currently used floating-point quantization seed.

            Returns
            -------
            :class:`int`

            )pbdoc"
        )
        .def(
            "get_fixed_quantization_seed",
            &get_rnd64_fx_seed,
            R"pbdoc(
            Return the currently used fixed-point quantization seed.

            Returns
            -------
            :class:`int`

            )pbdoc"
        )
        .def(
            "get_fixed_quantization_mode",
            [fixed_modes]() -> nb::object {
                const auto mode = get_fixed_cast_mode().quantization;
                return fixed_modes[nb::int_(static_cast<int>(mode))];
            },
            nb::sig("def get_fixed_quantization_mode() -> QuantizationMode"),
            R"pbdoc(
            Return the current thread's fixed-point quantization mode.

            This is the default when ``quantization`` is omitted from ``cast()``.
            Equivalent modes use the fixed-point name, e.g. ``TRN`` for ``TO_NEG``.

            .. versionadded:: 0.6

            Returns
            -------
            :class:`QuantizationMode`

            See Also
            --------
            APyFixedCastContext
            get_fixed_overflow_mode
            )pbdoc"
        )
        .def(
            "get_fixed_overflow_mode",
            []() { return get_fixed_cast_mode().overflow; },
            R"pbdoc(
            Return the current thread's fixed-point overflow mode.

            This is the default when ``overflow`` is omitted from ``cast()``.

            .. versionadded:: 0.6

            Returns
            -------
            :class:`OverflowMode`

            See Also
            --------
            APyFixedCastContext
            get_fixed_quantization_mode
            )pbdoc"
        )
        .def(
            "get_fixed_conversion_overflow_mode",
            &get_fixed_conversion_overflow_mode,
            "Return the current thread's overflow mode for fixed-point numeric "
            "constructors. The initial mode is :class:`OverflowMode.WRAP`."
        )
        .def(
            "set_fixed_conversion_overflow_mode",
            &set_fixed_conversion_overflow_mode,
            nb::arg("overflow_mode"),
            "Set the current thread's default overflow mode for fixed-point numeric "
            "constructors. This does not change casts or accumulator settings."
        )
        .def(
            "set_array_library",
            nb::overload_cast<ThirdPartyArrayLibrary>(&set_array_library),
            nb::arg("array_lib")
        )
        .def(
            "set_array_library",
            &set_array_library_from_str,
            R"pbdoc(
            Set the preferred third-party array library returned when nothing else is
            specified.

            The preferred third-party array library is used only when APyTypes needs to
            return a non-APyTypes array, and when no third-party array library is
            specified explicitly. For example, when two APyTypes' arrays are compared
            against one another, the resulting array of `bool` will have the type
            specified by this function.

            The preferred third-party array library is a global state. When loading in
            the APyTypes module, it is set to :class:`ThirdPartyArrayLibrary.NUMPY`.

            Parameters
            ----------
            array_lib : { "numpy", "pytorch", "tensorflow", "jax", "cupy" } or :class:`ThirdPartyArrayLibrary`
                Preferred third-party array library to use.

            )pbdoc"
        )
        .def(
            "get_array_library",
            &get_array_library,
            R"pbdoc(
            Return the preferred third-party array library in use with APyTypes.

            See Also
            --------
            set_array_library

            Returns
            -------
            :class:`ThirdPartyArrayLibrary`
                The preferred third-party array library in use.

            )pbdoc"
        )
        .def(
            "n_threads",
            []() { return get_thread_pool().get_thread_count(); },
            R"pbdoc(
            Return the number of threads active in the APyTypes thread pool.

            On startup, a suitable number of threads is automatically determined by
            APyTypes, unless the environment variable `APYTYPES_THREAD_COUNT` is set. In
            that case, the thread pool is initialized with `int(APYTYPES_THREAD_COUNT)`
            number of threads.

            .. versionadded:: 0.5

            Returns
            -------
            :class:`int`
                Number of threads in the APyTypes thread pool.
            )pbdoc"
        )
        .def(
            "reset_thread_pool",
            [](std::size_t n_threads) { get_thread_pool().reset(n_threads); },
            nb::arg("n_threads"),
            R"pbdoc(
            Reset the APyTypes thread pool with a new thread count.

            If `n_threads == 0`, the thread pool will determine a suitable number of
            threads on its own.

            .. versionadded:: 0.5

            Parameters
            ----------
            n_threads : :class:`int`
                Number of threads in the new thread pool. Zero to let APyTypes decide.
            )pbdoc"
        )

        /* Get the APyTypes SIMD version string */
        .def("_get_simd_version_str", &simd::get_simd_version_str);
}
