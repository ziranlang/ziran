function frame(time: number): any {
  return { scrollY: time };
}

export default (
  <window title="Sticky headers in a retained scroll" w={400} h={400}>
    <main style="height:380px">
      <div id="scroll" style="width:300px;height:100px;overflow-y:auto" onFrame={frame}>
        <div id="a" style="position:sticky;top:0px;height:20px;background:#ccccdd">
          A head
        </div>
        <div id="a1" style="height:30px">
          A one
        </div>
        <div style="height:30px">A two</div>
        <div style="height:30px">A three</div>
        <div style="height:30px">A four</div>
        <div id="b" style="position:sticky;top:0px;height:20px;background:#ddcccc">
          B head
        </div>
        <div id="b1" style="height:30px">
          B one
        </div>
        <div style="height:30px">B two</div>
        <div style="height:30px">B three</div>
        <div style="height:30px">B four</div>
      </div>
    </main>
  </window>
);
