import { native, signal } from "ziran";

const root = native("test.root") as () => number;
let measured = 0;
const delay = native("test.delay") as (index: number) => number;
const tick = signal(0);
const measuredWidth = native("test.width") as () => number;
const probe = native("test.probe") as () => number;
const transition = native("test.transitions") as () => number;
let draft = "draft";

export default () => {
  return (
    <window
      title={() => {
        measured = root();
        return "Frame refresh";
      }}
      w={400}
      h={300}
    >
      <main
        onFrame={(time) => {
          const wait = delay(0);
          return wait < 0 ? time >= 100 : { nextFrame: time + wait };
        }}
      >
        <section id="stable" style="width:180px">
          <div id="resized" style={() => `width:${measured / 2}px;height:1px`} />
          <p id="transition">{() => transition()}</p>
        </section>
        <textarea
          id="entry"
          value={() => draft}
          onInput={(value) => {
            draft = value;
            return { nativeTextOnly: true };
          }}
        />
        <div
          id="player"
          onFrame={(time) => {
            tick.value = time;
            const wait = delay(1);
            if (wait >= 0) {
              return { nextFrame: time + wait };
            }
            return { bindings: true };
          }}
        >
          <p id="clock">{() => "Time " + tick.value}</p>
        </div>
        <div style="display:flex;width:180px">
          <div id="fixed-cell" style="width:90px">
            <div>Fixed minimum probe</div>
          </div>
          <div style="width:50%" />
        </div>
        <div style="display:flex;width:140px">
          <div id="shrink-cell" style="width:90px">
            <div>S</div>
          </div>
          <div style="width:90px" />
        </div>
        <div when={probe() > 0}>
          <div
            id="width-probe"
            data-ziran-measure="width"
            data-ziran-estimate={120}
            width={probe()}
            height={1}
          />
          <div id="width-result" width={measuredWidth()} height={1} />
        </div>
      </main>
    </window>
  );
};
