import { native, print } from "ziran";

const handOver = native("window.handOver") as (save: () => unknown) => boolean;
const handedOver = native("window.handedOver") as () => { count: number } | undefined;
const refuses = VARIANT_REFUSES;
const old = handedOver();
let count = old ? old.count : 0;
print("start " + count);
if (VARIANT_SAVES) {
  handOver(() => ({ count: count + 1 }));
}

export default (
  <window
    title="One window"
    w={320}
    h={240}
    severalWindows={VARIANT_SEVERAL}
    onCloseRequest={() => {
      print("asked");
      return !refuses;
    }}
  >
    <p>VARIANT_BUILD</p>
  </window>
);
