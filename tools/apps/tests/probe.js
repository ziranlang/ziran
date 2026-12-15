// The web compiler bundles the store into each consumer. Load a separate
// instance on the same origin so the test can call its public API directly.
import { installReader } from "../../../src/zx/reader.ts";
import reader from "../../../build/zx-reader.wasm";

export * from "../service/apps/web.ts";

installReader(reader);
