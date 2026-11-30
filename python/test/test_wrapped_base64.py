"""
Regression tests for line-wrapped base64 in mzML (GitHub issue #313).

xs:base64Binary allows whitespace, and many converters wrap <binary> text at
76 columns. Those arrays used to decode as empty while compress() still
succeeded. Each fixture is rewritten with wrapped base64 and must decode, and
round-trip through MSZ, to the same arrays as the unwrapped original.
"""

import re

import numpy as np
import pytest

from mscompress import MSZFile, read


def _chunks(b64: str, width: int) -> list[str]:
    return [b64[i : i + width] for i in range(0, len(b64), width)]


# How each style lays out the base64 text inside <binary>.
_STYLES = {
    # Spec-conventional 76-column wrapping.
    "lf76": lambda b64: "\n".join(_chunks(b64, 76)),
    # CRLF line endings with indented lines (whitespace at line ends).
    "crlf_indented": lambda b64: "\r\n"
    + "".join(f"    {line}\r\n" for line in _chunks(b64, 64))
    + "  ",
    # Whitespace inside lines, which the line-based fast path can't take.
    "interior_spaces": lambda b64: " ".join(_chunks(b64, 4)),
}

_CASES = [
    ("test.mzML", "lf76"),
    ("sciex_ttof6600_100.mzML", "lf76"),
    ("sciex_ttof6600_100.mzML", "crlf_indented"),
    ("sciex_ttof6600_100.mzML", "interior_spaces"),
]


@pytest.fixture(params=_CASES, ids=[f"{f}-{s}" for f, s in _CASES])
def wrapped_pair(request, test_data_dir, tmp_path):
    """(original path, rewrapped copy path); covers the no-comp and zlib paths."""
    name, style = request.param
    original = f"{test_data_dir}/{name}"
    with open(original, encoding="utf-8", newline="") as f:
        text = f.read()
    layout = _STYLES[style]
    wrapped_text = re.sub(
        r"(<binary>)([^<]*)(</binary>)",
        lambda m: m.group(1) + layout(m.group(2).strip()) + m.group(3),
        text,
    )
    assert wrapped_text != text
    wrapped = tmp_path / f"{style}_{name}"
    with open(wrapped, "w", encoding="utf-8", newline="") as f:
        f.write(wrapped_text)
    return original, str(wrapped)


def _assert_same_arrays(expected, actual):
    assert len(expected.spectra) == len(actual.spectra)
    for i in range(len(expected.spectra)):
        np.testing.assert_array_equal(expected.get_mz_binary(i), actual.get_mz_binary(i))
        np.testing.assert_array_equal(
            expected.get_inten_binary(i), actual.get_inten_binary(i)
        )


def test_wrapped_base64_decodes(wrapped_pair):
    original, wrapped = wrapped_pair
    with read(original) as expected, read(wrapped) as actual:
        _assert_same_arrays(expected, actual)


def test_wrapped_base64_roundtrip(wrapped_pair, tmp_path):
    original, wrapped = wrapped_pair
    msz_path = tmp_path / "wrapped.msz"
    with read(wrapped) as mzml:
        mzml.compress(str(msz_path))

    with read(original) as expected, read(str(msz_path)) as msz:
        assert isinstance(msz, MSZFile)
        _assert_same_arrays(expected, msz)
