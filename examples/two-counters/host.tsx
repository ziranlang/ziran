import { Counter } from "../../modules/counter/counter";

export default (
  <window title="Two independent counters, one shared library" w={400} h={240}>
    <main padding={16}>
      <h1>Shared modules</h1>
      <Counter id="left" label="Left" />
      <Counter id="right" label="Right" />
    </main>
  </window>
);
