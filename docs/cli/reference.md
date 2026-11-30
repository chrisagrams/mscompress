# Command reference

```
Usage: mscompress [OPTION...] input_file [output_file]
```

## Compression options

| Flag | Long | Argument | Default | Description |
|------|------|----------|---------|-------------|
| `-t` | `--threads` | num | auto | Worker thread count |
| `-z` | `--mz-lossy` | algorithm | — | m/z transform: `cast`, `cast16`, `delta16`, `delta24`, `delta32`, `bitpack`, `vbr`, `vdelta16`, `vdelta24` |
| `-i` | `--int-lossy` | algorithm | — | Intensity transform: `cast`, `log`, `vbr`, ... |
| — | `--mz-scale-factor` | float | algorithm default | Quantization parameter for m/z transform |
| — | `--int-scale-factor` | float | algorithm default | Quantization parameter for intensity transform |
| — | `--target-xml-format` | `zstd` \| `none` | `zstd` | XML stream compression |
| — | `--target-mz-format` | `zstd` \| `none` | `zstd` | m/z stream compression |
| — | `--target-inten-format` | `zstd` \| `none` | `zstd` | Intensity stream compression |
| — | `--zstd-compression-level` | 1–22 | 3 | ZSTD level |
| `-b` | `--blocksize` | size | 100MB | Block size — accepts `KB`/`MB`/`GB` suffixes |
| `-c` | `--checksum` | — | off | Generate MD5 checksum (not yet implemented) |

## Extraction options

| Flag | Argument | Description |
|------|----------|-------------|
| `--extract` | — | Force extraction mode (defaults are auto-detected from other extract flags) |
| `--extract-indices` | range | `0-100` or `[0-100]` |
| `--extract-scans` | range | `1-3,5-6` or `[1-3,5-6]` |
| `--ms-level` | int | 1, 2, n |

## Inspection options

| Flag | Long | Description |
|------|------|-------------|
| `-d` | `--describe` | Print header/footer (CSV by default; JSON with `--json`) |
| — | `--list-algorithms` | List available lossy algorithms |
| — | `--json` | Output JSON for `--describe`, `--list-algorithms`, `--version` |

## Batch options

Compress many mzML into one `.mszx` archive. See the
[MSZX format spec](../format/mszx.md) for the v2 layout.

| Flag | Long | Argument | Description |
|------|------|----------|-------------|
| — | `--batch` | — | Force batch mode (usually inferred — see below) |
| `-r` | `--recursive` | — | Descend into subdirectories for directory inputs |
| `-o` | `--output` | path | Output archive path. Required output form for batch |
| — | `--from-file` | path | Read newline-separated input paths from a manifest (`-` = stdin) |
| — | `--continue-on-error` | — | Skip an unusable input instead of aborting |
| — | `--no-index` | — | Don't write the per-spectrum index (written by default) |
| — | `--list` | — | Print a `.mszx` table of contents and exit |
| — | `--query` | filter | With `--list`, print the indexed spectra matching `filter` as TSV |

### When batch mode is inferred

You rarely need `--batch`. It is inferred when any of these hold:

- `--batch` or `--from-file` is given
- `-o` names a `.mszx` file
- any positional is a directory or contains a glob metacharacter (`*?[`)
- two or more positionals are existing `.mzML` files (e.g. a shell-expanded
  `*.mzML`)
- `-r`/`--recursive` is given

The legacy two-positional form `mscompress input output` is never batch: the
`.mzML` extension test above is what keeps it that way even when the output file
already exists from a previous run.

### Querying the spectrum index

Batch archives carry a [per-spectrum index](../format/mszx.md#spectrum-index)
unless written with `--no-index`. `--list --query` reads only that index — no
member is decompressed — and prints one TSV row per matching spectrum:

```bash
mscompress --list cohort.mszx --query "ms_level=2,charge=2,precursor_mz=340:360"
```

```
entry_name	entry	spectrum_idx	scan	ms_level	rt_sec	precursor_mz	charge	tic	base_peak_mz
test.msz	3	11	12	2	1.232269	342.119659	2	161081.9	132.045135
test.msz	3	34	35	2	3.080272	356.595734	2	116166.4	91.0580139
```

A filter is a comma-separated list of `column=value` terms, all of which must
match:

- `column=v` tests equality; `column=lo:hi` tests an inclusive range, and
  either side may be left open (`rt=600:`, `precursor_mz=:510`).
- Columns: `entry`, `spectrum_idx`, `scan`, `ms_level`, `rt_sec`,
  `precursor_mz`, `charge`, `tic`, `base_peak_mz`. Aliases: `rt` → `rt_sec`,
  `mz` / `precursor` → `precursor_mz`, `level` → `ms_level`.
- Missing values print as `NA` and never match a term.

`--query` is an error without `--list`, and on an archive that has no index
(written with `--no-index` or by an older mscompress) — there is no fallback
scan.

### Error handling

Batch mode is fail-fast by default: any unusable input aborts the run and the
partial archive is removed.

`--continue-on-error` relaxes that for inputs rejected *before* compression
starts — a file that cannot be opened, mapped, or is not mzML is skipped, and
the archive is still written with the remaining entries. A failure *during* an
entry cannot be rescued: its bytes are already in the archive and cannot be
un-appended, so the run still aborts and removes the output.

The output must be a seekable regular file. A pipe, FIFO, or stdout is a hard
error — see [why](../format/mszx.md#why-v2-output-must-be-seekable).

## Existing output files

mscompress will not overwrite an existing output file. Compressing,
decompressing, extracting, or batch-compressing onto a path that already
exists fails with `Output file '...' already exists. Use -f/--force to
overwrite.` and leaves the file untouched. Pass `-f` / `--force` to replace it.
Devices and pipes (`/dev/null`, `/dev/stdout`, a FIFO) are not affected.

Even with `--force`, an output that another mscompress process is still
writing is refused rather than truncated, so two runs targeting the same path
cannot interleave into a corrupt file. The Python and Node.js APIs take the
same choice as `overwrite=True` / `{ overwrite: true }`.

## Generic options

| Flag | Long | Description |
|------|------|-------------|
| `-f` | `--force` | Overwrite output files that already exist |
| `-v` | `--verbose` | Verbose logging |
| `-h` | `--help` | Help and exit |
| `-V` | `--version` | Version and exit |

## Examples

### Lossless compression at max ratio

```bash
mscompress -t 8 --zstd-compression-level 22 in.mzML out.msz
```

### Balanced lossy for ML pipelines

```bash
mscompress --mz-lossy delta32 --int-lossy log in.mzML out.msz
```

### Extract all MS2 spectra to a new mzML

```bash
mscompress --ms-level 2 in.msz ms2.mzML
```

### Pull a scan range

```bash
mscompress --extract-scans 1000-2000 in.msz subset.mzML
```

### Print the on-disk format as JSON

```bash
mscompress --describe --json in.msz | jq
```

### Compress a folder of mzML into one archive

```bash
mscompress --batch runs/ -o cohort.mszx
mscompress runs/ -r -o cohort.mszx          # recurse into subdirectories
mscompress runs/*.mzML -o cohort.mszx       # shell-expanded, batch inferred
```

### Compress an explicit list

```bash
find runs -name '*.mzML' | mscompress --from-file - -o cohort.mszx
```

### Inspect and expand an archive

```bash
mscompress --list cohort.mszx               # table of contents
mscompress --list cohort.mszx --query "rt=600:660,level=2"   # indexed spectra
mscompress cohort.mszx out/                 # expand every member to out/*.mzML
```
