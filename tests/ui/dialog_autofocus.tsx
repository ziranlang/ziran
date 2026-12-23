import { signal } from "ziran";

// What an open <dialog> focuses, and what a page focuses at the start.
// dialog_autofocus.html is the same for the browser's own elements.
const open = signal(-1);

const contents = [
  () => [<button id="a0">1</button>, <button id="b0">2</button>],
  () => [<button id="a1">1</button>, <input id="b1" />],
  () => [
    <button id="a2">1</button>,
    <button id="b2" autoFocus={true}>
      2
    </button>
  ],
  () => [<button disabled={true}>1</button>, <input id="b3" />],
  () => [<p>Text</p>]
];

export default () => (
  <window title="Dialog autofocus" w={400} h={600}>
    {contents.map((_, index) => (
      <button
        id={"show" + index}
        autoFocus={index === 1}
        style="height:40px"
        onClick={() => {
          open.value = index;
        }}
      >
        {"Show " + index}
      </button>
    ))}
    {contents.map((content, index) => (
      <dialog id={"d" + index} open={open.value === index}>
        {content()}
      </dialog>
    ))}
  </window>
);
