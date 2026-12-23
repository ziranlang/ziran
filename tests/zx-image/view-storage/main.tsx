// Saves in a window: storage answers one question as text and another as values.
import { documents, type DocumentWrite } from "ziran/storage/documents";

const files = documents("view-storage");
const name = "note.json";
let write: DocumentWrite | undefined;
let told = false;

// The host asks in every frame while the element is there, also after `false`.
function report() {
  if (told) {
    return false;
  }
  if (!files.ready()) {
    return true;
  }
  if (write === undefined) {
    console.log("missing " + files.read(name).missing);
    write = files.write(name, '{"text":"grün"}');
  }
  if (write === undefined || write.failed()) {
    throw new Error("the note was refused");
  }
  if (!write.done()) {
    return true;
  }
  const { ok, missing } = files.readBytes("picture.webp");
  console.log("saved " + files.read(name).text + " " + ok + " " + missing);
  told = true;
  return false;
}

export default (
  <window title="storage" w={200} h={100}>
    <main onFrame={report}>
      <p>Storage</p>
    </main>
  </window>
);
