// button-face.py checks that Android paints every button's face exactly once.
import { signal } from "ziran";

const count = signal(0);
const base =
  "position:absolute;left:20px;width:200px;height:44px;border:0;font-size:16px;";

export default (
  <window title="Button face" w={360} h={640} background="#ffffff">
    <div
      style="width:360px;height:640px;background:#ffffff"
      onFrame={() => {
        count.value++;
        return true;
      }}
    >
      <button style={base + "top:60px;background:rgba(0,0,0,0.5);color:#ffffff"}>
        Half
      </button>
      <button
        style={base + "top:120px;background:#3584e4;color:#ffffff;border-radius:22px"}
      >
        Round
      </button>
      <button
        style={
          base +
          "top:180px;background:transparent;color:#204a87;border:2px solid #204a87"
        }
      >
        Outlined
      </button>
      <button
        style={
          base +
          "top:240px;background:linear-gradient(90deg,#204a87,#f5c211);color:#000000"
        }
      >
        Gradient
      </button>
      <button
        style={
          base +
          "top:300px;background:#dddddd;color:#000000;font-weight:700;letter-spacing:2px"
        }
      >
        Bold é 🙂
      </button>
      <button
        style={
          base + "top:360px;background:#dddddd;color:#000000;transform:rotate(8deg)"
        }
      >
        Turned
      </button>
      <button style={base + "top:430px;background:transparent;color:#a51d2d"}>
        Text only
      </button>
      <div style="position:absolute;top:490px;left:20px;font-size:14px;color:#000000">
        {() => String(count.value % 10)}
      </div>
    </div>
  </window>
);
