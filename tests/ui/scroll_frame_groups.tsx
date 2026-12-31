function frame(time: number): any {
  return { scrollY: time };
}

export default (
  <window title="Groups and fixed children in a retained scroll" w={400} h={400}>
    <main style="height:380px">
      <div id="scroll" style="height:300px;overflow-y:auto" onFrame={frame}>
        <div id="above" style="height:160px">
          Above
        </div>
        <label id="row" style="display:block;height:40px">
          <input id="check" type="checkbox" checked /> Checked
        </label>
        <div id="below" style="height:600px">
          Below
        </div>
        <div
          id="chip"
          style="position:fixed;left:300px;top:250px;width:80px;height:30px;background:#ffcc00"
        >
          Chip
        </div>
      </div>
    </main>
  </window>
);
