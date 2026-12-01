"""
encodedLength must match the <binary> written (GitHub issue #300).

Decompression re-encodes each binary (zlib deflate, base64), and the vendored
zlib does not reproduce the source's deflate bytes, so the base64 length can
change. The <binaryDataArray> XML is copied verbatim from the source, so its
encodedLength went stale (107 of 200 arrays in the sciex fixture). The same
holds for unwrapped line-wrapped base64, and for spectra extracted from an MSZ.
"""

import re

import pytest

from mscompress import read

_ARRAY = re.compile(
    rb"<binaryDataArray\s[^>]*?encodedLength=\"(\d+)\".*?<binary>([^<]*)</binary>",
    re.S,
)
_OFFSET = re.compile(rb'<offset idRef="[^"]*">(\d+)</offset>')


def assert_encoded_lengths(data: bytes) -> int:
    """Every array's encodedLength equals its <binary> length; returns the count."""
    arrays = _ARRAY.findall(data)
    assert arrays, "no binaryDataArray elements found"
    wrong = [(int(n), len(b)) for n, b in arrays if int(n) != len(b)]
    assert not wrong, f"{len(wrong)}/{len(arrays)} wrong (attr, actual): {wrong[:5]}"
    return len(arrays)


def assert_index_offsets(data: bytes) -> None:
    """A rebuilt index still points at <spectrum / <chromatogram tags.

    Patching can shift bytes, so offsets taken before the shift would be off.
    No-op for output without an <indexList> (the sciex fixture has none).
    """
    offsets = [int(o) for o in _OFFSET.findall(data)]
    for off in offsets:
        assert data[off : off + 10] == b"<spectrum " or data[
            off : off + 14
        ] == b"<chromatogram ", off


def assert_element_encoded_lengths(spectrum) -> None:
    """Same check on a parsed <spectrum> (what get_xml returns)."""
    arrays = [e for e in spectrum.iter() if e.tag.endswith("binaryDataArray")]
    assert arrays
    for arr in arrays:
        binary = next(e for e in arr if e.tag.endswith("binary"))
        assert int(arr.attrib["encodedLength"]) == len(binary.text or "")


def _set_encoded_lengths(text: bytes, value: bytes) -> bytes:
    """Overwrite spectrum encodedLength values. Chromatograms are left alone:
    they stay in the XML stream and are written back verbatim, so a stale
    value there would be the input's problem, not decompression's."""
    head, sep, tail = text.partition(b"<chromatogramList")
    head = re.sub(rb'(encodedLength=")\d+(")', rb"\g<1>" + value + rb"\g<2>", head)
    return head + sep + tail


@pytest.fixture(params=["sciex_ttof6600_100.mzML", "test_zlib_indexed.mzML", "test.mzML"])
def source_mzml(request, test_data_dir):
    """zlib sources (lengths change on re-encode) and a no-compression one."""
    return f"{test_data_dir}/{request.param}"


def _roundtrip(src, tmp_path) -> bytes:
    msz = tmp_path / "rt.msz"
    out = tmp_path / "rt.mzML"
    with read(src) as mzml:
        mzml.compress(str(msz))
    with read(str(msz)) as f:
        f.decompress(str(out))
    return out.read_bytes()


def test_decompress_encoded_length(source_mzml, tmp_path):
    data = _roundtrip(source_mzml, tmp_path)
    assert_encoded_lengths(data)
    assert_index_offsets(data)


def test_extract_encoded_length(source_mzml, tmp_path):
    msz = tmp_path / "x.msz"
    out = tmp_path / "x.mzML"
    with read(source_mzml) as mzml:
        mzml.compress(str(msz))
    with read(str(msz)) as f:
        f.extract(str(out), indicies=list(range(min(20, len(f.spectra)))))
    assert_encoded_lengths(out.read_bytes())


def test_get_xml_encoded_length(source_mzml, tmp_path):
    msz = tmp_path / "g.msz"
    with read(source_mzml) as mzml:
        mzml.compress(str(msz))
    with read(str(msz)) as f:
        for i in range(min(20, len(f.spectra))):
            assert_element_encoded_lengths(f.get_xml(i))


# A stale value with a different digit count makes the patch shift the rest of
# the segment and the binary (memmove); the bundled fixtures never hit that, so
# force it both ways. "7" grows to the real 2-5 digits, the 12-digit value
# shrinks.
@pytest.mark.parametrize("stale", [b"7", b"123456789012"], ids=["grow", "shrink"])
@pytest.mark.parametrize("name", ["sciex_ttof6600_100.mzML", "test.mzML"])
def test_digit_count_change(name, stale, test_data_dir, tmp_path):
    with open(f"{test_data_dir}/{name}", "rb") as f:
        original = f.read()
    src = tmp_path / f"stale_{name}"
    src.write_bytes(_set_encoded_lengths(original, stale))

    data = _roundtrip(str(src), tmp_path)
    n = assert_encoded_lengths(data)
    assert_index_offsets(data)

    # Only the attribute values change: patching them back to the stale
    # value must give the same output as round-tripping the unmodified file.
    clean_dir = tmp_path / "clean"
    clean_dir.mkdir()
    clean = _roundtrip(f"{test_data_dir}/{name}", clean_dir)
    assert len(_ARRAY.findall(clean)) == n
    assert _set_encoded_lengths(data, stale).split(b"</mzML>")[0] == (
        _set_encoded_lengths(clean, stale).split(b"</mzML>")[0]
    )

    msz = tmp_path / "rt.msz"
    with read(str(msz)) as f:
        assert_element_encoded_lengths(f.get_xml(len(f.spectra) - 1))
