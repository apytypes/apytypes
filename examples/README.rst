.. _examples:

========
Examples
========

Explore how the number format and the placement of rounding operations
affect a calculation:

* :ref:`sphx_glr_examples_float8.py` decodes all 256 bit patterns and shows
  how the spacing between numbers changes.
* :ref:`sphx_glr_examples_stochastic_rounding.py` shows how small increments
  can accumulate correctly on average even when each one rounds away.
* :ref:`sphx_glr_examples_iir_limit_cycles.py` shows why a fixed-point
  filter can keep oscillating after its input stops.
* :ref:`sphx_glr_examples_cordic.py` compares how rounding the data registers
  affects sine and cosine in a shift-and-add CORDIC.
* :ref:`sphx_glr_examples_fixed_point_fft.py` varies data and twiddle-factor
  widths independently, then isolates coefficient error by comparing the
  exact fixed-point transform matrix with the ideal DFT matrix.
* :ref:`sphx_glr_examples_tensor_core.py` compares ways to accumulate the
  same tile of binary16 products.
