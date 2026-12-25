import { signal, native } from "ziran";
import { Carousel, carouselState } from "ziran/mui/carousel";

const page = signal(0);
const state = carouselState();
const stamp = native("test.stamp") as (value: number) => void;

function controls() {
  const current = page.value;
  return (
    <div>
      <input id="entry" disabled={current === 1} />
      <button id="action" onClick={() => stamp(current)}>
        Choose
      </button>
    </div>
  );
}

export default () => {
  return (
    <window w={400} h={300}>
      <main>
        <Carousel
          id="pages"
          state={state}
          label={() => "Pages"}
          previousLabel={() => "Previous"}
          nextLabel={() => "Next"}
          count={() => 4}
          index={() => page.value}
          onChange={(index) => {
            page.value = index;
          }}
          render={(index, active) => (
            <section className="slide">
              <p className="caption">Page {index}</p>
              {index === 0 ? <p>Extra</p> : null}
              {active ? <p id="active">Selected {index}</p> : null}
            </section>
          )}
        />
        <div style={() => (page.value ? "color:#abcdef" : "color:#123456")}>
          <p id="tone">Tone</p>
        </div>
        {controls()}
        <input id="direct" disabled={() => page.value === 1} />
        <footer id="steady">Fixed</footer>
      </main>
    </window>
  );
};
