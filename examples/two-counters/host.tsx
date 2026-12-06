import Counter from "ziranlang/counter.tao";

export default (
  <window title="Two independent counters, one shared library" w={400} h={240}>
    <main padding={16}>
      <h1>Shared modules</h1>
      <Counter id="left" />
      <Counter id="right" />
    </main>
  </window>
);
