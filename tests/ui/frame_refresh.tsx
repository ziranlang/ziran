import { native, signal } from "ziran";

const root = native("test.root") as () => void;
const delay = native("test.delay") as (index: number) => number;
const tick = signal(0);
const transition = native("test.transitions") as () => number;
let draft = "draft";

export default () => {
  return (
    <window
      title={() => {
        root();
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
        <section>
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
      </main>
    </window>
  );
};
