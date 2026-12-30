// Scrolls the page and an element by program, for view_scroll.mjs.
import { scrollBy } from "ziran/scroll";
import { __collectHeap } from "../../coverage/conformance/collector.c";

const steps: Record<string, () => boolean> = {
  b: () => scrollBy(60, "box"),
  p: () => scrollBy(60),
  u: () => scrollBy(-1000),
  m: () => scrollBy(60, "missing")
};

export default (
  <window title="Scroll" w={300} h={200} bg="#ffffff">
    <main
      style="margin:0;padding:0"
      autoFocus
      tabIndex={0}
      onKeyDown={(event) => {
        const moved = steps[event.key]?.();
        // Collect between the scroll request and the next painted frame.
        __collectHeap();
        console.log("scrolled " + moved);
      }}
    >
      <div id="box" style="height:80px;overflow-y:auto">
        <div style="height:60px;background:#ff0000" />
        <div style="height:400px;background:#0000ff" />
      </div>
      <div style="height:60px;background:#ffff00" />
      <div style="height:600px;background:#00ff00" />
    </main>
  </window>
);
