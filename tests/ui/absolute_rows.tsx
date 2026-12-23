/* Two lists. The labels of the left one belong to its rows, the label of the right one to
 * the box around the list. The timer only has to be due late. */
const rows = Array.from({ length: 40 }, (_, i) => i);
setTimeout(() => {}, 60000);

export default () => (
  <window title="Absolute" width={400} height={300}>
    <div style="display:flex;width:400px;height:300px;margin:0;background:#ffffff">
      <div style="width:200px;height:300px;overflow-y:auto">
        {rows.map((row) => (
          <div
            key={row}
            style="position:relative;height:100px;background:#0000ff"
            onClick={() => console.log("row " + row)}
          >
            <div style="position:absolute;left:0;top:0;width:50px;height:50px;background:#ff0000" />
          </div>
        ))}
      </div>
      <div style="position:relative;width:200px;height:300px">
        <div style="width:200px;height:300px;overflow-y:auto">
          <div style="position:absolute;left:0;top:0;width:50px;height:50px;background:#00ff00" />
          {rows.map((row) => (
            <div key={row} style="height:100px;background:#ffff00" />
          ))}
        </div>
      </div>
    </div>
  </window>
);
