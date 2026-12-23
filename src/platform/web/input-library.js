// Reads the program's input in an engine without a file system: one byte for each call,
// as its C library asks for no more.
addToLibrary({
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
  }
});
