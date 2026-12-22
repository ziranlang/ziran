import { Counter } from "./counter.jsx";

export default (
  <window title="Counters" w={400} h={240} bg="#101010">
    <main padding={16} color="#fff">
      <h1>Counters</h1>
      <Counter start={0} />
      <Counter start={10} />
    </main>
  </window>
);
