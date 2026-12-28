import { bounds } from "ziran";

/* A list, contents upside down and a list inside a list. */
const rows = Array.from({ length: 300 }, (_, i) => i);

function told(event: any): any {
  const other = bounds("mirrored");
  if (!other || other.scrollEdgeActive !== false || typeof other.scrollY !== "number") {
    throw new Error("unrelated box inherited scroll state");
  }
  const target = event.currentTarget;
  const speed = Math.round(event.velocityY * 100);
  console.log(event.phase, target.scrollTop, target.clientHeight, speed);
  return false;
}

// A name that React Native's module uses; HTML has no such event.
const phases = { onScrollPhase: told };
const refill = { onScrollPhase: (event: any) => event.phase === "glide" };

export default () => (
  <window title="Gliding" w={400} h={960}>
    <div id="list" style="height:100px;overflow-y:auto">
      {rows.map((i) => (
        <div id={i ? undefined : "first"} style="height:20px">
          Row {i}
        </div>
      ))}
    </div>
    <div id="mirrored" style="height:100px;overflow-y:auto;transform:scaleY(-1)">
      <div id="mirrored-content" style="height:6000px">
        Upside down
      </div>
    </div>
    <div id="outer" style="height:100px;overflow-y:auto">
      <div id="inner" style="height:80px;overflow-y:auto">
        <div id="keeps" style="height:200px" onPointerDown={() => false}>
          Keeps the finger
        </div>
        <div
          id="yields"
          style="height:200px"
          pointerYields={true}
          onPointerDown={() => false}
          onPointerMove={() => false}
          onPointerCancel={() => false}
        >
          Gives way
        </div>
      </div>
      <div style="height:2000px">Outside</div>
    </div>
    <div
      id="pages"
      scrollRules={{ scrollPaging: true }}
      {...phases}
      style="height:100px;overflow-y:auto"
    >
      <div style="height:1000px">Pages</div>
    </div>
    <div
      id="snaps"
      scrollRules={{ scrollPaging: true, snapInterval: 70 }}
      {...phases}
      style="height:100px;overflow-y:auto"
    >
      <div style="height:7000px">Snaps</div>
    </div>
    <div
      id="locked"
      scrollRules={{ scrollLocked: true }}
      style="height:100px;overflow-y:auto"
    >
      <div style="height:7000px">Locked</div>
    </div>
    <div id="around" style="height:100px;overflow-y:auto">
      <div
        id="yielding"
        scrollRules={{ scrollYields: true }}
        style="height:80px;overflow-y:auto"
      >
        <div style="height:400px">Inside</div>
      </div>
      <div style="height:500px">Around</div>
    </div>
    <div id="windowed" {...refill} style="height:100px;overflow-y:auto">
      <div data-ziran-virtual-gap={true} style="height:300px" />
      <div style="height:400px">Mounted rows</div>
      <div data-ziran-virtual-gap={true} style="height:800px" />
      <div style="height:40px">Retained focus</div>
    </div>
    <div id="wrapper" pointerYields={true} onPointerDown={() => false}>
      <div id="wrapped" style="height:60px;overflow-y:auto">
        <div style="height:200px">Unclaimed row</div>
      </div>
      <div style="height:30px">Outside the list</div>
    </div>
    <div id="settings" style="height:60px;overflow-y:auto">
      <input
        id="range"
        type="range"
        min="0"
        max="100"
        defaultValue="20"
        style="display:block;width:200px;height:40px"
      />
      <div style="height:200px">More settings</div>
    </div>
  </window>
);
