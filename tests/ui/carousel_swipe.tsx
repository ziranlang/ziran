/* A real Material carousel, for timing actual swipe releases. */
import { native, signal } from "ziran";
import { Carousel, carouselState } from "ziran/mui/carousel";

const state = carouselState();
const page = signal(0);
const stamp = native("test.stamp") as (page: number) => void;

const slides = ["alpha", "bravo", "charlie", "delta", "echo"];

let builds = 0;
const fixed: any = (
  <section id="tools">
    <img
      id="art"
      alt=""
      onFrame={() => {
        stamp(100 + page.value);
        return false;
      }}
    />
    <span id="label">{() => String(++builds)}</span>
  </section>
);
fixed.nativeMemo = [];
const row: any = (
  <div>
    <div id="recovered" />
  </div>
);
row.nativeMemo = [];

function view(index: number, active: boolean) {
  return (
    <div style="height:100%">
      <span id={`mark-${index}`}>
        {slides[index]} {active ? "shown" : "waiting"}
      </span>
    </div>
  );
}

export default () => (
  <window title="Carousel swipes" w={400} h={300}>
    <main id="shell">
      <Carousel
        id="measure"
        state={state}
        label={() => "Measured slides"}
        previousLabel={() => "Previous slide"}
        nextLabel={() => "Next slide"}
        index={() => page.value}
        count={() => slides.length}
        onChange={(next) => {
          page.value = next;
          stamp(next);
        }}
        render={view}
      />
      {fixed}
      {row}
    </main>
  </window>
);
