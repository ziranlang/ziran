# Changelog

## [Unreleased]

- Center dialog titles and use a plain, themed close control.
- Link declared NDK system libraries for Android host providers.
- Correct Lua multiple assignment, mixed table constructors, native tail-call
  frames, empty table removal and assertion messages; restore runtime loading.
- Reduce Android app downloads through optimized native builds, optional scalar
  storage, a smaller SQLite configuration and separate crash symbols.
- Generate Android launcher icons for each display density with `ziran icons`.
- Support optional native function entry profiles for build-size analysis.
- Center single-line field text vertically and honor `text-align` in native
  fields, and keep native focus rings inside the clip of scrolling containers.
- A tap or click that opens a new screen, dialog or popover no longer presses
  or hovers the element that appears under the pointer.
- Native backgrounds accept `rgba()`, and a translucent `dialog::backdrop` now
  dims the content behind a modal dialog on Linux and Android.
- Retain X11 scroll frames and repaint only the changed edge strips where
  eligible, preserving exact text and rounded borders.
