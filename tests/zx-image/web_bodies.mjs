const packed = new CompressionStream("gzip");
const zipped = new Response(packed.readable).arrayBuffer();
const writer = packed.writable.getWriter();
writer.write(new TextEncoder().encode("hello ".repeat(1000)));
writer.close();
const size = (await zipped).byteLength;
const unpacked = new Response(await zipped).body.pipeThrough(
  new DecompressionStream("gzip")
);
print(size < 200, (await new Response(unpacked).text()).length);

const lines = [
  "--XY",
  'Content-Disposition: form-data; name="a"',
  "",
  "one",
  "--XY",
  'Content-Disposition: form-data; name="f"; filename="q.txt"',
  "Content-Type: text/plain",
  "",
  "abc",
  "--XY--",
  ""
];
const type = "multipart/form-data; boundary=XY";
const form = await new Response(lines.join("\r\n"), {
  headers: { "content-type": type }
}).formData();
const file = form.get("f");
print(form.get("a"), file.name, file.type, await file.text());

const response = new Response("abc");
const copy = response.clone();
print(
  response.body === response.body,
  await response.text(),
  response.bodyUsed,
  await copy.text()
);
await response.text().catch((error) => print(error.name));

const body = new Blob(["xy"]).stream();
print(
  await new Request("https://example.org/", {
    method: "POST",
    duplex: "half",
    body
  }).text()
);

const streamed = new Response("abc");
print(streamed.body.locked);
const second = streamed.clone();
print(await streamed.text(), await second.text());

const broken = new Response(
  new Blob([1, 2, 3]).stream().pipeThrough(new DecompressionStream("gzip"))
);
await broken.text().catch((error) => print(error.name));
print(Response.error().type, Response.redirect("https://example.org/", 307).status);
print(await Response.json({ a: 1 }).text());
