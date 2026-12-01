/**
 * Existing output files are refused unless `overwrite: true` is passed (#303).
 */

import { describe, it, expect, beforeEach, afterEach } from "vitest";
import * as fs from "node:fs";
import * as os from "node:os";
import * as path from "node:path";
import {
  read,
  MSZFile,
  MSZXBatchFile,
  MSZXBatchWriter,
  MSZXBuilder,
  MZMLFile,
  compressBatch,
} from "../src/index.js";
import { MSZ_PATH, MZML_PATH } from "./fixtures.js";

const EXISTING = "existing contents that must survive";

let tmp: string;

beforeEach(() => {
  tmp = fs.mkdtempSync(path.join(os.tmpdir(), "mscompress-overwrite-"));
});

afterEach(() => {
  fs.rmSync(tmp, { recursive: true, force: true });
});

function existing(name: string): string {
  const p = path.join(tmp, name);
  fs.writeFileSync(p, EXISTING);
  return p;
}

function expectUntouched(p: string): void {
  expect(fs.readFileSync(p, "utf8")).toBe(EXISTING);
}

function expectEexist(fn: () => unknown): void {
  let caught: unknown;
  try {
    fn();
  } catch (err) {
    caught = err;
  }
  expect(caught).toBeInstanceOf(Error);
  expect((caught as NodeJS.ErrnoException).code).toBe("EEXIST");
}

describe("compress / decompress", () => {
  it("compress refuses an existing output, then overwrites with overwrite: true", () => {
    const out = existing("out.msz");
    const mzml = new MZMLFile(MZML_PATH);
    try {
      expectEexist(() => mzml.compress(out));
      expectUntouched(out);

      const msz = mzml.compress(out, { overwrite: true });
      expect(msz.spectra.length).toBe(mzml.spectra.length);
      msz.close();
    } finally {
      mzml.close();
    }
  });

  it("compress to a new path needs no option", () => {
    const out = path.join(tmp, "new.msz");
    const mzml = new MZMLFile(MZML_PATH);
    try {
      mzml.compress(out).close();
      expect(fs.statSync(out).size).toBeGreaterThan(0);
    } finally {
      mzml.close();
    }
  });

  it("decompress refuses an existing output, then overwrites with overwrite: true", () => {
    const out = existing("out.mzML");
    const msz = new MSZFile(MSZ_PATH);
    try {
      expectEexist(() => msz.decompress(out));
      expectUntouched(out);

      msz.decompress(out, { overwrite: true }).close();
      expect(fs.readFileSync(out, "utf8")).not.toBe(EXISTING);
    } finally {
      msz.close();
    }
  });
});

describe("extract", () => {
  for (const [label, src] of [
    ["mzML", MZML_PATH],
    ["msz", MSZ_PATH],
  ] as const) {
    for (const suffix of [".mzML", ".msz"]) {
      it(`${label} -> ${suffix} refuses an existing output`, () => {
        const out = existing(`out${suffix}`);
        const file = read(src);
        try {
          expectEexist(() => file.extract(out, { indices: [0, 1] }));
          expectUntouched(out);

          const result = file.extract(out, { indices: [0, 1], overwrite: true });
          expect(result.spectra.length).toBe(2);
          result.close();
        } finally {
          file.close();
        }
      });
    }
  }
});

describe(".mszx", () => {
  it("MSZXBuilder.save / saveSync refuse an existing archive", async () => {
    const out = existing("out.mszx");
    const msz = new MSZFile(MSZ_PATH);
    try {
      const builder = new MSZXBuilder(msz);
      await expect(builder.save(out)).rejects.toMatchObject({ code: "EEXIST" });
      expectEexist(() => builder.saveSync(out));
      expectUntouched(out);

      await builder.save(out, { overwrite: true });
      expect(fs.readFileSync(out, "utf8")).not.toBe(EXISTING);
    } finally {
      msz.close();
    }
  });

  it("MSZXBatchWriter refuses an existing archive without removing it", () => {
    const out = existing("writer.mszx");
    expectEexist(() => new MSZXBatchWriter(out));
    expectUntouched(out);
  });

  it("compressBatch and MSZXBatchFile.decompress honor overwrite", async () => {
    const inDir = path.join(tmp, "in");
    fs.mkdirSync(inDir);
    fs.copyFileSync(MZML_PATH, path.join(inDir, "a.mzML"));
    fs.copyFileSync(MZML_PATH, path.join(inDir, "b.mzML"));

    const out = existing("batch.mszx");
    await expect(compressBatch(inDir, out)).rejects.toMatchObject({ code: "EEXIST" });
    expectUntouched(out);
    await compressBatch(inDir, out, { overwrite: true });

    const archive = MSZXBatchFile.open(out);
    try {
      expect(archive.names).toEqual(["a.msz", "b.msz"]);
      const outDir = path.join(tmp, "expanded");
      archive.decompress(outDir);
      expectEexist(() => archive.decompress(outDir));
      archive.decompress(outDir, { overwrite: true });
    } finally {
      archive.close();
    }
  });
});
