// Reports what only the browser knows: media preferences, the size of the
// window and dropped files with their contents.
import { bounds, droppedFiles, service } from "ziran";
import "./main.css";

const read = service("dropped");
const names: string[] = [];
const paths: string[] = [];
let reported = "";

function report() {
  const wide = ["dark", "still", "mouse", "sharp", "narrow"].filter(
    (id) => bounds(id)?.width === 20
  );
  for (const path of droppedFiles()) {
    paths.push(path);
    names.push(path.slice(path.lastIndexOf("/") + 1));
  }
  const files = paths.map((path, i) => names[i] + ": " + (read(path) ?? "…"));
  const text = JSON.stringify([wide, files]);
  if (text !== reported) {
    reported = text;
    console.log("report " + text);
  }
  return true;
}

export default (
  <window title="browser" w={393} h={745}>
    <main onFrame={report}>
      <div id="dark" className="box" />
      <div id="still" className="box" />
      <div id="mouse" className="box" />
      <div id="sharp" className="box" />
      <div id="narrow" className="box" />
    </main>
  </window>
);
