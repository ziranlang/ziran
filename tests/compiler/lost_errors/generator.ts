async function* g() { yield 1; throw new Error("gen"); } (async () => { for await (const x of g()) console.log(x); })();
