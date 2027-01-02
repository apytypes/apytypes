Floating-point dot products
===========================

Why can ``a @ b`` return NaN in APyTypes but infinity or a finite number in
NumPy, even when the inputs have the same format? Three choices affect the
result: **when each product is rounded**, **which format holds the running
sum**, and **in what order the terms are added**.

How APyTypes accumulates
------------------------

By default, APyTypes starts each real floating-point dot product at zero and
processes the terms in index order. It rounds each product to the accumulator
format *before* adding it, then rounds the sum to that same format. If
:math:`R` denotes rounding to the accumulator format, each step is

.. math::

    s_{i+1} = R\left(s_i + R(a_i b_i)\right), \qquad s_0 = 0.

For two :class:`apytypes.APyFloatArray` operands with the same format, that
format is also the default accumulator and result format. Use
:class:`apytypes.APyFloatAccumulatorContext` to choose a different format
for the products, sums and result. Changing just the format does **not**
fuse the multiplication and addition.

The accumulator inherits subnormal support if either operand supports it.
Pass ``subnormals=False`` to the context to flush tiny results to signed
zero before each rounding step. With separate operations this applies to
both products and sums. With fused operations only the group result is
flushed: two exact products of half the smallest normal can sum to a
normal value.

Matrix multiplication applies this rule to each row and column pair.
:func:`apytypes.convolve` uses the same arithmetic for each overlap.
For :class:`apytypes.APyCFloatArray`, APyTypes normally rounds the four real
multiplications in each complex product separately, forms the real and
imaginary parts, then accumulates the two parts independently.

Can infinity turn into NaN?
----------------------------

**Yes, even with finite inputs.** Once a sum reaches positive infinity,
adding any finite number or another positive infinity leaves it unchanged.
But a later product can overflow to negative infinity. Adding the two
opposite infinities gives NaN, which propagates through the remaining
additions. The same applies with the signs reversed. A NaN product, for
example from zero times infinity, also makes the sum NaN.

Consider binary16 inputs with :math:`H = 2^{15} = 32768`. Each input fits
in binary16, but :math:`2H = 65536` exceeds its largest finite value, 65504.
The exact dot product of ``[H, H, -H, 1]`` and ``[1, 1, 2, 1]`` is
:math:`H + H - 2H + 1 = 1`. Here are the running sums using round-to-nearest,
ties-to-even:

.. list-table:: Running sum after each term
    :header-rows: 1
    :stub-columns: 1

    * - Term
      - APyTypes (binary16)
      - Sequential FMA (binary16)
      - APyTypes (binary32 accumulator)
    * - ``32768 * 1``
      - 32768
      - 32768
      - 32768
    * - ``32768 * 1``
      - :math:`+\infty`
      - :math:`+\infty`
      - 65536
    * - ``-32768 * 2``
      - NaN
      - :math:`+\infty`
      - 0
    * - ``1 * 1``
      - NaN
      - :math:`+\infty`
      - 1

In the first column of sums, the second addition overflows. The third
product then rounds to :math:`-\infty` before the addition. This is why
APyTypes cannot stop at the first infinity. Other rounding modes can
produce the largest finite value instead of infinity on overflow.

What a fused multiply-add changes
---------------------------------

A fused multiply-add (FMA) rounds only once per step:

.. math::

    s_{i+1} = R(s_i + a_i b_i).

The product has no intermediate rounding or range limit. At step three,
the exact product is the finite number :math:`-65536`. Adding it to
:math:`+\infty` still gives :math:`+\infty`. With finite multiplicands,
a single chain of FMAs cannot turn an infinite sum into NaN. An infinite
input can still do so, for example in ``fma(-inf, 1, inf)``.

Fusion can also prevent overflow when the sum is still finite. In binary16,
``fma(-32768, 2, 32768)`` gives ``-32768``, whereas rounding the product first
gives :math:`-\infty`. The FMA still rounds the result of *each step*, not
just the final dot product.

Choosing an accumulation schedule
---------------------------------

For real and complex arrays, ``dot_size`` selects how many consecutive products to fuse
with the incoming sum. The default, ``None``, keeps the two rounding steps.
With a positive width, APyTypes computes the following update in software
for each group :math:`G`, rounding only once:

.. math::

    s \leftarrow R\left(s + \sum_{i \in G} a_i b_i\right).

Use ``1`` or ``"fma"`` for a chain of FMAs, and ``"full"`` for one rounding
per output. For example, the same binary16 inputs as above give three
different results without changing the accumulator format:

.. code-block:: python

    import apytypes as apy

    h = 2**15
    a = apy.APyFloatArray.from_float([h, h, -h, 1], 5, 10)
    b = apy.APyFloatArray.from_float([1, 1, 2, 1], 5, 10)
    for width in (None, apy.DotSize.FMA, apy.DotSize.FULL):
        with apy.APyFloatAccumulatorContext(5, 10, dot_size=width):
            print(float(a @ b))  # nan, inf, 1.0, respectively

Each matrix output or convolution overlap starts a new schedule. A short
last group uses only the remaining pairs. For example, an overlap of five
pairs with ``dot_size=2`` produces groups of sizes 2, 2 and 1.

Both separate and fused operations support multiple running sums:

* ``accumulators`` sets the maximum number of sums. With
  ``distribution="interleaved"`` (default), updates cycle through them.
  With ``"blocked"``, each sum receives a consecutive block of updates.
  The first blocks get one extra update if the division is uneven.
* ``reduction="sequential"`` (default) adds active sums from left to right.
  With ``"tree"``, each level adds adjacent pairs and carries an unpaired
  sum forward unchanged. Each addition rounds to the accumulator format.

With one active sum, including ``dot_size="full"``, there is no reduction.
For stochastic rounding, the new schedules process matrix outputs in
row-major order and convolution outputs in increasing index order.

Complex dot products
--------------------

For complex arrays, the group width counts **complex pairs**, not real
multiplications. Each update uses the same group for both components.
With inputs :math:`a_i + j b_i` and :math:`c_i + j d_i`, a fused update is

.. math::

    \begin{aligned}
    s_{\mathrm{re}} &\leftarrow R\left(s_{\mathrm{re}} +
      \sum_{i \in G} \left(a_i c_i - b_i d_i\right)\right), \\
    s_{\mathrm{im}} &\leftarrow R\left(s_{\mathrm{im}} +
      \sum_{i \in G} \left(a_i d_i + b_i c_i\right)\right).
    \end{aligned}

Even with ``dot_size="fma"``, both real products in each component are
combined with its incoming sum **before** rounding. For example, in
binary16, multiplying :math:`32768 + j32768` by :math:`2 + j2` gives a
real part of zero with fusion. Separate rounding gives NaN because the
two products overflow before subtraction. The imaginary part overflows
to positive infinity in both cases.

Distribution assigns both components to the same accumulator. Each
reduction addition rounds the components separately, real before imaginary.

Matching NumPy's half-precision calculation
-------------------------------------------

For two ``float16`` inputs, NumPy's `dot product`_ and `matrix multiplication`_
multiply and accumulate in ``float32``, then round the output to ``float16``.
To model those rounding points in APyTypes, widen the accumulator and cast
the result back **after** the dot product:

.. code-block:: python

    import apytypes as apy

    h = 2**15
    a = apy.APyFloatArray.from_float([h, h, -h, 1], exp_bits=5, man_bits=10)
    b = apy.APyFloatArray.from_float([1, 1, 2, 1], exp_bits=5, man_bits=10)

    print(float(a @ b))  # nan

    with apy.APyFloatAccumulatorContext(exp_bits=8, man_bits=23):
        result = a @ b
    print(float(result.cast(exp_bits=5, man_bits=10)))  # 1.0

Here it is the extra **exponent range** that matters. Increasing only the
number of mantissa bits would not make 65536 representable. Casting a NaN
result to a wider format after the calculation would also be too late.

In NumPy, explicitly multiplying the arrays first changes where rounding
occurs. For the same inputs, ``np.cumsum(a * b)`` shows the effect of
rounding both the products and each running sum to binary16:

.. code-block:: python

    import numpy as np

    h = 2**15
    a = np.array([h, h, -h, 1], dtype=np.float16)
    b = np.array([1, 1, 2, 1], dtype=np.float16)
    with np.errstate(over="ignore", invalid="ignore"):
        print(float(a @ b))  # 1.0
        print(np.cumsum(a * b).tolist())  # [32768.0, inf, nan, nan]

Why BLAS results can vary
-------------------------

For ``float32`` and ``float64``, NumPy can delegate ``@`` to a Basic Linear
Algebra Subprograms (BLAS) library. The library may select different
implementations depending on the processor, dimensions and memory layout.
A result different from APyTypes does not necessarily mean that BLAS used
a wider accumulator.

* **Separate partial sums.** OpenBLAS's Haswell `single-precision`_ and
  `double-precision`_ vector kernels use several FMA accumulators. If one
  accumulates :math:`H + H` and another :math:`-H - H`, combining them
  gives NaN. In contrast, summing :math:`H, -H, H, -H` in order gives zero.
  Every product in this example is finite.
* **Different product and sum formats.** The `OpenBLAS scalar remainder`_
  for contiguous single-precision vectors uses a double-precision sum
  but single-precision products. The sum can therefore hold :math:`2H`
  while the product :math:`-H \times 2` rounds to :math:`-\infty`.

The following measurements illustrate the difference. They are **not
guaranteed NumPy results**. They used NumPy 2.5.5 with OpenBLAS
0.3.34.237.2 (Haswell kernels) on Windows x86-64. The inputs are the same
four terms as above with :math:`H = 2^{127}` for binary32 and
:math:`H = 2^{1023}` for binary64. Longer vectors append zero products.

.. list-table:: The same dot product with different shapes and strides
    :header-rows: 1

    * - Format
      - Length
      - Contiguous vectors
      - Strided column
      - Matrix product
    * - ``float32``
      - 4
      - :math:`-\infty`
      - NaN
      - :math:`+\infty`
    * - ``float32``
      - 32
      - NaN
      - NaN
      - :math:`+\infty`
    * - ``float64``
      - 4
      - NaN
      - :math:`-\infty`
      - :math:`+\infty`
    * - ``float64``
      - 16
      - :math:`-\infty`
      - :math:`-\infty`
      - :math:`+\infty`

To compare the three layouts on your system, use identical rows in ``A``
and identical columns in ``B``. The view ``B[:, 0]`` contains the same values
as ``b`` but reads every other element in memory.

.. code-block:: python

    import numpy as np

    np.show_runtime()
    with np.errstate(over="ignore", invalid="ignore"):
        for dtype, lengths in [(np.float32, (4, 32)), (np.float64, (4, 16))]:
            h = 2.0 ** (np.finfo(dtype).maxexp - 1)
            for n in lengths:
                a = np.zeros(n, dtype=dtype)
                a[:4] = [h, h, -h, 1]
                b = np.ones(n, dtype=dtype)
                b[2] = 2
                A = np.stack([a, a])
                B = np.stack([b, b], axis=1)
                print(dtype.__name__, n, a @ b, a @ B[:, 0], (A @ B)[0, 0])

For a bit-exact reference, match the product and accumulator formats,
rounding mode, use of fusion and summation order. Matching the input and
output formats alone is not sufficient.

.. _dot product: https://github.com/numpy/numpy/blob/main/numpy/_core/src/multiarray/arraytypes.c.src#L3670-L3680
.. _matrix multiplication: https://github.com/numpy/numpy/blob/main/numpy/_core/src/umath/matmul.c.src#L268-L290
.. _single-precision: https://github.com/OpenMathLib/OpenBLAS/blob/develop/kernel/x86_64/sdot_microk_haswell-2.c
.. _double-precision: https://github.com/OpenMathLib/OpenBLAS/blob/develop/kernel/x86_64/ddot_microk_haswell-2.c
.. _OpenBLAS scalar remainder: https://github.com/OpenMathLib/OpenBLAS/blob/develop/kernel/x86_64/sdot.c#L75-L121
