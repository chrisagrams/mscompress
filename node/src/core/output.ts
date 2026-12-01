import fs from "node:fs";

/**
 * Error thrown when an output file already exists and `overwrite` was not
 * requested. Shaped like Node's own fs errors (`code: "EEXIST"`, `path`).
 */
export function outputExistsError(filePath: string): NodeJS.ErrnoException {
  const err: NodeJS.ErrnoException = new Error(
    `Output file already exists: ${filePath} (pass overwrite: true to replace it)`
  );
  err.code = "EEXIST";
  err.path = filePath;
  return err;
}

/**
 * Fail fast, before doing any work, if `filePath` is an existing regular file
 * and `overwrite` is not set. The native open re-checks atomically (O_EXCL).
 */
export function assertOutputAbsent(filePath: string, overwrite?: boolean): void {
  if (overwrite) return;
  let isFile = false;
  try {
    isFile = fs.statSync(filePath).isFile();
  } catch {
    return; // does not exist (or is unreadable): let the real open decide
  }
  if (isFile) throw outputExistsError(filePath);
}
