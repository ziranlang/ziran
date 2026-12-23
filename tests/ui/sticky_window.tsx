import { bounds, print } from "ziran";

// tests/ui/sticky_window.py turns the wheel and compares these positions with the pixels.
let shown = "";

function frame(): boolean {
  const heading = bounds("heading");
  const last = bounds("last");
  if (!heading || !last) {
    return true;
  }
  const line = "heading " + heading.y + " last " + last.y;
  if (line !== shown) {
    print(line);
  }
  shown = line;
  return true;
}

export default (
  <window title="Sticky window" w={360} h={300} bg="#ffffff">
    <main onFrame={frame}>
      <div
        id="heading"
        style="position:sticky;top:0;z-index:2;height:40px;background:#ff0000"
      >
        <button style="width:60px;height:30px;border:none;background:#0000ff" />
      </div>
      {[1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12].map((row) => (
        <div key={row} style="height:60px;background:#00ff00" />
      ))}
      <div id="last" style="height:60px;display:flex;flex-direction:row">
        <label htmlFor="choice" style="width:100px;height:60px" />
        <button
          id="choice"
          style="width:100px;height:60px;border:none;border-radius:0;background:#ffff00"
        />
      </div>
    </main>
  </window>
);
