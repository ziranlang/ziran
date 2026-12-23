import { print } from "ziran";

let frames = 0;

const css =
  "main { width: 580px; margin: 0; padding: 10px; font: 15px/20px Liberation Mono; color: #000000 }" +
  "p, ul, ol, li { margin: 0 } summary { outline: none }" +
  "textarea { display: block; width: 300px; margin: 0; padding: 5px; border: none; resize: none; font: 15px/20px Liberation Mono; color: #000000; background: #d0e0ff }";

export default () => (
  <window title="Page parts" w={600} h={600}>
    <div
      onFrame={() => {
        if (++frames === 3) print("ready");
        return frames < 3;
      }}
    />
    <style>{css}</style>
    <main>
      <details>
        <summary>First</summary>
        <p>one</p>
        two
        <summary>three</summary>
      </details>
      <details open>
        <summary>Second</summary>
        <p>four</p>
      </details>
      <details>
        <p>five</p>
        <summary>Third</summary>
      </details>
      <textarea></textarea>
      <textarea rows={4}></textarea>
      <textarea rows={0}></textarea>
      <ol>
        <li>first</li>
        <li>second</li>
      </ol>
      <ol start={9}>
        <li>ninth</li>
        <li>tenth</li>
        <li value={100}>hundredth</li>
      </ol>
      <ul>
        <li>disc</li>
        <ul>
          <li>circle</li>
        </ul>
      </ul>
    </main>
  </window>
);
