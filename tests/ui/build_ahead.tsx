import { focus, native, signal } from "ziran";

const calls = native("test.calls") as (name: string) => void;
const page = signal("home");
const open = signal(false);
const animated = signal(false);

const show = () => {
  calls("show");
  page.value = "second";
  return (finished: boolean) => {
    calls(finished ? "back" : "stopped");
    page.value = "home";
  };
};

const mounted = () => {
  calls("mount");
  focus("late");
  return () => calls("unmount");
};

export default (
  <window title="Build ahead" w={400} h={300}>
    <main onFrame={(time) => ({ nextFrame: time + 5, prepare: show })}>
      <button id="dialog-button" onClick={() => (open.value = !open.value)}>
        Dialog
      </button>
      <button id="motion-button" onClick={() => (animated.value = !animated.value)}>
        Motion
      </button>
      {() =>
        page.value === "home" ? (
          <section id="home" key="home">
            <input id="entry" defaultValue="draft" />
            <div id="list" style="height:80px;overflow-y:auto">
              <p style="height:400px">Long</p>
            </div>
            <p style={animated.value ? "opacity:0;transition:opacity 2s" : "opacity:1"}>
              Fading
            </p>
          </section>
        ) : (
          <section id="second" key="second" ref={mounted}>
            <input id="late" defaultValue="second page" />
            <p>
              {() => {
                calls("half");
                return "Second page";
              }}
            </p>
            <p>
              {() => {
                calls("rest");
                return "More";
              }}
            </p>
          </section>
        )
      }
      <dialog open={open.value} id="dialog">
        <p>Dialog</p>
      </dialog>
    </main>
  </window>
);
