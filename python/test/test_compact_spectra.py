"""Spectra written back to back, with no whitespace between them.

Some converters (e.g. raw2ms) write ``</spectrum><spectrum ...>``. Reading a
spectrum back from an MSZ copied one byte past ``</spectrum>``: harmless when
that byte is a newline, but here it is the next spectrum's ``<``, so its XML
failed to parse and MSZ -> mzML extraction wrote ``</spectrum><<spectrum``.
"""

import re
import xml.etree.ElementTree as ET
from pathlib import Path

import pytest
from mscompress import MSZFile, read


@pytest.fixture
def compact_msz(mzml_file_path, tmp_path):
    text = Path(mzml_file_path).read_text()
    compact = re.sub(r"</spectrum>\s+<spectrum", "</spectrum><spectrum", text)
    assert compact != text
    mzml_path = tmp_path / "compact.mzML"
    mzml_path.write_text(compact)
    msz_path = tmp_path / "compact.msz"
    with read(mzml_path) as mzml:
        mzml.compress(output=msz_path)
    return msz_path


def test_compact_spectrum_xml(compact_msz):
    with read(compact_msz) as msz:
        assert isinstance(msz, MSZFile)
        assert len(msz.spectra) == 50
        for i, spectrum in enumerate(msz.spectra):
            element = spectrum.xml
            assert element.tag == "spectrum"
            assert element.get("index") == str(i)


def test_compact_extract_to_mzml(compact_msz, tmp_path):
    output_path = tmp_path / "extracted.mzML"
    with read(compact_msz) as msz:
        msz.extract(output=output_path, indicies=[0, 1, 2])

    ET.parse(output_path)
    assert "<<" not in output_path.read_text()
    with read(output_path) as extracted:
        assert [s.scan for s in extracted.spectra] == [1, 2, 3]
