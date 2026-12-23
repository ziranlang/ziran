async function a() { await null; throw new TypeError("deep"); } async function b() { await a(); }
async function c() { try { await b(); } catch (e) { console.log("got", (e as Error).message); } } c(); queueMicrotask(() => console.log("micro"));
