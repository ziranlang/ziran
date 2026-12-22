// Sleeps until another process changes a document. Run through storage_changes.py.
import { print } from "ziran";
import { documents } from "ziran/storage/documents";

const storage = documents("changes-test");
let seen: number | undefined;
let frames = 0;

function read() {
  const count = storage.changes!();
  if (count === seen) {
    return;
  }
  seen = count;
  const found = storage.read("note");
  print("count " + count + " text " + (found.missing ? "none" : found.text));
}

function frame(time: number) {
  frames++;
  if (storage.ready() && !storage.failed()) {
    read();
  }
  print("frame " + frames);
  return { nextFrame: time + 3600000 };
}

export default (
  <window title="Storage changes" w={320} h={120}>
    <main onFrame={frame}>Storage changes</main>
  </window>
);
