"""Existing output files are refused unless overwrite=True (#303)."""

import shutil
import sys

import pytest

import mscompress
from mscompress import read
from mscompress.mszx import MSZXBuilder
from mscompress.mszx.batch import MSZXBatchFile

EXISTING = b"existing contents that must survive"


@pytest.fixture
def existing(tmp_path):
    """Return a factory that creates a file with known contents."""

    def make(name):
        path = tmp_path / name
        path.write_bytes(EXISTING)
        return path

    return make


def _assert_untouched(path):
    assert path.read_bytes() == EXISTING


# -- compress / decompress ---------------------------------------------------


def test_compress_refuses_existing_output(mzml_file_path, existing):
    out = existing("out.msz")
    with pytest.raises(FileExistsError) as exc:
        read(mzml_file_path).compress(out)
    assert exc.value.filename == str(out)
    _assert_untouched(out)


def test_compress_overwrite(mzml_file_path, existing):
    out = existing("out.msz")
    msz = read(mzml_file_path).compress(out, overwrite=True)
    assert len(msz.spectra) == len(read(mzml_file_path).spectra)


def test_compress_to_new_path_needs_no_flag(mzml_file_path, tmp_path):
    out = tmp_path / "new.msz"
    read(mzml_file_path).compress(out)
    assert out.stat().st_size > 0


def test_decompress_refuses_existing_output(msz_file_path, existing):
    out = existing("out.mzML")
    with pytest.raises(FileExistsError):
        read(msz_file_path).decompress(out)
    _assert_untouched(out)


def test_decompress_overwrite(msz_file_path, existing):
    out = existing("out.mzML")
    read(msz_file_path).decompress(out, overwrite=True)
    assert out.read_bytes() != EXISTING
    assert len(read(str(out)).spectra) == len(read(msz_file_path).spectra)


# -- extract -----------------------------------------------------------------


@pytest.mark.parametrize("src", ["mzml_file_path", "msz_file_path"])
@pytest.mark.parametrize("suffix", [".mzML", ".msz"])
def test_extract_refuses_existing_output(src, suffix, existing, request):
    path = request.getfixturevalue(src)
    out = existing(f"out{suffix}")
    with pytest.raises(FileExistsError):
        read(path).extract(out, indicies=[0, 1])
    _assert_untouched(out)

    read(path).extract(out, indicies=[0, 1], overwrite=True)
    assert len(read(str(out)).spectra) == 2


# -- .mszx -------------------------------------------------------------------


def test_mszx_builder_save_refuses_existing_output(msz_file_path, existing):
    out = existing("out.mszx")
    builder = MSZXBuilder(read(msz_file_path))
    with pytest.raises(FileExistsError):
        builder.save(out)
    _assert_untouched(out)

    builder.save(out, overwrite=True)
    assert out.read_bytes() != EXISTING


@pytest.fixture
def two_mzml(tmp_path, mzml_file_path):
    src = tmp_path / "in"
    src.mkdir()
    shutil.copy(mzml_file_path, src / "a.mzML")
    shutil.copy(mzml_file_path, src / "b.mzML")
    return src


def test_compress_batch_refuses_existing_output(two_mzml, existing):
    out = existing("batch.mszx")
    with pytest.raises(FileExistsError):
        mscompress.compress_batch(two_mzml, out)
    _assert_untouched(out)

    mscompress.compress_batch(two_mzml, out, overwrite=True)
    with MSZXBatchFile.open(out) as archive:
        assert archive.names == ["a.msz", "b.msz"]


def test_batch_writer_refuses_existing_output(existing):
    out = existing("writer.mszx")
    with pytest.raises(FileExistsError):
        mscompress.MSZXBatchWriter(out)
    # A failed open must not remove the existing file.
    _assert_untouched(out)


def test_batch_file_decompress_and_extract_msz(two_mzml, tmp_path):
    archive_path = mscompress.compress_batch(two_mzml, tmp_path / "b.mszx")
    out_dir = tmp_path / "expanded"
    with MSZXBatchFile.open(archive_path) as archive:
        archive.decompress(out_dir)
        with pytest.raises(FileExistsError):
            archive.decompress(out_dir)
        archive.decompress(out_dir, overwrite=True)

        dst = tmp_path / "a.msz"
        archive.extract_msz(0, dst)
        with pytest.raises(FileExistsError):
            archive.extract_msz(0, dst)
        archive.extract_msz(0, dst, overwrite=True)


# -- concurrent writers --------------------------------------------------------


@pytest.mark.skipif(
    sys.platform == "win32", reason="uses fcntl.flock to simulate another writer"
)
def test_overwrite_refuses_output_locked_by_another_writer(mzml_file_path, existing):
    import fcntl

    out = existing("out.msz")
    with open(out, "r+b") as holder:
        fcntl.flock(holder, fcntl.LOCK_EX)
        with pytest.raises(OSError, match="in use by another process"):
            read(mzml_file_path).compress(out, overwrite=True)
    # The other writer's file is neither truncated nor removed.
    _assert_untouched(out)

    read(mzml_file_path).compress(out, overwrite=True)
    assert out.read_bytes() != EXISTING
