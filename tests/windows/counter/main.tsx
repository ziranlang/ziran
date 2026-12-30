import { signal } from "ziran";

const count = signal(0);

// Absolute geometry keeps the driver's click and pixel assertions exact:
// the button fills client rect (50,60)-(170,96) and the label sits at
// (16,14), whatever fonts resolve on the host.
export default (
  <window
    title={"count: " + count.value}
    w={220}
    h={140}
    bg="#101010"
    maximizable={true}
  >
    <p
      style="position:absolute;left:16px;top:14px;color:#ffffff;font-size:16px"
    >
      count: {count.value}
    </p>
    <button
      onClick={() => (count.value = count.value + 1)}
      style="position:absolute;left:50px;top:60px;width:120px;height:36px;background:#2d6cdf;color:#ffffff"
    >
      +1
    </button>
  </window>
);
