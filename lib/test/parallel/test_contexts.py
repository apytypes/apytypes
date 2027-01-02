##
# Testing of concurrency support for the different APyTypes contexts
#

import sys
import threading
from concurrent.futures import ThreadPoolExecutor

import pytest

from apytypes import (
    APyFixed,
    APyFixedAccumulatorContext,
    APyFixedArray,
    APyFixedCastContext,
    APyFixedConversionContext,
    APyFloat,
    APyFloatAccumulatorContext,
    APyFloatArray,
    APyFloatQuantizationContext,
    ComplexDivisionMode,
    OverflowMode,
    QuantizationMode,
    get_complex_division_mode,
    get_fixed_conversion_overflow_mode,
    get_fixed_overflow_mode,
    get_fixed_quantization_mode,
    set_complex_division_mode,
)

pytestmark = pytest.mark.skipif(
    "pyodide" in sys.modules, reason="Threading is unavailable in Pyodide"
)


@pytest.mark.float_div
def test_division_mode_is_thread_local():
    previous = get_complex_division_mode()
    try:
        set_complex_division_mode(ComplexDivisionMode.GCC)
        with ThreadPoolExecutor(max_workers=1) as pool:
            assert (
                pool.submit(get_complex_division_mode).result()
                == ComplexDivisionMode.SMITH
            )
    finally:
        set_complex_division_mode(previous)


def test_fixed_conversion_overflow_mode_is_thread_local():
    with APyFixedConversionContext(OverflowMode.SAT):
        assert get_fixed_conversion_overflow_mode() == OverflowMode.SAT
        with ThreadPoolExecutor(max_workers=1) as pool:
            assert (
                pool.submit(get_fixed_conversion_overflow_mode).result()
                == OverflowMode.WRAP
            )


# #################################################################################### #
# #                          Quantization context for APyFloat                       # #
# #################################################################################### #


def _test_apyfloat_quantization_context(success: list[bool] | None = None):
    a = APyFloat.from_float(0.25, exp_bits=2, man_bits=2)
    b = APyFloat.from_float(2.50, exp_bits=2, man_bits=2)
    assert (a + b).is_identical(APyFloat.from_float(3.00, exp_bits=2, man_bits=2))

    with APyFloatQuantizationContext(QuantizationMode.RND_ZERO):
        assert (a + b).is_identical(APyFloat.from_float(2.50, exp_bits=2, man_bits=2))
    with APyFloatQuantizationContext(QuantizationMode.RND_CONV_ODD):
        assert (a + b).is_identical(APyFloat.from_float(2.50, exp_bits=2, man_bits=2))
    with APyFloatQuantizationContext(QuantizationMode.RND_INF):
        assert (a + b).is_identical(APyFloat.from_float(3.00, exp_bits=2, man_bits=2))

    if success is not None:
        success[0] = True


def test_apyfloat_quantization_context():
    # Run test on main Python thread first
    _test_apyfloat_quantization_context()

    # Run the test on a new thread after entering a new accumulator context
    with APyFloatQuantizationContext(QuantizationMode.RND_ZERO):
        success = [False]
        t = threading.Thread(
            target=_test_apyfloat_quantization_context, args=(success,)
        )
        t.start()
        t.join()
        assert success[0]


# #################################################################################### #
# #                         Cast context for APyFixed                                # #
# #################################################################################### #


def _test_apyfixed_cast_context(success: list[bool] | None = None):
    a = APyFixed.from_float(1.5, int_bits=3, frac_bits=1)

    assert get_fixed_quantization_mode() == QuantizationMode.TRN
    assert get_fixed_overflow_mode() == OverflowMode.WRAP
    assert a.cast(int_bits=3, frac_bits=0).is_identical(
        APyFixed.from_float(1.0, int_bits=3, frac_bits=0)
    )
    assert a.cast(
        int_bits=3, frac_bits=0, quantization=QuantizationMode.RND
    ).is_identical(APyFixed.from_float(2.0, int_bits=3, frac_bits=0))

    with APyFixedCastContext(QuantizationMode.RND, OverflowMode.SAT):
        assert get_fixed_quantization_mode() == QuantizationMode.RND
        assert get_fixed_overflow_mode() == OverflowMode.SAT
        assert a.cast(int_bits=3, frac_bits=0).is_identical(
            APyFixed.from_float(2.0, int_bits=3, frac_bits=0)
        )
    with APyFixedCastContext(QuantizationMode.TRN):
        assert get_fixed_quantization_mode() == QuantizationMode.TRN
        assert get_fixed_overflow_mode() == OverflowMode.WRAP
        assert a.cast(int_bits=3, frac_bits=0).is_identical(
            APyFixed.from_float(1.0, int_bits=3, frac_bits=0)
        )

    assert get_fixed_quantization_mode() == QuantizationMode.TRN
    assert get_fixed_overflow_mode() == OverflowMode.WRAP

    if success is not None:
        success[0] = True


def test_apyfixed_cast_context():
    # Run test on main Python thread first
    _test_apyfixed_cast_context()

    # Run the test on a new thread after entering a new cast context
    with APyFixedCastContext(QuantizationMode.RND, OverflowMode.SAT):
        success = [False]
        t = threading.Thread(target=_test_apyfixed_cast_context, args=(success,))
        t.start()
        t.join()
        assert success[0]
        assert get_fixed_quantization_mode() == QuantizationMode.RND
        assert get_fixed_overflow_mode() == OverflowMode.SAT


def test_shared_cast_context_across_threads():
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
            assert pool.submit(get_fixed_overflow_mode).result() is OverflowMode.WRAP


# #################################################################################### #
# #                      Accumulator context for APyFixedArray                       # #
# #################################################################################### #


def _test_apyfixedarray_accumulator_context(success: list[bool] | None = None):
    a = APyFixedArray.from_float([0.25, 0.50], int_bits=1, frac_bits=2)
    b = APyFixedArray.from_float([0.75, 0.25], int_bits=1, frac_bits=2)

    assert (a @ b).is_identical(APyFixed.from_float(0.3125, int_bits=3, frac_bits=4))

    with APyFixedAccumulatorContext(int_bits=1, frac_bits=4):
        assert (a @ b).is_identical(
            APyFixed.from_float(0.3125, int_bits=1, frac_bits=4)
        )
    with APyFixedAccumulatorContext(int_bits=1, frac_bits=3):
        assert (a @ b).is_identical(APyFixed.from_float(0.25, int_bits=1, frac_bits=3))
    with APyFixedAccumulatorContext(int_bits=1, frac_bits=2):
        assert (a @ b).is_identical(APyFixed.from_float(0.0, int_bits=1, frac_bits=2))

    if success is not None:
        success[0] = True


def test_apyfixedarray_accumulator_context():
    # Run test on main Python thread first
    _test_apyfixedarray_accumulator_context()

    # Run the test on a new thread after entering a new accumulator context
    with APyFixedAccumulatorContext(int_bits=1, frac_bits=3):
        success = [False]
        t = threading.Thread(
            target=_test_apyfixedarray_accumulator_context, args=(success,)
        )
        t.start()
        t.join()
        assert success[0]


# #################################################################################### #
# #                      Accumulator context for APyFloatArray                       # #
# #################################################################################### #


def _test_apyfloatarray_accumulator_context(success: list[bool] | None = None):
    a = APyFloatArray.from_float([0.25, 0.50], exp_bits=2, man_bits=3)
    b = APyFloatArray.from_float([0.75, 0.25], exp_bits=2, man_bits=3)

    assert (a @ b).is_identical(APyFloat.from_float(0.375, exp_bits=2, man_bits=3))
    with APyFloatAccumulatorContext(exp_bits=10, man_bits=10):
        assert (a @ b).is_identical(
            APyFloat.from_float(0.3125, exp_bits=10, man_bits=10)
        )

    if success is not None:
        success[0] = True


def test_apyfloatarray_accumulator_context():
    # Run test on main Python thread first
    _test_apyfloatarray_accumulator_context()

    with APyFloatAccumulatorContext(exp_bits=10, man_bits=10):
        success = [False]
        t = threading.Thread(
            target=_test_apyfloatarray_accumulator_context, args=(success,)
        )
        t.start()
        t.join()
        assert success[0]
