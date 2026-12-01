/**
 * Regression tests for line-wrapped base64 in mzML (GitHub issue #313).
 *
 * xs:base64Binary allows whitespace, and many converters wrap <binary> text at
 * 76 columns. Those arrays used to decode as empty while compress() still
 * succeeded. Each fixture is rewritten with wrapped base64 and must decode,
 * and round-trip through MSZ, to the same arrays as the unwrapped original.
 */

import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { describe, it, expect, beforeAll, afterAll } from "vitest";
import { read, MZMLFile, MSZFile, BaseFile } from "../src/index.js";
import { MZML_PATH, SCIEX_MZML_PATH } from "./fixtures.js";

function wrapBase64(text: string): string {
  return text.replace(/(<binary>)([^<]*)(<\/binary>)/g, (_m, open, b64, close) => {
    const s = b64.trim();
    const lines: string[] = [];
    for (let i = 0; i < s.length; i += 76) lines.push(s.slice(i, i + 76));
    return open + lines.join("\n") + close;
  });
}

function expectSameArrays(expected: BaseFile, actual: BaseFile): void {
  expect(actual.spectra.length).toBe(expected.spectra.length);
  for (let i = 0; i < expected.spectra.length; i++) {
    expect(actual.spectra.get(i).mz).toEqual(expected.spectra.get(i).mz);
    expect(actual.spectra.get(i).intensity).toEqual(expected.spectra.get(i).intensity);
  }
}

describe.each([
  ["test.mzML", MZML_PATH],
  ["sciex_ttof6600_100.mzML", SCIEX_MZML_PATH],
])("Line-wrapped base64 (issue #313): %s", (name, originalPath) => {
  let tmpDir: string;
  let wrappedPath: string;

  beforeAll(() => {
    tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), "msz-wrapped-"));
    wrappedPath = path.join(tmpDir, `wrapped_${name}`);
    const text = fs.readFileSync(originalPath, "utf-8");
    const wrapped = wrapBase64(text);
    expect(wrapped).not.toBe(text);
    fs.writeFileSync(wrappedPath, wrapped);
  });

  afterAll(() => {
    fs.rmSync(tmpDir, { recursive: true, force: true });
  });

  it("decodes to the same arrays as the unwrapped file", () => {
    const expected = read(originalPath) as MZMLFile;
    const actual = read(wrappedPath) as MZMLFile;
    try {
      expectSameArrays(expected, actual);
    } finally {
      expected.close();
      actual.close();
    }
  });

  it("round-trips through MSZ without losing data", () => {
    const mszPath = path.join(tmpDir, "wrapped.msz");
    const wrapped = read(wrappedPath) as MZMLFile;
    const msz = wrapped.compress(mszPath) as MSZFile;
    wrapped.close();
    const expected = read(originalPath) as MZMLFile;
    try {
      expect(msz).toBeInstanceOf(MSZFile);
      expectSameArrays(expected, msz);
    } finally {
      expected.close();
      msz.close();
    }
  });
});
