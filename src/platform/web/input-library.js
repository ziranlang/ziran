// The standard streams in an engine without a file system.
addToLibrary({
  // One byte for each call, as the C library asks for no more.
  fd_read(stream, buffers, count, result) {
    while (count && !HEAPU32[(buffers + 4) >> 2]) {
      buffers += 8;
      count--;
    }
    const byte = stream === 0 && count ? (Module["stdin"]?.() ?? null) : null;
    if (byte !== null) {
      HEAPU8[HEAPU32[buffers >> 2]] = byte;
    }
    HEAPU32[result >> 2] = byte === null ? 0 : 1;
    return 0;
  },
  // Emscripten's own function keeps a line that never ends.
  fd_write__deps: [],
  fd_write(stream, buffers, count, result) {
    let size = 0;
    for (; count; count--, buffers += 8) {
      const length = HEAPU32[(buffers + 4) >> 2];
      Module["zxHostPrint"](stream, HEAPU32[buffers >> 2], length);
      size += length;
    }
    HEAPU32[result >> 2] = size;
    return 0;
  }
});
