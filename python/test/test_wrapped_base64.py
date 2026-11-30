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


def _wrap(match: re.Match) -> str:
    b64 = match.group(2).strip()
    lines = "\n".join(b64[i : i + 76] for i in range(0, len(b64), 76))
    return match.group(1) + lines + match.group(3)


@pytest.fixture(params=["test.mzML", "sciex_ttof6600_100.mzML"])
def wrapped_pair(request, test_data_dir, tmp_path):
    """(original path, wrapped copy path); covers the no-comp and zlib paths."""
    original = f"{test_data_dir}/{request.param}"
    with open(original, encoding="utf-8") as f:
        text = f.read()
    wrapped_text = re.sub(r"(<binary>)([^<]*)(</binary>)", _wrap, text)
    assert wrapped_text != text
    wrapped = tmp_path / f"wrapped_{request.param}"
    wrapped.write_text(wrapped_text, encoding="utf-8")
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
