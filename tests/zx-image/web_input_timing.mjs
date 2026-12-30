// The first input of the user, told by a pipe before the page is done with its script.
const button = document.createElement("button");
document.body.append(button);
button.focus();
button.addEventListener("keydown", (event) => console.log("pressed", event.key));
const entry = await new Promise((done) => {
  new PerformanceObserver((list) => done(list.getEntries()[0])).observe({
    type: "first-input",
    buffered: true
  });
});
console.log(entry instanceof PerformanceEventTiming, entry.entryType, entry.name);
console.log(entry.target === button, entry.cancelable, entry.interactionId > 0);
console.log(entry.startTime <= entry.processingStart, entry.duration % 8 === 0);
console.log(entry.processingStart <= entry.processingEnd, "target" in entry.toJSON());
console.log(performance.getEntriesByType("first-input").length);

const sound = new Audio("tone.webm");
console.log(sound instanceof HTMLAudioElement, sound.preload, sound.getAttribute("src"));
console.log(webkitURL === URL, Object.keys(window).includes("webkitURL"));
let moves = 0;
window.ondevicemotion = () => moves++;
window.dispatchEvent(new DeviceMotionEvent("devicemotion"));
window.ondevicemotion = null;
window.dispatchEvent(new DeviceMotionEvent("devicemotion"));
console.log(moves);

const frame = document.createElement("iframe");
document.body.append(frame);
const base = Object.getPrototypeOf(frame.contentWindow.Gamepad.prototype);
console.log(base.constructor.name, Object.prototype.isPrototypeOf(base));
