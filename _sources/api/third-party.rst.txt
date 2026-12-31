Third-party array libraries
===========================

APyTypes can interoperate with several third-party array libraries.
These can be used as input to APyTypes functions.
APyTypes arrays can be converted to these formats and comparisons can generate results in these formats.

It is required to install these third-party libraries separately if you want to use them.

Arithmetic with NumPy arrays
----------------------------

.. versionadded:: 0.6

When you combine an APyTypes scalar or array with a NumPy array using
``+``, ``-``, ``*`` or ``/``, the NumPy operand is converted **before** arithmetic,
regardless of operand order. It inherits the fixed-point or floating-point
format of the APyTypes operand, including any custom exponent bias.
The usual APyTypes broadcasting and result-format rules then apply.

For example, the following two expressions give identical results::

    import numpy as np
    import apytypes as apy

    a = apy.APyFloat.from_float(1.25, exp_bits=5, man_bits=3, bias=12)
    n = np.array([0.3 + 1j, 2.7 - 0.5j])
    result = n - a
    expected = apy.APyCFloatArray.from_array(n, spec=a) - a
    assert result.is_identical(expected)

The result is a complex APyTypes array if either operand is complex.
NumPy scalars and zero-dimensional arrays act like Python scalars.
To perform arithmetic in NumPy instead, explicitly convert the APyTypes
array with ``np.asarray``.

Array library selection
-----------------------

The following third-party array libraries are supported

- [NumPy](https://numpy.org/)
- [PyTorch](https://pytorch.org/)
- [TensorFlow](https://www.tensorflow.org/)
- [JAX](https://jax.readthedocs.io/)
- [CuPy](https://cupy.dev/)

These are represented by the enumeration :class:`ThirdPartyArrayLibrary`.

.. autoclass:: apytypes.ThirdPartyArrayLibrary

   .. autoattribute:: NUMPY

        Use NumPy.

   .. autoattribute:: PYTORCH

        Use PyTorch.

   .. autoattribute:: TENSORFLOW

        Use TensorFlow.

   .. autoattribute:: JAX

        Use JAX.

   .. autoattribute:: CUPY

        Use CuPy.

To choose which third-party library to use for output arrays,
the following functions are provided

.. autofunction:: apytypes.set_array_library

.. autofunction:: apytypes.get_array_library
