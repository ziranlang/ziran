async function f() { try { await null; return 1; } finally { throw new Error("from finally"); } } f().finally(() => console.log("cleanup"));
