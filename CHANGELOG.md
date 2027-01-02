# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- Floating-point scalars, arrays and accumulators support `subnormals=False`
  to flush tiny values to signed zero before rounding.
- Select complex floating-point division algorithms with `ComplexDivisionMode`,
  `set_complex_division_mode` and `APyCFloatDivisionContext`. The default remains
  Smith's method. `EXACT` rounds each component only once.
- `empty` constructors for all array types and `apytypes.empty` for creating
  arrays with uninitialized elements.
- `OverflowMode.ERROR` raises `OverflowError` on overflow in real and complex
  fixed-point casts and accumulators.
- Fixed-point numeric constructors and `fx` accept `overflow_mode`. Set the
  thread-local default with `set_fixed_conversion_overflow_mode` or temporarily
  override it with `APyFixedConversionContext`. Rounding is unchanged.
- Specializations for complex-real fixed-point multiplication and division.
- SIMD floating-point array addition, subtraction, multiplication, casts,
  and NumPy conversions, with or without subnormals.
- SIMD conversion from numeric NumPy arrays to real and complex fixed-point
  arrays with up to two limbs per component.
- Complex-real fixed-point matrix multiplication.
- Arithmetic between real fixed- and floating-point scalars or arrays and
  Python `complex` values, and between `APyFloatArray` and `APyCFloat`.
- NumPy arrays are promoted to APyTypes arrays for `+`, `-`, `*`, and `/` with
  APyTypes scalars or arrays in either order. Complex inputs give complex results.
- Real and complex fixed-point and floating-point arrays can now be created
  from NumPy arrays with dtype `numpy.float16` (binary16) or `ml_dtypes.bfloat16`.
  Fixed-point constructors also accept individual scalars of both types.
- ROM generators for (System)Verilog, Spade, Chisel, Amaranth, and Spinal HDL.
- Getters for real and imaginary part of `APyCFloatArray`.
- Support for logic NOT, AND, OR, and XOR in `APyCFloat`.
- Bitwise AND, OR, and XOR for fixed-point scalars and all array types, and
  bitwise NOT for `APyCFloatArray`. Binary operations extend both operands to
  a common format before combining their bits.
- Convenience cast functions to `APyCFloat` and `APyCFloatArray`.
- Parameter for `seed` in `APyFloatAccumulatorContext`.
- `dot_size` in `APyFloatAccumulatorContext` enables software fused multiply-adds
  (FMA), fused groups of products, and fully fused dot products for real and
  complex matrix multiplication and convolution. Products and sums still
  round separately by default.
- `accumulators`, `distribution`, and `reduction` in `APyFloatAccumulatorContext`
  control how updates are split among partial sums and combined. Both separate
  and fused operations support interleaved or blocked distribution and
  sequential or tree reduction.
- Utility function `from_bits`.
- Iterators for complex arrays.
- Extract bits for `APyFixed` and `APyFloat` using "HDL-style", inclusive,
  MSB-first indexing.
- Performance improvements for several operations, especially fixed-point
  casting, many division variants, and complex-value fixed-point array operations.
- Many creation functions have a `spec` argument where one can provide an `APy*`
  object that the new object will inherit all properties (number of bits etc) from.
- `next_up` and `next_down` for real fixed-point scalars and real arrays.
- Utility function `nextafter` for real arrays.
- Direct assignment of Python numeric types to APyTypes arrays.
- `__int__` and `__trunc__` for `APyFixed` and `APyFloat`.
- `get_fixed_quantization_mode` and `get_fixed_overflow_mode` to inspect the
  active fixed-point cast settings (#1113).
- `__bool__` for all real and complex scalars.
- `all` and `any` for all array types.

### Fixed

- `APyFixed.from_str` now rounds once at the destination precision when
  `frac_bits` is negative, before applying overflow.
- Array factories now raise `ValueError` instead of `AssertionError` for
  incomplete floating-point formats. `full` and the `*_like` factories
  reject conflicting fixed-point and floating-point specifiers.
- `fn` now combines floating-point exponent biases using the same rule as
  arithmetic instead of taking the bias of the last floating-point argument.
- `moveaxis` now rejects repeated destination axes, including equivalent
  positive and negative indices.
- Nesting the same context instance now restores the previous settings at
  each exit, including the floating-point random number generator state.
  Floating-point accumulators inherit the active quantization mode on entry
  rather than at construction when no mode is specified.
- `expand_dims` now raises `ValueError` instead of `StopIteration` for repeated
  axes, including equivalent positive and negative indices.
- `full_like` now inherits the input array's format, including its exponent
  bias, when no bit specifiers are given. It also honors explicit format
  overrides when filling complex arrays with real values.
- Constructing an `APyCFloat` from another `APyCFloat` no longer loses
  precision through an intermediate binary64 conversion.
- Floating-point array factories and unpickling now reject mantissa widths
  outside the supported range of 0 to 61 bits.
- Python could hang on exit after importing APyTypes on Windows with MinGW.
- `APyFixedAccumulatorContext` now applies `OverflowMode.SAT` and
  `OverflowMode.NUMERIC_STD` after each addition in dot products, matrix
  multiplication, and convolution.
- Real and complex fixed-point accumulator results now wrap and sign-extend
  consistently for dot products, matrix multiplication, and convolution.
- Creation of floating-point scalars and arrays from large negative Python integers.
- Wrapped fixed-point casts from multi-limb sources now store the correct signed
  value.
- Floating-point casts now preserve NaN payloads that fit in the destination
  mantissa, including when casting to the same format.
- Nearest rounding with ties away from zero when creating fixed-point values
  from integers with a negative number of fractional bits.
- Fixed-point saturation when a cast adds fractional bits and rescaling exceeds
  the source storage width.
- Bug where fixed-point rounding can cause overflow if the number of bits
  are exactly a multiple of the limb size. In turn, an overflow bug in
  `from_float` for binary64 floating-point is fixed (#1043).
- Conversion of the minimum signed 64-bit fixed-point value to Python floats
  and NumPy arrays.
- Floating-point array casts use quantization when a bias change narrows the
  exponent range.
- Proper nesting using multiple levels of APyTypes contexts.
- Utility functions `fp` and `fx` automatically detect complex-valued arrays.
- Correct output bias for logical operations on `APyFloat`.
- `APyFixedArray.to_bits` for 64-bit NumPy arrays on 32-bit systems.
- `prod` and `cumprod` are using fewer bits for fixed-point arrays, see the
  documentation for exact expressions.
- Floating-point cast for values between the largest subnormal and
  the smallest normal value of the destination format.
- Rounding to the smallest normal value in floating-point array casts.
- Floating-point addition with mixed formats.
- Floating-point addition when subnormals are rounded to normals for large mantissas.
- Overflow handling for floating-point addition with Jamming.
- Subnormal values are preserved when widening the mantissa of `APyFloat`
  and `APyFloatArray` without changing the bias.
- Different issues related to rounding with 0 mantissa bits and other extreme
  settings as well as limb transitions.

### Changed

- Multiplying an `APyCFloatArray` by an `APyFloat`, Python `float`, or Python
  `int` in either order now scales the real and imaginary parts independently.
  Removing the implicit imaginary zero can change signed zeros, results with
  infinities or NaNs, and the sequence of stochastic rounding draws.
- Floating-point formats now require at least one exponent bit. A zero-bit
  mantissa is still supported.
- Complex-real fixed-point multiplications now produce results with one less.
  integer bit compared to earlier, i.e., the number of bits one would expect.
  This also holds for operations with Python integers and floats.
- Scalar fixed-point types `APyFixed` and `APyCFixed` get their `repr`
  bit-specifiers changed to `int_bits, frac_bits` from `bits, int_bits`.
- Updated [nanobind](https://github.com/wjakob/nanobind) from v2.12.0 to v3.1.0.

### Removed

- Support for Python 3.10.
- Support for Numpy 1.

## [0.5.1] - 2026-05-06

### Fixed

- VHDL generator producing an extra `in`.
- VHDL generation when providing address table.
- Crash on division by zero for fixed-point arrays for some word lengths on some
  platforms.
- Bug in mixed multi-limb array-scalar fixed-point addition and subtraction.

### Changed

- BREAKING: Division by zero for fixed-point arrays will now always raise a
  `ZeroDivisionError`.

## [0.5.0] - 2026-04-09

### Added

- A domain: <https://apytypes.org/>
- An [interactive playground](https://apytypes.org/playground.html) on the
  APyTypes website.
- Implemented `.to_bits()` and `.from_bits()` for `APyCFloat`.
- LaTeX representation for `APyCFixed` and `APyCFloat`.
- Array comparisons
- Array slicing with boolean arrays slices (`__getitem__` and `__setitem__`)
- Scalars are now instances of :py:class:`~numbers.Number` and
  :py:class:`~numbers.Real` and/or :py:class:`~numbers.Complex`
  (as appropriate).
- `real` and `imag` properties for `APyFixed`, `APyFloat`, `APyFixedArray`, and
  `APyFloatArray`.
- `trailing_zeros` property for `APyFixed`, `APyCFixed`, and `APyFixedArray`.
- `leading_zeros`, `leading_ones`, and `leading_signs` properties for
  `APyCFixed` and `APyFixedArray`
- `is_zero` property for `APyFixedArray`
- `to_fraction()` and `as_integer_ratio()` for `APyFixed` and `APyFloat`.
- All scalar classes have a `from_number` method which aliases
`from_float`/`from_complex` to match the naming in Python 3.14.
- Support for (de-)serialization of APyTypes' data types using the Python
  [pickle](https://docs.python.org/3/library/pickle.html) module.
- Complex conjugate and Hermitian transpose.
- Convenience vector-matrix multiplication (as in Numpy, Pytorch, etc):
  - `[ M ] @ [ M x N ]` ==> `[ 1 x M ] @ [ M x N ]` ==> `[ 1 x N ]` ==> `[ N ]`
- Mixed real-complex array arithmetic.
- Thread pool for matrix multiplication.
- Vector outer products (`apytypes.outer`).
- SIMD fixed-point array conjugate.
- Support for interaction with PyTorch, TensorFlow, JAX, and CuPy (in addition
  to NumPy).
- Optimizations for double-limb operations, in particular fixed-point division.
- Optimizations for conversion of fixed-point numbers with at most 64 bits to floating-point.
- `ConvolutionMode` enum that can be used instead of a string.

### Fixed

- Bug in fixed-point mixed real/complex arithmetic when operands have different
  word lengths.
- Bug in `APyFloat.from_float` when result is larger than max value and
  therefore should be infinity.
- Tests can run with VUnit version 5 installed.
- Bug resulting in wrong fixed-point numbers when multi-limb
  `APy(C)FixedArray.from_float` is applied to negative Numpy integers.
- Segmentation violation when initializing APyTypes arrays from zero-dimensional
  Numpy arrays.
- Segmentation violation in `APyCFixedArray` for division-by-zero.
- Bug where array bit-constructors initialized from NumPy arrays resulted in
  wrong array values or downright caused a segmentation violation.
- Issues in LaTeX rendering of special floating-point values.

### Changed

- Updated [fmt](https://github.com/fmtlib/fmt) from v11.2.0 to v12.0.0
- Updated [nanobind](https://github.com/wjakob/nanobind) from v2.8.0 to v2.12.0.
- The earlier private module `_typing` is now made public as `typing`.
  This contains the type aliases `APyArray` and `APyScalar` which correspond to
  all array and scalar classes, respectively.

## [0.4.0] - 2025-09-09

### Added

- Complex-valued floating-point types:
  - `APyCFloat`, a complex scalar floating-point type.
  - `APyCFloatArray`, a complex array floating-point type.
- `APyFloat.zero`, to create floating-point objects initialized to zero.
- ARM-Linux wheels.
- Specialized overload typing signatures for array functions and utility
  functions.
- Array creation methods: `fullrange`, `meshgrid`.
- CSV import/export of arrays: `import_csv` and `export_csv`.
- `to_numpy` and `__array__` now accepts `dtype` and `copy` arguments.

### Fixed

- Rounding error with `QuantizationMode.JAM` using APyTypes floating-points if an
  arithmetic result equals zero.
- Bug in `APyFloat.__lt__` for comparison of floating-points of different
  formats.
- Bug in `APyCFixedArray.__init__` where all elements become real.
- Proper string formatting for APyTypes arrays:
  - Array `__repr__` methods.
  - Array `__str__` methods.
- Improved type hints for APyArray methods.
- Bug in `APyFixedArray.from_float` when converting from `APyFixed` (issue #683).
- Bug in multi-limb `APyFixedArray.max` and `APyFixedArray.min` (issue #721).
- Wrong name in fixed-point division exception message (`__div__` -> `__truediv__`)
- Inconsistency in formatting of complex-valued numbers (e.g., `(1.0+2.5j)` for
  scalars and `[1.0+2.5j]` for arrays)
- Bug in floating-point matrix multiplications when inside accumulator contexts
  using quantization modes `TRN_INF` and `TRN_AWAY`.
- Bug in floating-point `.to_bits()` and `.from_bits()` for large formats
  on 32-bit systems.

### Changed

- Updated [fmt](https://github.com/fmtlib/fmt) from v11.1.1 to v11.2.0
- Updated [nanobind](https://github.com/wjakob/nanobind) from v2.4.0 to v2.8.0.
- Updated [highway](https://github.com/google/highway) from v1.2.0 to v1.3.0.
- `APyFixedArray` inner products now returns `APyFixed`, instead of returning
  an `APyFixedArray` with a single element.
- `APyFloatQuantizationContext` now accepts the seed parameter for all quantization
  modes, although it is only used for the stochastic ones.
- Initialize tensors with [Iterable](https://docs.python.org/3/library/collections.abc.html#collections.abc.Iterable)
  instead of [Sequence](https://docs.python.org/3/library/collections.abc.html#collections.abc.Sequence).
- BREAKING: arguments related to word length/data type are now keyword only
  in array utility functions.

## [0.3.1] - 2025-04-01

### Added

- `inf` and `nan` functions to create floating-point objects initialized
  to infinity or NaN.

### Fixed

- Bug in `APyFloat` addition/subtraction when the exponent difference was larger
  than 64, introduced in v0.3.0.
- Bug in `from_float` when creating an `APyFloat` from an `APyFixed`.
- `ones_like` and `zeros_like` now support `APyCFixedArray` input.
- Bug in `APyCFixedArray.rdiv` (scalar divided by array) word-length evaluation.
- Bug in `APyFloat` addition when operands are of different formats and both
  are exactly equal to zero.

## [0.3.0] - 2025-03-23

### Added

- In `arange`, the array type can be deduced from its arguments if no
  bit-specifiers are given.
- Added optional parameter for `bias` in array creation functions that were
  missing it.
- Added `APyFloatArray.from_bits` to create floating-point arrays from bit patterns.
- It is now possible to assign parts of arrays as `APyFixedArray.__setitem__` and
  `APyFloatArray.__setitem__` has been added.
- `fx` and `fp` functions to create fixed-point and floating-point objects of
  correct type (scalar or array) depending on argument.
- `fn` utility function to easily evaluate functions with APy-classes and get a
  result with the same format.
- New complex-valued data types:
  - `APyCFixed`, a scalar fixed-point complex type.
  - `APyCFixedArray`, an array fixed-point complex type.
- `APyFloatArray.convolve` now supports accumulator contexts.
- VHDL code generation for ROMs.
- It is possible to perform arithmetic with Numpy arrays, automatically converting
  the Numpy array to an APyArray of the same size and type as the APyArray argument.
- `from_float` now accepts APyTypes scalars.
- Wheels for Python 3.13.
- `copy`-method added for the array and scalar classes. This also includes support
  for the Python `copy.copy` and `copy.deepcopy` functions.
- Single limb abs and negation now use SIMD instructions.
- Integer powers of `APyFixed`.
- Fixed-point multiplication, including matrix multiplication, is faster for
  single limb arguments resulting in a two-limb result.
- Support for unary plus: `+X`, `__pos__`.
- Support for logic not: `~X`, `__invert__`.

### Fixed

- APyTypes contexts now supports multi-threading.
- Incorrect fixed-point quantization in `RND_INF` and `RND_MIN_INF` when source
  has multiple of 64 bits.
- Incorrect fixed-point rounding in `APyFixedArray.from_array` on Windows.
- Incorrect LaTeX-representation of negative fixed-point scalars.
- Incorrect casting of large integers in `APyFixedArray.from_*`.
- Incorrect accumulation in `APyFixedArray.cumsum()` and
  `APyCFixedArray.cumsum()` when result has more limbs than source.
- Crash in `sum`, `cumsum`, `prod`, and `cumprod` for empty arrays.
- Fixed-point to floating-point conversion properly rounds to `+-inf`.

### Changed

- Updated [nanobind](https://github.com/wjakob/nanobind) from v2.1.0 to v2.4.0.
- Updated [fmt](https://github.com/fmtlib/fmt) from v10.2.0 to v11.1.1
- Updated [highway](https://github.com/google/highway) from v1.1.0 to v1.2.0.

### Removed

- Mini-GMP is no longer used. Instead, a local multi-precision integer library
  written in C++ is used.
- Support for Python 3.9.

## [0.2.2] - 2024-10-03

### Fixed

- Fix nanobind interaction with cocotb.

## [0.2.1] - 2024-09-19

### Fixed

- Memory-access bug in `APyFloatArray.cumsum`.
- Bug where `APyFixedArray` multiplicative methods could give wrong result for
  multi-limb products if the right-hand side have longer word-length than the
  left-hand side.
- Memory leak in nanobind wrapper library.
- Correct subnormal conversions between `APyFixed(Array)` and `float`.
- Improved `arange`. It now handles quantization accurately and does not
  allow infinity and NaN as inputs.

### Changed

- Updated [nanobind](https://github.com/wjakob/nanobind) from v2.0.0 to v2.1.0.

## [0.2.0] - 2024-09-13

### Added

- Added methods `next_up()` and `next_down()` for floating-point scalars.
- Broadcasting support
  [as NumPy](https://numpy.org/doc/stable/user/basics.broadcasting.html).
  - `APyFixedArray.broadcast_to()`
  - `APyFloatArray.broadcast_to()`
  - Automatic broadcasting on array arithmetic
- Support arithmetic between APyTypes classes and Python's built-in floats and
  ints.
- Support for automatic stub generation added.
- Docstrings are made compatible with
  [doctest](https://docs.python.org/3/library/doctest.html), which is
  run in the CI.
- Linting using [ruff](https://docs.astral.sh/ruff/) is added to pre-commit and
  CI.
- Array manipulation and mathematical functions added:
  - `squeeze()`
  - `reshape()`
  - `flatten() / ravel()`
  - `convolve()`
  - `sum()`
  - `cumsum()`
  - `nansum()`
  - `nancumsum()`
  - `prod()`
  - `cumprod()`
  - `nanprod()`
  - `nancumprod()`
  - `moveaxis()`
  - `swapaxis()`
  - `expand_dims()`
  - `max()`
  - `min()`
  - `nanmax()`
  - `nanmin()`
- Array creation functions added:
  - `arange()`
  - `eye()`
  - `identity()`
  - `ones()`
  - `ones_like()`
  - `zeros()`
  - `zeros_like()`
  - `full()`
  - `full_like()`
- Added `to_bits()` to array types.
- Significantly improved indexing of arrays.
- Added support for higher dimensions (ndim > 2) in `transpose()`.

### Changed

- Updated [nanobind](https://github.com/wjakob/nanobind) dependency from v1.9.2
  to v2.0.0.
- [ruff](https://docs.astral.sh/ruff/) is used instead of black to format the code.

### Fixed

- Smaller fixes in quantization for floating-point scalar multiplication.
- Fix in floating-point `cast`-method when result became subnormal.
- Fix bug in `APyFixedArray.__truediv__()` where program crashes on long-limb
  zero denominators.
- Fix bug where single-dimensional tuple representations missed out on a comma.
- Fix bug in comparison between floating-point infinity and fixed-point numbers.
- Start uploading source distributions of APyTypes to PyPI on releases.
- Fixed bug where `APyFixedArray.from_array()` initialized the wrong stored
  value from floating-point values that are too small for its representation.
  (#487)
- No longer consider zero a subnormal number.

### Removed

## [0.1.0] - 2024-05-15

Initial release.

[unreleased]: https://github.com/apytypes/apytypes/compare/v0.5.1...HEAD
[0.5.1]: https://github.com/apytypes/apytypes/releases/tag/v0.5.1
[0.5.0]: https://github.com/apytypes/apytypes/releases/tag/v0.5.0
[0.4.0]: https://github.com/apytypes/apytypes/releases/tag/v0.4.0
[0.3.1]: https://github.com/apytypes/apytypes/releases/tag/v0.3.1
[0.3.0]: https://github.com/apytypes/apytypes/releases/tag/v0.3.0
[0.2.2]: https://github.com/apytypes/apytypes/releases/tag/v0.2.2
[0.2.1]: https://github.com/apytypes/apytypes/releases/tag/v0.2.1
[0.2.0]: https://github.com/apytypes/apytypes/releases/tag/v0.2.0
[0.1.0]: https://github.com/apytypes/apytypes/releases/tag/v0.1.0
