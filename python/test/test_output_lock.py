"""Output files are overwritten, but never while another process writes them (#303)."""

import sys

import pytest

from mscompress import read

pytestmark = pytest.mark.skipif(
    sys.platform == "win32", reason="uses fcntl.flock to simulate another writer"
)


def test_compress_overwrites_existing_output(mzml_file_path, tmp_path):
    out = tmp_path / "out.msz"
    out.write_bytes(b"stale contents that must be replaced")

    read(mzml_file_path).compress(str(out))

    assert read(str(out)).spectra[0] is not None
    assert not out.read_bytes().startswith(b"stale")


def test_compress_refuses_output_locked_by_another_writer(mzml_file_path, tmp_path):
    import fcntl

    out = tmp_path / "out.msz"
    original = b"another writer's in-progress output"
    out.write_bytes(original)

    with open(out, "r+b") as holder:
        fcntl.flock(holder, fcntl.LOCK_EX)
        with pytest.raises(OSError, match="in use by another process"):
            read(mzml_file_path).compress(str(out))

    # The other writer's file must be left untouched (not truncated or removed).
    assert out.read_bytes() == original

    # Once the lock is released, overwriting works again.
    read(mzml_file_path).compress(str(out))
    assert read(str(out)).spectra[0] is not None
