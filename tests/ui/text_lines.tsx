/* The styles of a line under or through a text, one in each row of 40 pixels. */
const row =
  "position: absolute; left: 0; width: 200px; height: 40px; white-space: nowrap;";
const lines = [
  "underline red",
  "underline double red",
  "underline dotted red",
  "red dashed line-through",
  "wavy underline red"
];
export default (
  <window title="lines" w={200} h={280}>
    <main style="font: 20px sans-serif; color: black; background: white">
      {lines.map((line, i) => (
        <div key={line} style={`${row} top: ${40 * i}px; text-decoration: ${line}`}>
          mmmmmm
        </div>
      ))}
      <div style={`${row} top: 200px; text-decoration: underline red`}>
        <b style="text-decoration-style: wavy">mm</b>
        <span style="text-decoration: underline dotted blue">mm</span>
      </div>
      <div style={`${row} top: 240px; text-decoration-style: dotted`}>mmmmmm</div>
    </main>
  </window>
);
