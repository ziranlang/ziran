import type { ScrollEvent } from "ziran";

let wheels = 0;
let scrolls = 0;
let last = 0;

function turned(): any {
  wheels++;
  return { handled: false, changed: false };
}

function scrolled(event: ScrollEvent): boolean {
  scrolls++;
  last = event.currentTarget.scrollTop;
  return true;
}

export default () => (
  <window title="Wheel" w={400} h={400}>
    <main style="height:380px">
      <div
        id="told"
        onWheel={turned}
        onScroll={scrolled}
        style="height:100px;overflow-y:auto"
      >
        <div style="height:600px">Told</div>
      </div>
      <div id={`wheels ${wheels} scrolls ${scrolls} at ${last}`} />
      <div id="outside" style="height:150px;overflow-y:auto">
        <div id="inside" style="height:100px;overflow-y:auto">
          <div style="height:250px">Inside</div>
        </div>
        <div style="height:500px">Below</div>
      </div>
    </main>
  </window>
);
