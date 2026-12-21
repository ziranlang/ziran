import { Counter } from "./counter.jsx";

export default (
  <window title="Counters" w={400} h={240}>
    <main padding={16}>
      <h1>Counters</h1>
      <Counter start={0} />
      <Counter start={10} />
    </main>
  </window>
);
