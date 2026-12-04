"""Public close() on BaseFile (MSZFile / MZMLFile)."""

import os
import sys

import pytest

from mscompress import MSZFile, MZMLFile, read

_FD_DIR = "/dev/fd" if sys.platform == "darwin" else "/proc/self/fd"


def _open_fds():
    return len(os.listdir(_FD_DIR))


needs_fd_dir = pytest.mark.skipif(
    not os.path.isdir(_FD_DIR), reason="no per-process fd directory"
)


@pytest.fixture(params=["msz", "mzml"])
def file_path(request, msz_file_path, mzml_file_path):
    return msz_file_path if request.param == "msz" else mzml_file_path


def test_close_exists_on_both_types():
    assert callable(MSZFile.close)
    assert callable(MZMLFile.close)


def test_close_is_idempotent(file_path):
    f = read(file_path)
    f.close()
    f.close()


def test_close_then_context_exit_is_noop(file_path):
    with read(file_path) as f:
        f.close()


@needs_fd_dir
def test_close_releases_file_descriptor(file_path):
    before = _open_fds()
    f = read(file_path)
    assert _open_fds() > before
    f.close()
    assert _open_fds() == before


def test_close_after_reading(msz_file_path):
    f = read(msz_file_path)
    assert len(f.spectra[0].mz) > 0
    f.close()
    f.close()
