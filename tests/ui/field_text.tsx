import { print } from "ziran";

let frames = 0;

const css =
  "main { width: 580px; margin: 0; padding: 0 }" +
  "input, textarea { display: block; appearance: none; box-sizing: border-box; margin: 0; padding: 5px; border: none; resize: none; font: 15px/20px Liberation Mono; color: #000000; background: #d0e0ff; height: 90px; width: 200px }" +
  ".start { align-content: start } .center { align-content: center } .end { align-content: end }" +
  ".content { field-sizing: content; width: auto; height: 60px }";

export default () => (
  <window title="Field text" w={600} h={840}>
    <div
      onFrame={() => {
        if (++frames === 3) print("ready");
        return frames < 3;
      }}
    />
    <style>{css}</style>
    <main>
      <textarea defaultValue="one"></textarea>
      <textarea className="start" defaultValue="one"></textarea>
      <textarea className="center" defaultValue="one"></textarea>
      <textarea className="end" defaultValue="one"></textarea>
      <textarea className="end" defaultValue="one two three four five six seven"></textarea>
      <textarea className="content" defaultValue="some words"></textarea>
      <textarea className="content" placeholder="a hint"></textarea>
      <input className="content" defaultValue="some words" />
      <input className="content" placeholder="a hint" />
    </main>
  </window>
);
