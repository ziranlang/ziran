// A page library uses methods that this small program never names.
document.title = "small";
new ReadableStream({
  start(controller) {
    console.log(typeof controller);
  }
});
