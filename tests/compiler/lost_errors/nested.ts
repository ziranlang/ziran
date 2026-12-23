async function a() { await null; throw new TypeError("deep"); } async function b() { await a(); } async function c() { await b(); } c();
