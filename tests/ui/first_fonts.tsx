import { signal } from "ziran";
import "./first_fonts.css";

/* The same text on the left from the first picture on, and on the right after a click. */
const second = signal(false);
const looks = ["plain", "other", "late"];
const look = signal(0);

function Half({ left }: { left: number }) {
  return (
    <section className="half" style={`left:${left}px`}>
      <h1>Harbour lights</h1>
      <p>
        Boats come home in the evening, and <b>nobody</b> on the pier knows how many
        were out there all day.
      </p>
      <p>
        <code>let boats = tide(14, "west");</code>
      </p>
      <p>
        <span className="chip">Fog</span>
        <span className="chip">Wind 14 knots</span>
        <span className="chip">Low tide</span>
      </p>
      <button>Tell the harbour master</button>
    </section>
  );
}

export default () => (
  <window title="First fonts" w={640} h={360}>
    <main className={looks[look.value]}>
      <Half left={0} />
      {second.value && <Half left={320} />}
      <div
        id="second"
        className="step"
        style="left:0"
        onClick={() => {
          second.value = !second.value;
        }}
      />
      <div
        id="look"
        className="step"
        style="left:40px"
        onClick={() => {
          look.value = (look.value + 1) % looks.length;
        }}
      />
    </main>
  </window>
);
