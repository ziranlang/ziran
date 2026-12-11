# HTML controls

From the canonical Ziran checkout:

```sh
./ziran run examples/html-controls/main.tsx
./ziran build examples/html-controls/main.tsx --target native -o build/html-controls
./ziran build examples/html-controls/main.tsx --target web -o "$HOME/.local/share/ziran/previews/html-controls"
```

The preview exercises determinate and indeterminate progress, a bounded meter,
the first-legend exception in a disabled fieldset, and an external submit button
associated with a form by ID. An external text input also targets the form;
Enter activates its default submitter. Advance changes the progress value. The legend
button increments its counter; the disabled control leaves its counter at zero.
Submit associated form increments the submission counter.

The web build writes `html-controls.html` and its runtime assets together in
`~/.local/share/ziran/previews/`. Serve that directory with a local HTTP server
and open `html-controls.html`.

This uses Ziran's TSX element construction. It does not demonstrate parsing a
`text/html` document or establish full HTML Living Standard conformance. The
native conformance suite measures individual assertions separately from the
host browser preview.
