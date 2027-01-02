project(
    'apytypes',
    'cpp', 'c',
    default_options : [
      'cpp_std=c++17',
      'c_std=c17',
      'b_lto=true',
      'b_ndebug=if-release',
      'warning_level=2',
    ],
    version : run_command(
      # meson-python sets 'python' in its native file. On Windows, 'python3'
      # on PATH can belong to cibuildwheel rather than the isolated build.
      find_program('python', 'python3', native: true), '-m', 'setuptools_scm', check: true
    ).stdout().strip(),
    meson_version : '>=1.1',
)

# Specify the compile-time limb size. Exactly one of `32`, `64`, or `NATIVE`
if get_option('limb_size') == 'native'
    add_project_arguments(
        '-DCOMPILER_LIMB_SIZE=NATIVE',
        language: ['cpp', 'c'],
    )
elif get_option('limb_size') == '32'
    add_project_arguments(
        '-DCOMPILER_LIMB_SIZE=32',
        language: ['cpp', 'c'],
    )
elif get_option('limb_size') == '64'
    add_project_arguments(
        '-DCOMPILER_LIMB_SIZE=64',
        language: ['cpp', 'c'],
    )
else
    error('APyTypes option `limb_size` not properly set')
endif

# Specify the APyTypes assertion style. Exactly one of `python_exception` or
# `c_assertion`
if get_option('assertion_style') == 'python_exception'
    add_project_arguments(
        '-DASSERTION_STYLE=1',
        language: ['cpp', 'c'],
    )
elif get_option('assertion_style') == 'c_assertion'
    add_project_arguments(
        '-DASSERTION_STYLE=2',
        language: ['cpp', 'c'],
    )
else
    error('APyTypes option `assertion_style` not properly set')
endif


# Disable nanobind leak warnings on release builds
if get_option('buildtype') == 'release'
  add_project_arguments('-DNANOBIND_LEAK_WARNINGS=0', language: ['cpp'])
else
  add_project_arguments('-DNANOBIND_LEAK_WARNINGS=1', language: ['cpp'])
endif

# Python module includes
py3 = import('python').find_installation('python3', pure: false)
py3_dep = py3.dependency()

# Free-threaded nanobind includes windows.h before using std::max.
if host_machine.system() == 'windows'
    add_project_arguments('-DNOMINMAX', language: 'cpp')
endif

# Nanobind dependency
nanobind_dep = dependency('nanobind')

# Threadpool dependency
if host_machine.cpu_family().contains('wasm')
  threadpool_dep = declare_dependency()
else
  threadpool_dep = dependency('bshoshany-thread-pool')
endif

# Google Highway SIMD dynamic dispatching library
# Thanks germandiagogomez for the Meson/CMake fix for Google Highway
cmake = import('cmake')
cmake_opts = cmake.subproject_options()
if get_option('buildtype') == 'release'
    cmake_opts.add_cmake_defines({
        'CMAKE_BUILD_TYPE'    : 'Release',
    })
endif

# No need to build extras for Google Highway
cmake_opts.add_cmake_defines({
    'HWY_ENABLE_TESTS'    : 'OFF',
    'HWY_ENABLE_CONTRIB'  : 'OFF',
    'HWY_ENABLE_INSTALL'  : 'OFF',
    'HWY_ENABLE_EXAMPLES' : 'OFF',
})

hwy = cmake.subproject('highway', options: cmake_opts)
hwy_dep = hwy.dependency('hwy', include_type: 'system')

py3.install_sources(
    [
        'lib/apytypes/__init__.py',
        'lib/apytypes/_apytypes.pyi',
        'lib/apytypes/_array_functions.py',
        'lib/apytypes/typing.py',
        'lib/apytypes/_utils.py',
        'lib/apytypes/amaranth.py',
        'lib/apytypes/chisel.py',
        'lib/apytypes/clash.py',
        'lib/apytypes/spade.py',
        'lib/apytypes/spinal_hdl.py',
        'lib/apytypes/verilog.py',
        'lib/apytypes/vhdl.py',
        'lib/apytypes/py.typed',
    ],
    subdir: 'apytypes'
)

# Version handling
fs = import('fs')
if fs.exists('_version.py')
    py3.install_sources('_version.py', subdir: 'apytypes')
else
    cfg = configuration_data()
    cfg.set_quoted('VCS_TAG', meson.project_version())
    configure_file(
        input: 'lib/apytypes/_version.py.in', output: '_version.py',
        configuration: cfg,
        install: true,
        install_tag: 'python-runtime',
        install_dir: py3.get_install_dir() / 'apytypes'
    )
endif

# fmt
fmt = subproject('fmt', default_options: ['header-only=true'])
fmt_dep = fmt.get_variable('fmt_header_only_dep')

# Unoptimized MSVC builds (notably Windows coverage) can exceed the COFF
# section limit in the fixed-point array kernels. Meson already sets /EHsc.
msvc_syntax = meson.get_compiler('cpp').get_argument_syntax() == 'msvc'

# Python module
py3.extension_module(
    '_apytypes',
    sources : files([
        'src/apycfixed.cc',
        'src/apycfixed_wrapper.cc',
        'src/apycfixedarray.cc',
        'src/apycfixedarray_iterator.cc',
        'src/apycfixedarray_wrapper.cc',
        'src/apycfloat.cc',
        'src/apycfloat_wrapper.cc',
        'src/apycfloatarray.cc',
        'src/apycfloatarray_iterator.cc',
        'src/apycfloatarray_wrapper.cc',
        'src/apyfixed.cc',
        'src/apyfixed_wrapper.cc',
        'src/apyfixedarray.cc',
        'src/apyfixedarray_iterator.cc',
        'src/apyfixedarray_wrapper.cc',
        'src/apyfloat.cc',
        'src/apyfloat_wrapper.cc',
        'src/apyfloatarray.cc',
        'src/apyfloatarray_iterator.cc',
        'src/apyfloatarray_wrapper.cc',
        'src/apytypes_common.cc',
        'src/apytypes_context.cc',
        'src/apytypes_context_wrapper.cc',
        'src/apytypes_mp.cc',
        'src/apytypes_simd.cc',
        'src/apyfixed_simd.cc',
        'src/apyfloat_simd.cc',
        'src/apytypes_wrapper.cc',
    ]),
    dependencies : [py3_dep, nanobind_dep, hwy_dep, fmt_dep, threadpool_dep],
    cpp_args: msvc_syntax ? ['/bigobj'] : ['-fexceptions'],
    link_args: msvc_syntax ? [] : ['-fexceptions'],
    subdir: 'apytypes',
    install: true,
)
