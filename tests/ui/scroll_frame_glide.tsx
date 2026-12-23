/* A list, contents upside down and a list inside a list. */
const rows = Array.from({ length: 300 }, (_, i) => i);

export default () => (
  <window title="Gliding" w={400} h={400}>
    <div id="list" style="height:100px;overflow-y:auto">
      {rows.map((i) => (
        <div id={i ? undefined : "first"} style="height:20px">
          Row {i}
        </div>
      ))}
    </div>
    <div id="mirrored" style="height:100px;overflow-y:auto;transform:scaleY(-1)">
      <div style="height:6000px">Upside down</div>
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
        >
          Gives way
        </div>
      </div>
      <div style="height:2000px">Outside</div>
    </div>
  </window>
);
