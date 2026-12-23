/** An engine that is cut to its program names the functions that it lacks, so a trace
 *  tells that one was called all the same. */
export function explained(error: unknown): Error {
  const lacking =
    error instanceof WebAssembly.RuntimeError &&
    /\bwithout (\w+)/.exec(error.stack ?? "");
  if (lacking) {
    return Error(`this engine was made without function ${lacking[1]}`, {
      cause: error
    });
  }
  return error instanceof Error ? error : Error(String(error));
}
