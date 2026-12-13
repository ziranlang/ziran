// Files workspace coverage: private write/read cycles, offsets and sizes,
// removal and the documented invalid-name and missing-file errors.

import { workspace } from "../../../../modules/files/workspace";
import { check } from "./harness.ts";

export function run(): void {
  const store = workspace("platform-files");
  check(
    "files-root-available",
    store.root().length > 0,
    "workspace exposes a private root directory"
  );

  const writer = store.create("probe.bin", 65536);
  writer.write([1, 2, 3, 4]);
  writer.write([5, 6, 7]);
  writer.finish();

  const reader = store.open("probe.bin", 65536);
  check(
    "files-size-and-read",
    reader.size() === 7,
    "created file reports its full size"
  );
  const whole = reader.read(0, 64);
  const tail = reader.read(4, 3);
  const past = reader.read(7, 8);
  check(
    "files-offset-reads",
    whole.length === 7 &&
      whole[0] === 1 &&
      whole[6] === 7 &&
      tail.length === 3 &&
      tail[0] === 5 &&
      past.length === 0,
    "reads honor offsets and return an empty tail past the end"
  );
  reader.close();

  let closedError = "";

  try {
    reader.read(0, 8);
  } catch (error) {
    closedError = String(error);
  }

  check(
    "files-closed-reader-error",
    closedError.includes("closed"),
    "closed readers reject further reads"
  );

  let missingError = false;

  try {
    store.open("absent.bin", 65536);
  } catch (error) {
    missingError = true;
  }

  check(
    "files-missing-file-error",
    missingError,
    "opening a missing file raises an error"
  );

  let nameError = "";

  try {
    store.create("../escape.bin", 65536);
  } catch (error) {
    nameError = String(error);
  }

  check(
    "files-invalid-name-error",
    nameError.length > 0,
    "path separators are rejected in workspace names"
  );

  store.remove("probe.bin");
  let removedError = "";

  try {
    store.open("probe.bin", 65536);
  } catch (error) {
    removedError = String(error);
  }

  check(
    "files-remove-works",
    removedError.length > 0,
    "removed files are no longer readable"
  );
}
