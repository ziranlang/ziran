export default () => (
  <window title="Bars" w={400} h={400}>
    <main style="height:380px;scrollbar-color:red blue">
      <div
        id="plain"
        style="height:100px;width:200px;overflow-y:auto;scrollbar-color:auto"
      >
        <div id="plain child" style="height:500px">
          Plain
        </div>
      </div>
      <div
        id="thin"
        style="height:100px;width:200px;overflow-y:auto;scrollbar-width:thin"
      >
        <div style="height:500px">Thin</div>
      </div>
      <div id="none" style="height:60px;overflow-y:auto;scrollbar-width:none">
        <div style="height:500px">None</div>
      </div>
      <div style="display:flex;height:60px">
        <div id="hidden" style="flex:1 1 0;overflow:hidden">
          <div style="height:500px">Hidden</div>
        </div>
        <div id="sticky" style="width:150px;overflow-y:auto;background:#ffff00">
          <div style="position:sticky;top:0;background:#00ff00">Head</div>
          <div style="height:300px;background:#00ffff">Sticky</div>
        </div>
      </div>
      <div id="holds fixed" style="width:200px;height:20px;overflow:auto">
        <div style="position:fixed;left:0;top:0;width:1px;height:1px">
          Overflowing fixed text
        </div>
        <div style="position:fixed;left:250px;top:0;width:100px;height:30px">Fixed</div>
      </div>
      <div id="row" style="display:flex;width:200px;overflow-x:auto">
        <div style="flex:0 0 auto;width:500px;height:20px;font-size:10px">Row</div>
      </div>
    </main>
  </window>
);
