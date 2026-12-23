const bad = async () => { throw new Error("held"); };
async function f() { const p = bad(); await null; await null; try { await p; } catch (e) { console.log("ok", (e as Error).message); } } f();
