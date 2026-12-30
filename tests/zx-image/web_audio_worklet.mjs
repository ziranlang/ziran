// Audio processors: options, parameters, inputs and outputs in a graph, and errors.
const source = `
class Tone extends AudioWorkletProcessor {
  static get parameterDescriptors() { return [{ name: "level", defaultValue: 0.25, minValue: 0, maxValue: 2 }, { name: "slow", automationRate: "k-rate" }]; }
  constructor(options) { super(); this.scale = options.processorOptions?.scale ?? 1; this.calls = 0;
    this.port.postMessage(JSON.stringify(options)); this.port.onmessage = (e) => { this.scale = e.data; }; }
  process(inputs, outputs, parameters) {
    if (!this.calls++) this.port.postMessage([inputs.length, inputs.map((i) => i.length).join(), outputs.map((o) => o.length).join(), parameters.level.length, parameters.slow.length].join("|"));
    outputs.forEach((o, n) => o.forEach((c, k) => { for (let i = 0; i < c.length; i++) c[i] = (parameters.level[i] ?? parameters.level[0]) * this.scale * (k + 1) * (n + 1) + (inputs[0]?.[k]?.[i] ?? 0); }));
    return true;
  }
}
registerProcessor("tone", Tone);
class Bad extends AudioWorkletProcessor { constructor() { super(); throw new Error("no"); } process() { return true; } }
registerProcessor("bad", Bad);
class Late extends AudioWorkletProcessor { process(i, o) { if (currentFrame >= 128) throw new Error("later"); o[0][0].fill(1); return true; } }
registerProcessor("late", Late);
class Once extends AudioWorkletProcessor { process(i, o) { o[0][0].fill(0.5); return false; } }
registerProcessor("once", Once);
for (const f of [() => registerProcessor("tone", Tone), () => registerProcessor("", Tone), () => registerProcessor("x", 5), () => new AudioWorkletProcessor()]) { try { f(); } catch (e) { globalThis.log = (globalThis.log ?? "") + e.name + ";"; } }
registerProcessor("log", class extends AudioWorkletProcessor { constructor() { super(); this.port.postMessage(log); } process() { return false; } });
`;
const url = URL.createObjectURL(new Blob([source], { type: "text/javascript" }));
const at = (b, ch, ...is) => is.map((i) => +b.getChannelData(ch)[i].toFixed(4)).join();
const make = async (n = 1, frames = 384) => {
  const c = new OfflineAudioContext(n, frames, 48000);
  await c.audioWorklet.addModule(url);
  return c;
};
{
  const c = await make(2);
  const node = new AudioWorkletNode(c, "tone", {
    numberOfInputs: 0,
    outputChannelCount: [2],
    processorOptions: { scale: 2 },
    parameterData: { level: 0.5 }
  });
  const seen = [];
  node.port.onmessage = (e) => seen.push(e.data);
  console.log(
    node.numberOfInputs,
    node.numberOfOutputs,
    node.channelCount,
    node.channelCountMode,
    node.context === c,
    node instanceof AudioNode,
    Object.prototype.toString.call(node),
    node.onprocessorerror
  );
  const p = node.parameters,
    l = p.get("level");
  console.log(
    p.size,
    [...p.keys()].join(),
    p.has("x"),
    p.get("x"),
    l.value,
    l.defaultValue,
    l.minValue,
    l.maxValue,
    l.automationRate,
    p.get("slow").automationRate,
    l === p.get("level"),
    l instanceof AudioParam,
    p === node.parameters,
    p[Symbol.iterator] === p.entries,
    Object.prototype.toString.call(p)
  );
  p.forEach(
    function (v, k, m) {
      console.log(k, v.value, m === p, this.a);
    },
    { a: 1 }
  );
  l.setValueAtTime(1, 128 / 48000);
  node.connect(c.destination);
  const b = await c.startRendering();
  await new Promise((r) => setTimeout(r, 30));
  console.log(at(b, 0, 0, 127, 128, 383), at(b, 1, 0, 383));
  console.log(seen.join("\n"));
}
{
  const c = await make(1);
  const o = new ConstantSourceNode(c, { offset: 0.5 });
  const node = new AudioWorkletNode(c, "tone");
  const g = new GainNode(c, { gain: 0.5 });
  o.connect(node).connect(g).connect(c.destination);
  o.connect(c.destination);
  o.start();
  const b = await c.startRendering();
  console.log("chain", at(b, 0, 0, 200, 383));
}
{
  const c = await make(2);
  const o = new OscillatorNode(c, { frequency: 1000 });
  const node = new AudioWorkletNode(c, "tone", { parameterData: { level: 0 } });
  o.connect(node).connect(c.destination);
  o.connect(c.destination, 0, 0);
  o.start();
  const b = await c.startRendering();
  console.log("osc", at(b, 0, 1, 12, 140, 300), at(b, 1, 1, 12, 140, 300));
}
{
  const c = await make(1);
  const m = new ConstantSourceNode(c, { offset: 0.25 });
  const node = new AudioWorkletNode(c, "tone", {
    numberOfInputs: 0,
    numberOfOutputs: 2
  });
  m.connect(node.parameters.get("level"));
  m.start();
  node.connect(c.destination, 1);
  const b = await c.startRendering();
  console.log("two", at(b, 0, 0, 383));
}
for (const name of ["bad", "late", "once"]) {
  const c = await make(1);
  const node = new AudioWorkletNode(c, name, { numberOfInputs: 0 });
  node.connect(c.destination);
  const e = [];
  node.onprocessorerror = (x) =>
    e.push(x.type, x.constructor.name, x.isTrusted, x.target === node, x.message);
  const b = await c.startRendering();
  await new Promise((r) => setTimeout(r, 30));
  console.log(name, at(b, 0, 0, 127, 128, 383), e.join("|"));
}
{
  const c = await make();
  const node = new AudioWorkletNode(c, "log");
  console.log(
    await new Promise((r) => {
      node.port.onmessage = (e) => r(e.data);
      node.connect(c.destination);
      c.startRendering();
    })
  );
}
const c = await make();
const fail = (n, f) => {
  try {
    f();
    console.log(n, "ok");
  } catch (e) {
    console.log(n, e.name);
  }
};
fail("name", () => new AudioWorkletNode(c, "none"));
fail("args", () => new AudioWorkletNode(c));
fail("context", () => new AudioWorkletNode({}, "tone"));
fail(
  "zero",
  () => new AudioWorkletNode(c, "tone", { numberOfInputs: 0, numberOfOutputs: 0 })
);
fail("width", () => new AudioWorkletNode(c, "tone", { outputChannelCount: [1, 2] }));
fail("wide", () => new AudioWorkletNode(c, "tone", { outputChannelCount: [99] }));
fail("map", () => new AudioParamMap());
fail("many", () => new AudioWorkletNode(c, "tone", { numberOfOutputs: 40 }));
fail(
  "module",
  () => new AudioWorkletNode(new OfflineAudioContext(1, 8, 48000), "tone")
);
