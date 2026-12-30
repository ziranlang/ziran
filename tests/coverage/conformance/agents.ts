// The same Test262 protocol runs on Node worker threads and the target's
// dedicated workers. A queued task on the main thread cannot acknowledge a
// blocking start or broadcast. Never count it as a concurrent agent.
const child = `function installAgent(control, reports, receive, leave, now) {
  const state = new Int32Array(control);
  const queue = new Int32Array(reports);
  function signal(slot) {
    Atomics.add(state, slot, 1);
    Atomics.notify(state, slot);
  }
  const agent = {
    receiveBroadcast(callback) {
      receive(function(data) {
        signal(1);
        callback(data[0], data[1]);
      });
    },
    report(value) {
      const text = String(value);
      // Reserve in arrival order. Publish the length only after writing the
      // complete string, including empty strings and unpaired surrogates.
      const size = text.length + 1;
      const position = 1 + Atomics.add(queue, 0, size);
      if (position + size > queue.length) throw Error('Agent report queue full');
      for (let i = 0; i < text.length; i++) queue[position + 1 + i] = text.charCodeAt(i);
      Atomics.store(queue, position, size);
    },
    sleep(ms) { Atomics.wait(state, 3, 0, ms); },
    monotonicNow() { return now(); },
    leaving() { signal(2); leave(); }
  };
  signal(0);
  return { agent };
}`;

const parent = `function startAgents(launch, now) {
  const agents = [];
  const sleepWord = new Int32Array(new SharedArrayBuffer(4));
  const queue = new Int32Array(new SharedArrayBuffer(65536));
  let cursor = 1;
  function expect(state, slot, value, action) {
    const seen = Atomics.load(state, slot);
    if (seen < value) Atomics.wait(state, slot, seen, 2000);
    if (Atomics.load(state, slot) !== value) throw Error('Agent failed to ' + action);
  }
  return {
    start(source) {
      const state = new Int32Array(new SharedArrayBuffer(16));
      const worker = launch(String(source), state.buffer, queue.buffer);
      try {
        expect(state, 0, 1, 'start concurrently');
        agents.push({state, send: worker.send, sent: 0});
      } finally {
        if (worker.release) worker.release();
      }
    },
    broadcast(buffer, id = 0) {
      for (const entry of agents) entry.send([buffer, id]);
      for (const entry of agents) expect(entry.state, 1, ++entry.sent, 'receive broadcast');
    },
    getReport() {
      if (cursor === queue.length) return null;
      const size = Atomics.load(queue, cursor);
      if (!size) return null;
      let text = '';
      for (let i = 1; i < size; i++) text += String.fromCharCode(queue[cursor + i]);
      cursor += size;
      return text;
    },
    sleep(ms) { Atomics.wait(sleepWord, 0, 0, ms); },
    monotonicNow() { return now(); },
    finish() {
      if (!agents.length) throw Error('No agent started');
      for (const entry of agents) expect(entry.state, 2, 1, 'leave');
    }
  };
}`;

// Only the host bootstrap runs with Node imports. Execute the unmodified
// agent script in its own disposable realm, just like the main script.
export const nodeAgentWorker = `
  const vm = require('node:vm');
  const { parentPort, workerData } = require('node:worker_threads');
  const context = vm.createContext(vm.constants.DONT_CONTEXTIFY);
  const install = vm.compileFunction(${JSON.stringify(child + "\nglobalThis.$262 = installAgent(control, reports, receive, leave, now);")},
    ['control','reports','receive','leave','now'], { parsingContext: context });
  // A pending Atomics.waitAsync promise alone does not keep Node alive.
  // Keep the channel open until the script explicitly calls leaving().
  let receive;
  parentPort.on('message', data => {
    const callback = receive;
    receive = undefined;
    callback(data);
  });
  install(workerData.control, workerData.reports,
    callback => { receive = callback; }, () => parentPort.close(), () => performance.now());
  vm.runInContext(workerData.source, context);
`;

export const nodeAgentHost = `${parent}
  $262.agent = startAgents(launch, now);
  globalThis.setTimeout = (callback, delay) => schedule(() => callback(), Number(delay));`;

const workerPrefix = `${child}
  onmessage = function(event) {
    const $262 = installAgent(event.data[0], event.data[1],
      callback => { onmessage = message => callback(message.data); },
      () => close(), () => performance.now());\n`;

export const targetAgentHost = `${parent}
  $262.agent = startAgents(function(source, control, reports) {
    const file = new Blob([${JSON.stringify(workerPrefix)}, source, '\\n};'], {type:'text/javascript'});
    const url = URL.createObjectURL(file);
    const task = globalThis.__startTest262Agent
      ? globalThis.__startTest262Agent(url)
      : new Worker(url);
    task.postMessage([control, reports]);
    return {
      send: message => task.postMessage(message),
      release: () => URL.revokeObjectURL(url)
    };
  }, () => performance.now());\n`;
