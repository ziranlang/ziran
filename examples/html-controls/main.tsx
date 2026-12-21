import { signal } from "ziran";
import "./showcase.css";

const completed = signal(7);
const legendClicks = signal(0);
const disabledClicks = signal(0);
const submissions = signal(0);
const formText = signal("");

export function Screen() {
  return (
    <main className="html-controls">
      <h1>HTML controls</h1>
      <p>Native controls built from the same source on desktop and web.</p>
      <section>
        <h2>Progress and measurements</h2>
        <label htmlFor="task-progress">Completed work</label>
        <progress id="task-progress" value={completed.value} max={10} />
        <p id="progress-value">{completed.value} of 10</p>
        <button
          id="advance"
          type="button"
          onClick={() => {
            completed.value = completed.value < 10 ? completed.value + 1 : 0;
          }}
        >
          Advance
        </button>
        <label htmlFor="pending-progress">Pending work</label>
        <progress id="pending-progress" />
        <label htmlFor="capacity">Capacity</label>
        <meter
          id="capacity"
          min={0}
          max={100}
          low={25}
          high={75}
          optimum={90}
          value={60}
        />
        <p>60 of 100; optimum 90</p>
      </section>
      <section>
        <h2>Disabled fieldset</h2>
        <fieldset disabled>
          <legend>
            <button
              id="legend-control"
              type="button"
              onClick={() => {
                legendClicks.value = legendClicks.value + 1;
              }}
            >
              Enabled first legend
            </button>
          </legend>
          <button
            id="disabled-control"
            type="button"
            onClick={() => {
              disabledClicks.value = disabledClicks.value + 1;
            }}
          >
            Disabled control
          </button>
        </fieldset>
        <p id="fieldset-result">
          Legend activations: {legendClicks.value}; disabled activations:{" "}
          {disabledClicks.value}
        </p>
      </section>
      <section>
        <h2>Associated form control</h2>
        <form
          id="demo-form"
          onSubmit={() => {
            submissions.value = submissions.value + 1;
            return true;
          }}
        >
          <p>The controls below belong to this form by ID.</p>
        </form>
        <label htmlFor="external-input">Press Enter to submit</label>
        <input
          id="external-input"
          type="text"
          form="demo-form"
          value={formText.value}
          onInput={(value: string) => {
            formText.value = value;
          }}
        />
        <button id="external-submit" type="submit" form="demo-form">
          Submit associated form
        </button>
        <p id="submission-result">Submissions: {submissions.value}</p>
      </section>
    </main>
  );
}

export default (
  <window title="HTML controls" w={820} h={1000} bg="#f2f5f7">
    <Screen />
  </window>
);
