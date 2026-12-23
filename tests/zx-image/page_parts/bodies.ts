// What Blob, Response and fetch give, with await at the top level.
const blob = new Blob(["a", new Uint8Array([98, 0, 255]), "é"], { type: "Text/Plain" });
console.log(blob.size, blob.type, (await blob.arrayBuffer()).byteLength);
console.log([...new Uint8Array(await blob.arrayBuffer())].join());
const part = blob.slice(1, -3, "x/y");
console.log(part.size, part.type, await part.text(), await blob.slice(-2).text());
console.log(
  blob.slice(4, 2).size,
  blob.slice(0, 100).size,
  await new Blob([part, "!"]).text()
);
const answer = new Response(blob, { status: 201 });
console.log(
  answer.status,
  answer.ok,
  (await answer.arrayBuffer()).byteLength,
  answer.bodyUsed
);
try {
  await answer.text();
} catch (error) {
  console.log((error as Error).name, error instanceof TypeError);
}
console.log((await new Response('{"a":[1,2]}').json()).a[1]);
console.log((await (await new Response("blob").blob()).text()).length);
try {
  await new Response("{").json();
} catch (error) {
  console.log((error as Error).name, error instanceof SyntaxError);
}
const data = await fetch("data:text/plain,some%20text");
console.log(data.status, await data.text());
try {
  await fetch("http://127.0.0.1:1/");
} catch (error) {
  console.log((error as Error).name, error instanceof TypeError);
}
const stopped = new AbortController();
stopped.abort();
try {
  await fetch("data:,x", { signal: stopped.signal });
} catch (error) {
  console.log((error as Error).name, error instanceof Error);
}
