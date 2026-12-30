const seen = [];
const numbers = new ReadableStream({
  start(controller) {
    for (let i = 0; i < 4; i++) {
      controller.enqueue(i);
    }
    controller.close();
  }
});
const [first, second] = numbers.tee();
const double = new TransformStream({
  transform(value, controller) {
    controller.enqueue(value * 2);
  }
});
await first.pipeThrough(double).pipeTo(
  new WritableStream({
    write(value) {
      seen.push(value);
    },
    close() {
      seen.push("end");
    }
  })
);
print(seen.join(), numbers.locked, Object.prototype.toString.call(second));
let sum = 0;
for await (const value of second) {
  sum += value;
}
print(sum, "ReadableStream" in window, typeof WritableStreamDefaultWriter);
const bytes = new ReadableStream({
  type: "bytes",
  start(controller) {
    controller.enqueue(new Uint8Array([1, 2, 3]));
  }
});
const reader = bytes.getReader({ mode: "byob" });
const { value, done } = await reader.read(new Uint8Array(2));
print(value.join(), done, new CountQueuingStrategy({ highWaterMark: 3 }).size());
