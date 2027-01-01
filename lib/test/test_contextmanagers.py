from concurrent.futures import ThreadPoolExecutor

import pytest

from apytypes import (
    AccumulatorDistribution,
    AccumulatorReduction,
    APyCFixedArray,
    APyFixed,
    APyFixedAccumulatorContext,
    APyFixedArray,
    APyFixedCastContext,
    APyFloatAccumulatorContext,
    APyFloatQuantizationContext,
    DotSize,
    OverflowMode,
    QuantizationMode,
    fp,
    fx,
    get_fixed_overflow_mode,
    get_fixed_quantization_mode,
    get_fixed_quantization_seed,
    get_float_quantization_mode,
    get_float_quantization_seed,
    set_fixed_quantization_seed,
    set_float_quantization_mode,
    set_float_quantization_seed,
)


class TestFxCastContext:
    """
    This test class doesn't test if cast itself works, just that the context manager
    acts correctly.
    """

    def test_raises(self):
        with pytest.raises(ValueError, match=r".*must be specified"):
            with APyFixedCastContext():
                pass

        with APyFixedCastContext(quantization=QuantizationMode.TRN):  # should not raise
            pass

        with APyFixedCastContext(overflow=OverflowMode.SAT):  # should not raise
            pass

        with APyFixedCastContext(
            quantization=QuantizationMode.TRN, overflow=OverflowMode.SAT
        ):  # should not raise
            pass

    def test_with_cast_context(self):
        a = APyFixed.from_float(1.25, int_bits=3, frac_bits=2)
        # TRN by default
        assert (_ := a.cast(int_bits=3, frac_bits=1)).is_identical(
            APyFixed(2, bits=4, int_bits=3)
        )

        with APyFixedCastContext(quantization=QuantizationMode.TRN_INF):
            assert (_ := a.cast(int_bits=3, frac_bits=1)).is_identical(
                APyFixed(3, bits=4, int_bits=3)
            )

        # TRN by default again
        assert (_ := a.cast(int_bits=3, frac_bits=1)).is_identical(
            APyFixed(2, bits=4, int_bits=3)
        )

    def test_cast_context_override(self):
        a = APyFixed.from_float(1.25, int_bits=3, frac_bits=2)

        with APyFixedCastContext(quantization=QuantizationMode.TRN_INF):
            assert (_ := a.cast(int_bits=3, frac_bits=1)).is_identical(
                APyFixed(3, bits=4, int_bits=3)
            )

            # Use TRN explicitly inside context
            assert (
                _ := a.cast(int_bits=3, frac_bits=1, quantization=QuantizationMode.TRN)
            ).is_identical(APyFixed(2, bits=4, int_bits=3))

    def test_cast_context_nested(self):
        a = APyFixed.from_float(1.25, int_bits=3, frac_bits=2)
        # TRN by default
        assert (_ := a.cast(int_bits=3, frac_bits=1)).is_identical(
            APyFixed(2, bits=4, int_bits=3)
        )

        with APyFixedCastContext(quantization=QuantizationMode.TRN_INF):
            assert (_ := a.cast(int_bits=3, frac_bits=1)).is_identical(
                APyFixed(3, bits=4, int_bits=3)
            )

            with APyFixedCastContext(quantization=QuantizationMode.TRN):
                assert (_ := a.cast(int_bits=3, frac_bits=1)).is_identical(
                    APyFixed(2, bits=4, int_bits=3)
                )

            assert (_ := a.cast(int_bits=3, frac_bits=1)).is_identical(
                APyFixed(3, bits=4, int_bits=3)
            )

        assert (_ := a.cast(int_bits=3, frac_bits=1)).is_identical(
            APyFixed(2, bits=4, int_bits=3)
        )

    def test_cast_context_overflow(self):
        """
        If the previous tests pass for the quantization mode, then overflow should also
        work. These are therefore more like sanity tests.
        """
        a = APyFixed.from_float(4, int_bits=4, frac_bits=0)
        # WRAP by default
        assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
            APyFixed(4, bits=3, int_bits=3)
        )

        # Set only overflow mode
        with APyFixedCastContext(overflow=OverflowMode.SAT):
            assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
                APyFixed(3, bits=3, int_bits=3)
            )

        # Override overflow mode
        with APyFixedCastContext(overflow=OverflowMode.SAT):
            assert (
                _ := a.cast(int_bits=3, frac_bits=0, overflow=OverflowMode.WRAP)
            ).is_identical(APyFixed(4, bits=3, int_bits=3))

        # Nested contexts
        with APyFixedCastContext(overflow=OverflowMode.SAT):
            assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
                APyFixed(3, bits=3, int_bits=3)
            )

            with APyFixedCastContext(overflow=OverflowMode.WRAP):
                assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
                    APyFixed(4, bits=3, int_bits=3)
                )

            assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
                APyFixed(3, bits=3, int_bits=3)
            )

        # Set both quantization mode and overflow mode
        a = APyFixed.from_float(3.5, int_bits=3, frac_bits=1)
        quantization_mode = QuantizationMode.TRN_INF
        overflow_mode = OverflowMode.SAT
        assert (
            _ := a.cast(
                int_bits=3,
                frac_bits=0,
                quantization=quantization_mode,
                overflow=overflow_mode,
            )
        ).is_identical(APyFixed(3, int_bits=3, frac_bits=0))

        with APyFixedCastContext(
            quantization=quantization_mode, overflow=overflow_mode
        ):
            assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
                APyFixed(3, int_bits=3, frac_bits=0)
            )

    def test_cast_context_array(self):
        """
        Basic sanity tests, if the scalar case works then it should work for arrays as
        well.
        """
        a = APyFixedArray.from_float([4], int_bits=4, frac_bits=0)
        # WRAP by default
        assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
            APyFixedArray([4], bits=3, int_bits=3)
        )

        # Set only overflow mode
        with APyFixedCastContext(overflow=OverflowMode.SAT):
            assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
                APyFixedArray([3], bits=3, int_bits=3)
            )

        # Override overflow mode
        with APyFixedCastContext(overflow=OverflowMode.SAT):
            assert (
                _ := a.cast(int_bits=3, frac_bits=0, overflow=OverflowMode.WRAP)
            ).is_identical(APyFixedArray([4], bits=3, int_bits=3))

        # Nested contexts
        with APyFixedCastContext(overflow=OverflowMode.SAT):
            assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
                APyFixedArray([3], bits=3, int_bits=3)
            )

            with APyFixedCastContext(overflow=OverflowMode.WRAP):
                assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
                    APyFixedArray([4], bits=3, int_bits=3)
                )

            assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
                APyFixedArray([3], bits=3, int_bits=3)
            )

        # Set both quantization mode and overflow mode
        a = APyFixedArray.from_float([3.5], int_bits=3, frac_bits=1)
        quantization_mode = QuantizationMode.TRN_INF
        overflow_mode = OverflowMode.SAT
        assert (
            _ := a.cast(
                int_bits=3,
                frac_bits=0,
                quantization=quantization_mode,
                overflow=overflow_mode,
            )
        ).is_identical(APyFixedArray([3], int_bits=3, frac_bits=0))

        with APyFixedCastContext(
            quantization=quantization_mode, overflow=overflow_mode
        ):
            assert (_ := a.cast(int_bits=3, frac_bits=0)).is_identical(
                APyFixedArray([3], int_bits=3, frac_bits=0)
            )

    @pytest.mark.parametrize(
        ("mode", "expected"),
        [
            (QuantizationMode.TRN_INF, [2 - 1j, -2 + 3j]),
            (QuantizationMode.TRN_ZERO, [1 - 1j, -2 + 2j]),
        ],
    )
    def test_complex_array_cast_quantization_context(self, mode, expected):
        a = APyCFixedArray.from_complex(
            [1.25 - 1.75j, -2.5 + 2.5j], int_bits=3, frac_bits=2
        )
        rounded = APyCFixedArray.from_complex(expected, int_bits=3, frac_bits=0)
        truncated = APyCFixedArray.from_complex(
            [1 - 2j, -3 + 2j], int_bits=3, frac_bits=0
        )

        with APyFixedCastContext(quantization=mode):
            assert a.cast(frac_bits=0).is_identical(rounded)
            assert a.cast(frac_bits=0, quantization=QuantizationMode.TRN).is_identical(
                truncated
            )
            assert a.cast(frac_bits=0).is_identical(rounded)

        assert a.cast(frac_bits=0).is_identical(truncated)

    def test_cast_context_default_stoch_seed(self):
        seed = get_fixed_quantization_seed()
        new_seed = seed + 1
        assert get_fixed_quantization_seed != new_seed
        set_fixed_quantization_seed(new_seed)
        assert get_fixed_quantization_seed() == new_seed

    def test_context_state_captured_and_restored(self):
        """
        Contexts with state must be captured on enter and then properly restored on
        exit. Test especially that this holds for multiple levels of contexts.
        """
        a = fx(1.5, int_bits=3, frac_bits=1)
        b = fx(-1.5, int_bits=3, frac_bits=1)

        # Global context where `TRN` should apply
        assert a.cast(int_bits=3, frac_bits=0).is_identical(fx(1.0, 3, 0))
        assert b.cast(int_bits=3, frac_bits=0).is_identical(fx(-2.0, 3, 0))

        # Outer context created, but not yet entered. Global context still applies
        ctx_outer = APyFixedCastContext(quantization=QuantizationMode.RND)
        assert a.cast(int_bits=3, frac_bits=0).is_identical(fx(1.0, 3, 0))
        assert b.cast(int_bits=3, frac_bits=0).is_identical(fx(-2.0, 3, 0))

        # Inner context created, but not yet entered. Global context still applies
        ctx_inner = APyFixedCastContext(quantization=QuantizationMode.TRN_ZERO)
        assert a.cast(int_bits=3, frac_bits=0).is_identical(fx(1.0, 3, 0))
        assert b.cast(int_bits=3, frac_bits=0).is_identical(fx(-2.0, 3, 0))

        with ctx_outer:
            assert a.cast(int_bits=3, frac_bits=0).is_identical(fx(2.0, 3, 0))
            assert b.cast(int_bits=3, frac_bits=0).is_identical(fx(-1.0, 3, 0))
            with ctx_inner:
                assert a.cast(int_bits=3, frac_bits=0).is_identical(fx(1.0, 3, 0))
                assert b.cast(int_bits=3, frac_bits=0).is_identical(fx(-1.0, 3, 0))
            # The context should be restored to the `ctx_outer`
            assert a.cast(int_bits=3, frac_bits=0).is_identical(fx(2.0, 3, 0))
            assert b.cast(int_bits=3, frac_bits=0).is_identical(fx(-1.0, 3, 0))

        assert a.cast(int_bits=3, frac_bits=0).is_identical(fx(1.0, 3, 0))
        assert b.cast(int_bits=3, frac_bits=0).is_identical(fx(-2.0, 3, 0))

    @pytest.mark.parametrize(
        ("outer", "inner", "outer_bits", "inner_bits"),
        [
            (
                {"quantization": QuantizationMode.RND_CONV},
                {"overflow": OverflowMode.SAT},
                (2, 6),
                (2, 3),
            ),
            (
                {"quantization": QuantizationMode.RND_CONV},
                {
                    "quantization": QuantizationMode.RND_CONV,
                    "overflow": OverflowMode.SAT,
                },
                (2, 6),
                (2, 3),
            ),
            (
                {"overflow": OverflowMode.SAT},
                {"quantization": QuantizationMode.TRN},
                (1, 3),
                (1, 3),
            ),
        ],
    )
    def test_saved_cast_context(self, outer, inner, outer_bits, inner_bits):
        saved = APyFixedCastContext(**inner)
        halfway = APyFixed(3, int_bits=3, frac_bits=2)
        large = APyFixed(12, int_bits=3, frac_bits=2)

        def check_casts(rounded, limited):
            for value, raw in ((halfway, rounded), (large, limited)):
                assert value.cast(int_bits=2, frac_bits=1).is_identical(
                    APyFixed(raw, int_bits=2, frac_bits=1)
                )

        # With one fractional bit, raw 2 is 1.0, 3 is 1.5, and 6 is -1.0.
        with APyFixedCastContext(**outer):
            check_casts(*outer_bits)
            with saved:
                check_casts(*inner_bits)
            check_casts(*outer_bits)
        check_casts(1, 6)

    def test_reentrant_cast_context(self):
        saved = APyFixedCastContext(overflow=OverflowMode.SAT)
        with saved:
            with APyFixedCastContext(QuantizationMode.RND_CONV, OverflowMode.WRAP):
                with pytest.raises(ArithmeticError), saved:
                    raise ArithmeticError
                assert get_fixed_quantization_mode() is QuantizationMode.RND_CONV
                assert get_fixed_overflow_mode() is OverflowMode.WRAP
            assert get_fixed_overflow_mode() is OverflowMode.SAT
        assert get_fixed_quantization_mode() is QuantizationMode.TRN
        assert get_fixed_overflow_mode() is OverflowMode.WRAP

    def test_shared_cast_context_across_threads(self):
        saved = APyFixedCastContext(overflow=OverflowMode.SAT)
        # Overlap two entries without nesting their exits across threads.
        with ThreadPoolExecutor(max_workers=1) as pool:
            with APyFixedCastContext(quantization=QuantizationMode.RND_CONV):
                with saved:
                    pool.submit(saved.__enter__).result()
                assert get_fixed_quantization_mode() is QuantizationMode.RND_CONV
                assert get_fixed_overflow_mode() is OverflowMode.WRAP
                pool.submit(saved.__exit__).result()
                assert (
                    pool.submit(get_fixed_quantization_mode).result()
                    is QuantizationMode.TRN
                )
                assert (
                    pool.submit(get_fixed_overflow_mode).result() is OverflowMode.WRAP
                )

    def test_get_fixed_cast_modes(self):
        assert get_fixed_quantization_mode() is QuantizationMode.TRN
        assert get_fixed_overflow_mode() is OverflowMode.WRAP

        # A partial context inherits the other mode on entry, not construction.
        saturate = APyFixedCastContext(overflow=OverflowMode.SAT)
        with APyFixedCastContext(quantization=QuantizationMode.RND_CONV):
            assert get_fixed_quantization_mode() is QuantizationMode.RND_CONV
            assert get_fixed_overflow_mode() is OverflowMode.WRAP
            with saturate:
                assert get_fixed_quantization_mode() is QuantizationMode.RND_CONV
                assert get_fixed_overflow_mode() is OverflowMode.SAT
            assert get_fixed_quantization_mode() is QuantizationMode.RND_CONV
            assert get_fixed_overflow_mode() is OverflowMode.WRAP

        assert get_fixed_quantization_mode() is QuantizationMode.TRN
        assert get_fixed_overflow_mode() is OverflowMode.WRAP

    def test_get_fixed_cast_modes_after_exception(self):
        def round_and_raise():
            with APyFixedCastContext(quantization=QuantizationMode.RND):
                assert get_fixed_quantization_mode() is QuantizationMode.RND
                assert get_fixed_overflow_mode() is OverflowMode.SAT
                raise RuntimeError("leave cast context")

        with APyFixedCastContext(overflow=OverflowMode.SAT):
            with pytest.raises(RuntimeError, match="leave cast context"):
                round_and_raise()
            assert get_fixed_quantization_mode() is QuantizationMode.TRN
            assert get_fixed_overflow_mode() is OverflowMode.SAT

        assert get_fixed_overflow_mode() is OverflowMode.WRAP

    def test_get_fixed_modes_match_cast_defaults(self):
        # The first element requires rounding and the second overflows.
        x = APyFixedArray.from_float([1.5, 5.0], int_bits=4, frac_bits=1)
        with APyFixedCastContext(QuantizationMode.RND_CONV, OverflowMode.SAT):
            implicit = x.cast(int_bits=3, frac_bits=0)
            assert implicit.is_identical(
                APyFixedArray.from_float([2, 3], int_bits=3, frac_bits=0)
            )
            # Explicit arguments only affect the individual cast.
            explicit = x.cast(
                int_bits=3,
                frac_bits=0,
                quantization=QuantizationMode.TRN,
                overflow=OverflowMode.WRAP,
            )
            assert explicit.is_identical(
                APyFixedArray.from_float([1, -3], int_bits=3, frac_bits=0)
            )
            q, o = get_fixed_quantization_mode(), get_fixed_overflow_mode()

        assert implicit.is_identical(
            x.cast(int_bits=3, frac_bits=0, quantization=q, overflow=o)
        )

    def test_fixed_and_float_quantization_names(self):
        with APyFloatQuantizationContext(QuantizationMode.TIES_EVEN):
            with APyFixedCastContext(quantization=QuantizationMode.TIES_EVEN):
                assert get_fixed_quantization_mode() is QuantizationMode.RND_CONV
                assert get_float_quantization_mode() is QuantizationMode.TIES_EVEN


class TestAccumulatorContext:
    """
    This test class doesn't test if the accumulation itself works,
    just that the context manager acts correctly.
    """

    def test_float_schedule_defaults(self):
        ctx = APyFloatAccumulatorContext(8, 23, 127, QuantizationMode.TIES_EVEN, 42)
        assert ctx.dot_size is None
        assert ctx.accumulators == 1
        assert ctx.distribution is AccumulatorDistribution.INTERLEAVED
        assert ctx.reduction is AccumulatorReduction.SEQUENTIAL
        with pytest.raises(TypeError):
            APyFloatAccumulatorContext(8, 23, None, None, None, 4)

    @pytest.mark.parametrize(
        ("width", "expected"),
        [
            (None, None),
            (1, 1),
            ("fma", 1),
            (DotSize.FMA, 1),
            (3, 3),
            ("full", "full"),
            (DotSize.FULL, "full"),
        ],
    )
    def test_dot_size(self, width, expected):
        ctx = APyFloatAccumulatorContext(8, 23, dot_size=width, accumulators=5)
        assert ctx.dot_size == expected
        assert ctx.accumulators == 5

    def test_schedule_enum_values(self):
        assert DotSize.FMA.value == 1
        assert DotSize.FULL.value == "full"
        assert AccumulatorDistribution.INTERLEAVED.value == "interleaved"
        assert AccumulatorDistribution.BLOCKED.value == "blocked"
        assert AccumulatorReduction.SEQUENTIAL.value == "sequential"
        assert AccumulatorReduction.TREE.value == "tree"

    @pytest.mark.parametrize("distribution", list(AccumulatorDistribution))
    @pytest.mark.parametrize("reduction", list(AccumulatorReduction))
    def test_schedule_modes(self, distribution, reduction):
        for dist, red in [
            (distribution, reduction),
            (distribution.value, reduction.value),
        ]:
            ctx = APyFloatAccumulatorContext(8, 23, distribution=dist, reduction=red)
            assert ctx.distribution is distribution
            assert ctx.reduction is reduction

    @pytest.mark.parametrize("name", ["dot_size", "accumulators"])
    @pytest.mark.parametrize("size", [0, -1, 1 << 100])
    def test_invalid_size(self, name, size):
        with pytest.raises(ValueError, match=name):
            APyFloatAccumulatorContext(8, 23, **{name: size})

    @pytest.mark.parametrize(
        ("name", "value"),
        [
            ("dot_size", "FMA"),
            ("dot_size", "3"),
            ("distribution", "sequential"),
            ("reduction", "TREE"),
        ],
    )
    def test_unknown_schedule_mode(self, name, value):
        with pytest.raises(ValueError, match=name):
            APyFloatAccumulatorContext(8, 23, **{name: value})

    @pytest.mark.parametrize(
        ("name", "value"),
        [
            ("dot_size", True),
            ("dot_size", 1.0),
            ("dot_size", AccumulatorReduction.TREE),
            ("accumulators", False),
            ("accumulators", 2.0),
            ("accumulators", DotSize.FMA),
            ("distribution", AccumulatorReduction.TREE),
            ("reduction", AccumulatorDistribution.BLOCKED),
            ("reduction", None),
        ],
    )
    def test_invalid_schedule_type(self, name, value):
        with pytest.raises(TypeError):
            APyFloatAccumulatorContext(8, 23, **{name: value})

    def test_nested_float_schedules(self):
        previous = get_float_quantization_seed()
        inner = APyFloatAccumulatorContext(
            5, 10, seed=18, dot_size=3, accumulators=2, reduction="tree"
        )
        with APyFloatAccumulatorContext(8, 23, seed=17, dot_size="fma"):
            with inner:
                assert get_float_quantization_seed() == 18
            with pytest.raises(RuntimeError, match="nested"), inner:
                raise RuntimeError("nested")
            assert get_float_quantization_seed() == 17
        assert get_float_quantization_seed() == previous

    def test_raises(self):
        with pytest.raises(ValueError, match=r"Both.*must be specified"):
            with APyFloatAccumulatorContext():
                pass

        with pytest.raises(ValueError, match=r".*specification needs"):
            with APyFixedAccumulatorContext():
                pass

        with APyFixedAccumulatorContext(bits=5, int_bits=2):  # should not raise
            pass

        with APyFloatAccumulatorContext(exp_bits=5, man_bits=2):  # should not raise
            pass

        with pytest.raises(ValueError, match="exponent bits"):
            APyFloatAccumulatorContext(exp_bits=0, man_bits=5)

        with pytest.raises(
            ValueError,
            match=r"APyFloatAccumulatorContext: exponent bits must be between 1 and 30 but 300 was given",
        ):
            _ = APyFloatAccumulatorContext(exp_bits=300, man_bits=5)
        with pytest.raises(
            ValueError,
            match=r"APyFloatAccumulatorContext: exponent bits must be between 1 and 30 but -300 was given",
        ):
            _ = APyFloatAccumulatorContext(exp_bits=-300, man_bits=5)
        # Too many mantissa bits
        with pytest.raises(
            ValueError,
            match=r"APyFloatAccumulatorContext: mantissa bits must be a non-negative integer less or equal to .. but 300 was given",
        ):
            _ = APyFloatAccumulatorContext(exp_bits=5, man_bits=300)
        with pytest.raises(
            ValueError,
            match=r"APyFloatAccumulatorContext: mantissa bits must be a non-negative integer less or equal to .. but -300 was given",
        ):
            _ = APyFloatAccumulatorContext(exp_bits=5, man_bits=-300)

    def test_saved_accumulator_quantization(self):
        a = fp([1.5], 5, 3)
        saved = APyFloatAccumulatorContext(5, 1)
        explicit = APyFloatAccumulatorContext(
            5, 1, quantization=QuantizationMode.TO_NEG
        )
        # The exact product 2.25 lies between 2 and 3 in E5M1.
        with APyFloatQuantizationContext(QuantizationMode.TO_POS):
            with saved:
                assert float(a @ a) == 3
            with explicit:
                assert float(a @ a) == 2
        with APyFloatQuantizationContext(QuantizationMode.TO_NEG), saved:
            assert float(a @ a) == 2

    @pytest.mark.parametrize("floating", [False, True])
    def test_reentrant_accumulator_context(self, floating):
        if floating:
            a = fp([1.5], 5, 3)
            saved = APyFloatAccumulatorContext(6, 2, seed=13)
        else:
            a = fx([0.75], 2, 2)
            saved = APyFixedAccumulatorContext(4, 1)
        before = a @ a
        seed = get_float_quantization_seed()
        with saved:
            outer = a @ a
            assert not outer.is_identical(before)
            with saved:
                assert (a @ a).is_identical(outer)
            assert (a @ a).is_identical(outer)
        assert (a @ a).is_identical(before)
        assert get_float_quantization_seed() == seed

    def test_with_quantization_context(self):
        """Test that the APyFloatAccumulatorContext interacts correctly with the APyFloatQuanizationContext."""
        with APyFloatQuantizationContext(QuantizationMode.TO_POS):
            assert get_float_quantization_mode() == QuantizationMode.TO_POS

            with APyFloatAccumulatorContext(exp_bits=5, man_bits=3):
                assert get_float_quantization_mode() == QuantizationMode.TO_POS

            with APyFloatAccumulatorContext(
                exp_bits=5, man_bits=3, quantization=QuantizationMode.TO_NEG
            ):
                assert get_float_quantization_mode() == QuantizationMode.TO_POS

    def test_with_seed(self):
        # Test setting a stochastic quantization mode without changing the seed
        set_float_quantization_seed(123)
        with APyFloatAccumulatorContext(
            exp_bits=5, man_bits=4, quantization=QuantizationMode.STOCH_EQUAL
        ):
            pass
        assert get_float_quantization_seed() == 123

        # Test setting a stochastic quantization mode and changing the seed
        with APyFloatAccumulatorContext(
            exp_bits=5,
            man_bits=4,
            quantization=QuantizationMode.STOCH_WEIGHTED,
            seed=77,
        ):
            assert get_float_quantization_seed() == 77
        assert get_float_quantization_seed() == 123

    def test_nested_seed(self):
        set_float_quantization_seed(123)
        with APyFloatAccumulatorContext(
            exp_bits=5,
            man_bits=4,
            quantization=QuantizationMode.STOCH_WEIGHTED,
            seed=456,
        ):
            assert get_float_quantization_seed() == 456
            with APyFloatAccumulatorContext(
                exp_bits=5,
                man_bits=4,
                quantization=QuantizationMode.STOCH_EQUAL,
                seed=789,
            ):
                assert get_float_quantization_seed() == 789
            assert get_float_quantization_seed() == 456
        assert get_float_quantization_seed() == 123

    def test_seed_with_quantization_context(self):
        set_float_quantization_seed(123)
        with APyFloatAccumulatorContext(
            exp_bits=5,
            man_bits=4,
            quantization=QuantizationMode.STOCH_WEIGHTED,
            seed=456,
        ):
            assert get_float_quantization_seed() == 456
            with APyFloatQuantizationContext(
                quantization=QuantizationMode.STOCH_EQUAL, seed=789
            ):
                assert get_float_quantization_seed() == 789
            assert get_float_quantization_seed() == 456
        assert get_float_quantization_mode() == QuantizationMode.TIES_EVEN
        assert get_float_quantization_seed() == 123

    def test_fx_context_state_captured_and_restored(self):
        """
        Contexts with state must be captured on enter and then properly restored on
        exit. Test especially that this holds for multiple levels of contexts.
        """
        a = fx([0.75], int_bits=2, frac_bits=2)

        # Global context where no accumulator option is applied
        assert (a @ a).is_identical(fx(0.5625, int_bits=4, frac_bits=4))

        # Outer context created, but not yet entered. Global context still applies
        ctx_outer = APyFixedAccumulatorContext(int_bits=4, frac_bits=3)
        assert (a @ a).is_identical(fx(0.5625, int_bits=4, frac_bits=4))

        # Inner context created, but not yet entered. Global context still applies
        ctx_inner = APyFixedAccumulatorContext(int_bits=4, frac_bits=1)
        assert (a @ a).is_identical(fx(0.5625, int_bits=4, frac_bits=4))

        with ctx_outer:
            assert (a @ a).is_identical(fx(0.525, int_bits=4, frac_bits=3))
            with ctx_inner:
                assert (a @ a).is_identical(fx(0.50, int_bits=4, frac_bits=1))

            # The context is restored to `ctx_outer`
            assert (a @ a).is_identical(fx(0.525, int_bits=4, frac_bits=3))

        # The context is restored to the global state
        assert (a @ a).is_identical(fx(0.5625, int_bits=4, frac_bits=4))

    def test_fp_context_state_captured_and_restored(self):
        """
        Contexts with state must be captured on enter and then properly restored on
        exit. Test especially that this holds for multiple levels of contexts.
        """
        a = fp([2.0**10 + 2.0**-10], exp_bits=7, man_bits=22)

        # Global context where no accumulator option is applied
        assert (a @ a).is_identical(fp(2.0**20 + 2.0, exp_bits=7, man_bits=22))

        # Outer context created, but not yet entered. Global context still applies
        ctx_outer = APyFloatAccumulatorContext(exp_bits=10, man_bits=48)
        assert (a @ a).is_identical(fp(2.0**20 + 2.0, exp_bits=7, man_bits=22))

        # Inner context created, but not yet entered. Global context still applies
        ctx_inner = APyFloatAccumulatorContext(
            exp_bits=7, man_bits=22, quantization=QuantizationMode.TRN_INF
        )
        assert (a @ a).is_identical(fp(2.0**20 + 2.0, exp_bits=7, man_bits=22))

        with ctx_outer:
            assert (a @ a).is_identical(
                fp(2.0**20 + 2.0 + 2.0**-20, exp_bits=10, man_bits=48)
            )
            with ctx_inner:
                assert (a @ a).is_identical(
                    fp(2.0**20 + 2.0 + 2**-2, exp_bits=7, man_bits=22)
                )

            # The context is restored to `ctx_outer`
            assert (a @ a).is_identical(
                fp(2.0**20 + 2.0 + 2.0**-20, exp_bits=10, man_bits=48)
            )

        # The context is restored to the global state
        assert (a @ a).is_identical(fp(2.0**20 + 2.0, exp_bits=7, man_bits=22))


class TestFpQuantizationContext:
    """
    This test class doesn't test if the quantization itself works, just that the context
    manager acts correctly.
    """

    default_mode = None

    def setup_class(self):
        """Save the current quantization mode so that it can be restored later for other tests."""
        self.default_mode = get_float_quantization_mode()

    def teardown_class(self):
        """Restore quantization mode."""
        set_float_quantization_mode(self.default_mode)

    def test_default_mode(self):
        assert get_float_quantization_mode() == QuantizationMode.TIES_EVEN

    def test_prerequisite(self):
        """Make sure get/set works for the quantization mode to begin with."""
        set_float_quantization_mode(QuantizationMode.TO_POS)
        assert get_float_quantization_mode() == QuantizationMode.TO_POS
        set_float_quantization_mode(QuantizationMode.TO_NEG)
        assert get_float_quantization_mode() == QuantizationMode.TO_NEG

        set_float_quantization_seed(5)
        assert get_float_quantization_seed() == 5
        set_float_quantization_seed(1 << 57)
        assert get_float_quantization_seed() == (1 << 57)

    def test_not_nested(self):
        """Single layer of context."""
        # Test setting a non-stochastic quantization mode
        set_float_quantization_mode(QuantizationMode.TO_POS)
        with APyFloatQuantizationContext(QuantizationMode.TO_NEG):
            assert get_float_quantization_mode() == QuantizationMode.TO_NEG
        assert get_float_quantization_mode() == QuantizationMode.TO_POS

        # Test setting a stochastic quantization mode without changing the seed
        set_float_quantization_seed(123)
        with APyFloatQuantizationContext(QuantizationMode.STOCH_EQUAL):
            assert get_float_quantization_mode() == QuantizationMode.STOCH_EQUAL
        assert get_float_quantization_mode() == QuantizationMode.TO_POS
        assert get_float_quantization_seed() == 123

        # Test setting a stochastic quantization mode and changing the seed
        with APyFloatQuantizationContext(QuantizationMode.STOCH_WEIGHTED, 77):
            assert get_float_quantization_mode() == QuantizationMode.STOCH_WEIGHTED
            assert get_float_quantization_seed() == 77
        assert get_float_quantization_mode() == QuantizationMode.TO_POS
        assert get_float_quantization_seed() == 123

    def test_nested(self):
        """Nested context layers."""
        set_float_quantization_mode(QuantizationMode.TO_POS)
        set_float_quantization_seed(123)
        with APyFloatQuantizationContext(QuantizationMode.STOCH_WEIGHTED, 456):
            assert get_float_quantization_mode() == QuantizationMode.STOCH_WEIGHTED
            assert get_float_quantization_seed() == 456
            with APyFloatQuantizationContext(QuantizationMode.STOCH_EQUAL, 789):
                assert get_float_quantization_mode() == QuantizationMode.STOCH_EQUAL
                assert get_float_quantization_seed() == 789
            assert get_float_quantization_mode() == QuantizationMode.STOCH_WEIGHTED
            assert get_float_quantization_seed() == 456
        assert get_float_quantization_mode() == QuantizationMode.TO_POS
        assert get_float_quantization_seed() == 123

    def test_reentrant_quantization_context(self):
        saved = APyFloatQuantizationContext(QuantizationMode.STOCH_EQUAL, seed=456)
        mode = get_float_quantization_mode()
        seed = get_float_quantization_seed()
        a = fp([1.125] * 32, 5, 3)
        with saved:
            first = a.cast(man_bits=2)
            second = a.cast(man_bits=2)
        with saved:
            assert a.cast(man_bits=2).is_identical(first)
            with saved:
                assert a.cast(man_bits=2).is_identical(first)
            assert a.cast(man_bits=2).is_identical(second)
        assert get_float_quantization_mode() == mode
        assert get_float_quantization_seed() == seed

    def test_no_exception(self):
        """Make sure no exception is raised if a seed is given for APyFloatQuantizationContext with a non-stochastic quantization mode."""
        with APyFloatQuantizationContext(QuantizationMode.TO_POS, 123):
            assert get_float_quantization_mode() == QuantizationMode.TO_POS
            assert get_float_quantization_seed() == 123
