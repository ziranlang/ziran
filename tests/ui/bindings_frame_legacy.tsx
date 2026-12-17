import { native } from "ziran";
import image from "./bindings_frame_image.png";

const collect = native("test.collect") as (value: any) => any;

function spans(time: number): any[] {
  return [
    { tag: "span", props: { style: "color:#123456" }, children: ["Frame " + time] },
    { tag: "span", props: { style: "color:#654321" }, children: [" exact"] }
  ];
}

let runs = spans(0);

function row(): any {
  return {
    tag: "div",
    props: { id: "row", style: "white-space:pre" },
    children: runs,
    nativeMemo: runs
  };
}

function frame(time: number): any {
  if (time === 900) {
    return false;
  }
  if (time === 901) {
    return true;
  }
  const previous = runs;
  runs = collect(spans(time));
  return { textRow: 0, previousRuns: previous, runs };
}

export default (
  <window w={100} h={100}>
    <main id="text" onFrame={frame}>
      {row()}
    </main>
    <div>
      <img
        id="image"
        src={image}
        style="width:8px;height:8px"
        onFrame={(time: number) =>
          time >= 900 ? false : { offsetX: time / 8, offsetY: time / 16 }
        }
      />
    </div>
  </window>
);
