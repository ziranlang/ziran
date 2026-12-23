import { native } from "ziran";

// An open window measures a line of text. Prints the result once.
const textSize = (text: string, size: number, weight: number) =>
  (
    native("window.textSize") as (
      text: string,
      size: number,
      weight: number
    ) => [number, number]
  )(text, size, weight);

let done = false;

function measure(): boolean {
  if (done) {
    return false;
  }
  done = true;
  const small = textSize("Hello", 12, 400),
    large = textSize("Hello", 24, 400),
    long = textSize("Hello, hello", 12, 400);
  const right =
    small[0] > 20 &&
    small[0] < 45 &&
    Math.abs(large[0] - 2 * small[0]) < 3 &&
    long[0] > small[0] &&
    small[1] >= 12 &&
    large[1] > small[1];
  console.log(right ? "textSize PASS" : `textSize FAIL: ${small} ${large} ${long}`);
  return false;
}

export default () => (
  <window title="Text size" w={200} h={100}>
    <div onFrame={measure}>text</div>
  </window>
);
