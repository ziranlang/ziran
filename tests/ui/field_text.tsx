import { print } from "ziran";

let frames = 0;

const css =
  "main { width: 580px; margin: 0; padding: 0 }" +
  "input, textarea { display: block; appearance: none; box-sizing: border-box; margin: 0; padding: 5px; border: none; resize: none; font: 15px/20px Liberation Mono; color: #000000; background: #d0e0ff; height: 90px; width: 200px }" +
  ".start { align-content: start } .center { align-content: center } .end { align-content: end }" +
  ".content { field-sizing: content; width: auto; height: 60px }" +
  ".columns { width: auto; height: 60px } .hidden { overflow: hidden }" +
  ".wide { font: 20px/24px Liberation Mono } .limited { max-width: 100px }";

export default () => (
  <window title="Field text" w={600} h={1080}>
    <div
      onFrame={() => {
        if (++frames === 3) {
          print("ready");
        }
        return frames < 3;
      }}
    />
    <style>{css}</style>
    <main>
      <textarea cols={4} defaultValue="one"></textarea>
      <textarea className="start" defaultValue="one"></textarea>
      <textarea className="center" defaultValue="one"></textarea>
      <textarea className="end" defaultValue="one"></textarea>
      <textarea
        className="end"
        defaultValue="one two three four five six seven"
      ></textarea>
      <textarea className="content" cols={3} defaultValue="some words"></textarea>
      <textarea className="content" placeholder="a hint"></textarea>
      <input className="content" defaultValue="some words" />
      <input className="content" placeholder="a hint" />
      <textarea className="columns" cols={5}></textarea>
      <textarea className="columns" cols={0}></textarea>
      <textarea className="columns hidden" cols={10}></textarea>
      <textarea className="columns wide" cols={8}></textarea>
      <textarea className="columns limited" cols={40}></textarea>
      <div style="display: flex">
        <textarea className="columns"></textarea>
      </div>
    </main>
  </window>
);
