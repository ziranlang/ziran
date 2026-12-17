const fields = Array.from({ length: 16 }, (_, index) => "Setting " + (index + 1));

export default (
  <window title="Dialog scroll regression" w={400} h={600}>
    <main style="height:600px">
      <dialog
        id="print"
        open={true}
        aria-label="Print settings"
        aria-modal={true}
        style="width:360px;max-height:568px;display:flex;flex-direction:column;padding:20px"
      >
        <h2 id="title" style="flex-shrink:0;margin:0 0 16px">
          Print settings
        </h2>
        <div id="body" style="min-height:0;flex-shrink:1;overflow:auto">
          {fields.map((name, index) => (
            <div style="flex-shrink:0;padding:8px 0">
              <div id={"label" + index}>{name}</div>
              <input id={"field" + index} value={name + " value"} style="height:40px" />
              <button id={"chip" + index} style="height:32px">
                {name + " option"}
              </button>
            </div>
          ))}
        </div>
        <div id="actions" style="flex-shrink:0;display:flex;gap:8px;margin-top:16px">
          <button style="flex-grow:1">Close</button>
          <button style="flex-grow:1">Print selected</button>
        </div>
      </dialog>
    </main>
  </window>
);
