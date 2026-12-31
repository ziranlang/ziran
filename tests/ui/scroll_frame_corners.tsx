function frame(time: number): any {
  return { scrollY: time };
}

export default (
  <window title="A round scroll box pans within its corners" w={400} h={400}>
    <main style="height:380px">
      <div
        id="scroll"
        style="width:300px;height:300px;overflow-y:auto;border-radius:24px;background:#eeeeff"
        onFrame={frame}
      >
        <div id="above" style="height:160px;background:#ccccdd">
          Above
        </div>
        <div
          id="card"
          style="height:120px;margin-left:20px;margin-right:20px;border-radius:16px;overflow:hidden"
        >
          <div id="top" style="height:60px;background:#ffcccc">
            Top row
          </div>
          <div id="bottom" style="height:60px">
            Bottom row
          </div>
        </div>
        <div id="below" style="height:600px;background:#ccddcc">
          Below
        </div>
      </div>
    </main>
  </window>
);
