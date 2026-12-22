type Host = { takeDroppedFile(path: string): File | undefined };

/** Reads a dropped file: the first call starts, a later one gives the text. */
export function prepare(host: Host) {
  const texts = new Map<string, string | undefined>();
  return {
    call(path: string) {
      if (!texts.has(path)) {
        texts.set(path, undefined);
        host
          .takeDroppedFile(path)
          ?.text()
          .then((text) => texts.set(path, text));
      }
      return texts.get(path);
    }
  };
}
