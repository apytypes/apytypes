import os
import subprocess
import sys

import pytest


@pytest.mark.skipif(sys.platform == "emscripten", reason="No subprocess support")
@pytest.mark.parametrize("use_pool", [False, True], ids=["import", "matmul"])
def test_thread_pool_shutdown(use_pool):
    # A hang occurs after Python finishes executing, so check the process exit.
    code = "import apytypes as apy\nassert apy.n_threads() == 2\n"
    if use_pool:
        code += """
apy.reset_thread_pool(3)
assert apy.n_threads() == 3
a = apy.ones((32, 32), exp_bits=5, man_bits=10)
assert (a @ a)[0, 0] == 32
"""
    subprocess.run(
        [sys.executable, "-c", code],
        env={**os.environ, "APYTYPES_THREAD_COUNT": "2"},
        check=True,
        timeout=30,
    )
