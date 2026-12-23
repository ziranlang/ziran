function field(id: string): any {
  return <input id={id} value="typed" aria-label={id} style="height:30px;width:200px" />;
}

let height = 300;

function grow(time: number): any {
  if (time === 1000) {
    height = 900;
    return { scrollY: 700, changed: true };
  }
  if (time === 2000 || time === 3000) {
    return { scrollY: time === 2000 ? 1100 : 5000 };
  }
  return false;
}

function other(time: number): any {
  if (time === 2000 || time === 3000) {
    height += 400;
    return true;
  }
  return false;
}

export default (
  <window title="Scrolling with a focused field" w={400} h={300}>
    <main style="height:280px">
      {field("outside")}
      <div id="box" style="height:150px;overflow-y:auto">
        <div style="height:60px">Above the field</div>
        {field("inside")}
        <button id="press" style="height:30px;width:200px">
          Press
        </button>
        <div id="below" style="height:600px">
          Below the field
        </div>
      </div>
      <div onFrame={other} />
      <div id="grow" style="height:50px;overflow-y:auto" onFrame={grow}>
        <div style={"height:" + String(height) + "px"}>Grows</div>
      </div>
    </main>
  </window>
);
