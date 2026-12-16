function wheel(event: any): any {
  if (event.deltaY === 10) {
    return { handled: true, changed: false };
  }
  if (event.deltaY === 20) {
    return true;
  }
  if (event.deltaY === 30) {
    return false;
  }
  return { handled: false, changed: false };
}

function frame(time: number): any {
  if (time === 600) {
    return { scrollY: -10 };
  }
  if (time === 700) {
    return false;
  }
  if (time === 800) {
    return true;
  }
  return { scrollY: time };
}

export default (
  <window title="Retained scroll regression" w={400} h={300}>
    <main style="height:280px">
      <div
        id="scroll"
        style="height:100px;overflow-y:auto"
        onWheel={wheel}
        onFrame={frame}
      >
        <div
          id="content"
          style="height:600px"
          onWheel={(event) =>
            event.deltaY === 10 ? false : { handled: false, changed: false }
          }
        >
          <div id="first" style="height:40px">
            First selectable row
          </div>
          <div id="second" style="height:40px">
            Second selectable row
          </div>
        </div>
      </div>
      <div id="ordinary" style="height:100px;overflow-y:auto">
        <div style="height:500px">Independent ordinary scroll consumer</div>
      </div>
    </main>
  </window>
);
