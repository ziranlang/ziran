function frame(time: number): any {
  return { scrollY: time };
}

export default (
  <window title="Round clips in a retained scroll" w={400} h={400}>
    <main style="height:380px">
      <div id="frame" style="width:300px;border-radius:24px;overflow:hidden">
        <div id="scroll" style="height:300px;overflow-y:auto" onFrame={frame}>
          <div style="display:grid">
            <div style="height:160px">Above</div>
            <div
              id="card"
              style="height:120px;margin-left:20px;margin-right:20px;border-radius:16px;overflow:hidden"
            >
              <div id="top" style="height:60px">
                Top row
              </div>
              <div id="bottom" style="height:60px">
                Bottom row
              </div>
            </div>
          </div>
          <div id="below" style="height:600px">
            Below
          </div>
        </div>
      </div>
    </main>
  </window>
);
