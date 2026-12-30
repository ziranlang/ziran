// Two connections in one page: what they agree on, messages, media, transforms in a
// worker, a second negotiation and the end.
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const until = async (what, test) => {
  for (let i = 0; i < 600; i++) {
    const value = await test();
    if (value) {
      return value;
    }
    await sleep(20);
  }
  throw new Error(`timed out: ${what}`);
};
const refused = async (name, action) => {
  try {
    await action();
    console.log(name, "accepted");
  } catch (error) {
    console.log(name, error.name);
  }
};

const a = new RTCPeerConnection();
const b = new RTCPeerConnection();
const states = [];
a.onsignalingstatechange = () => states.push(a.signalingState);
let asked = 0;
a.onnegotiationneeded = () => asked++;

async function connect(from, to) {
  await from.setLocalDescription();
  await until("gathering", () => from.iceGatheringState === "complete");
  await to.setRemoteDescription(from.localDescription);
  await to.setLocalDescription();
  await until("gathering", () => to.iceGatheringState === "complete");
  await from.setRemoteDescription(to.localDescription);
}

// Wrong uses.
await refused("answer", () => a.createAnswer());
await refused("candidate", () => a.addIceCandidate({ candidate: "x", sdpMid: "0" }));
await refused("text", () => a.setRemoteDescription({ sdp: "nonsense", type: "offer" }));
await refused("type", () => a.setRemoteDescription({ sdp: "", type: "wish" }));
await refused(
  "server",
  () => new RTCPeerConnection({ iceServers: [{ urls: "http:x" }] })
);
await refused("both", () =>
  a.createDataChannel("x", { maxPacketLifeTime: 1, maxRetransmits: 1 })
);

// Messages.
const channel = a.createDataChannel("chat", { protocol: "json" });
const loose = a.createDataChannel("loose", { maxRetransmits: 0, ordered: false });
const agreed = [a, b].map((pc) =>
  pc.createDataChannel("known", { id: 7, negotiated: true })
);
const incoming = new Map();
b.ondatachannel = ({ channel: other }) => incoming.set(other.label, other);
await refused("early", () => channel.send("x"));
await connect(a, b);
await until(
  "connection",
  () => a.connectionState === "connected" && b.connectionState === "connected"
);
await until(
  "channels",
  () => incoming.size === 2 && agreed.every((c) => c.readyState === "open")
);
await sleep(0);
console.log("asked", asked, states.join());
const other = incoming.get("chat");
console.log(channel.id, other.id, other.protocol, other.ordered, other.maxRetransmits);
console.log(
  incoming.get("loose").ordered,
  incoming.get("loose").maxRetransmits,
  agreed[1].id
);

const received = [];
other.onmessage = ({ data }) => received.push(data);
const big = Uint8Array.from({ length: 250000 }, (_, i) => i % 251);
channel.send("grüße");
channel.send("");
channel.send(new Blob(["from a blob"]));
channel.send(big);
channel.send(new ArrayBuffer(0));
channel.bufferedAmountLowThreshold = 1000;
const low = new Promise((resolve) => (channel.onbufferedamountlow = resolve));
await until("messages", () => received.length === 5);
await low;
console.log(received[0], received[1] === "", new TextDecoder().decode(received[2]));
console.log(
  received[3].byteLength,
  new Uint8Array(received[3]).every((x, i) => x === big[i])
);
console.log(received[4].byteLength, channel.bufferedAmount);
const back = new Promise((resolve) => (agreed[0].onmessage = resolve));
agreed[1].send("back");
console.log((await back).data);
const ends = [];
other.onclosing = () => ends.push("closing");
other.onclose = () => ends.push("closed there");
channel.onclose = () => ends.push("closed here");
channel.close();
console.log(channel.readyState);
await until("end of the channel", () => ends.length === 3);
console.log(ends.sort().join());

// Media, which the second negotiation adds. A worker turns the bytes of the pictures twice,
// except the first ones, which say what a packet is.
const canvas = document.createElement("canvas");
canvas.width = 64;
canvas.height = 48;
const brush = canvas.getContext("2d");
let shade = 0;
const paint = setInterval(() => {
  brush.fillStyle = shade++ % 2 ? "rgb(0, 200, 0)" : "rgb(0, 180, 0)";
  brush.fillRect(0, 0, 64, 48);
}, 40);
const sound = new AudioContext();
const tone = sound.createOscillator();
const out = sound.createMediaStreamDestination();
tone.connect(out);
tone.start();
const stream = new MediaStream([
  canvas.captureStream(25).getVideoTracks()[0],
  out.stream.getAudioTracks()[0]
]);
const tracks = [stream.getVideoTracks()[0], stream.getAudioTracks()[0]];
const senders = tracks.map((track) => a.addTrack(track, stream));
await refused("twice", () => a.addTrack(tracks[0]));
const worker = new Worker(
  URL.createObjectURL(
    new Blob([
      `onrtctransform = async ({ transformer }) => {
        postMessage(transformer.options.name);
        const turn = new TransformStream({
          transform(frame, controller) {
            const bytes = new Uint8Array(frame.data);
            frame.data = bytes.map((byte, i) => (i < 10 ? byte : byte ^ 255)).buffer;
            controller.enqueue(frame);
          }
        });
        transformer.readable.pipeThrough(turn).pipeTo(transformer.writable);
      };`
    ])
  )
);
const names = [];
worker.onmessage = ({ data }) => names.push(data);
senders[0].transform = new RTCRtpScriptTransform(worker, { name: "sender" });
const events = [];
b.ontrack = (event) => {
  events.push(event);
  if (event.track.kind === "video") {
    event.receiver.transform = new RTCRtpScriptTransform(worker, { name: "receiver" });
  }
};
await connect(a, b);
console.log(events.map(({ track }) => track.kind).join());
console.log(
  events[0].streams[0] === events[1].streams[0],
  events[0].streams[0].id === stream.id
);
console.log(
  b
    .getTransceivers()
    .map((tr) => `${tr.mid} ${tr.direction} ${tr.currentDirection}`)
    .join()
);
const video = document.createElement("video");
video.muted = true;
video.srcObject = events[0].streams[0];
await video.play();
const screen = document.createElement("canvas").getContext("2d");
const green = await until("the picture", () => {
  screen.drawImage(video, 0, 0);
  const [red, value] = screen.getImageData(30, 20, 1, 1).data;
  return value > 150 && red < 40;
});
console.log(video.videoWidth, video.videoHeight, green, names.sort().join());
const heard = await until("the sound", () => {
  const [source] = events[1].receiver.getSynchronizationSources();
  return source?.audioLevel > 0.1 && source;
});
console.log(typeof heard.rtpTimestamp, events[1].track.muted);
const kinds = await until("reports", async () => {
  const report = [...(await a.getStats()).values()];
  const types = new Set(report.map(({ type }) => type));
  return types.has("remote-inbound-rtp") && [...types].sort().join();
});
console.log(kinds);
const [pictures] = [...(await events[0].receiver.getStats()).values()].filter(
  ({ type }) => type === "inbound-rtp"
);
console.log(pictures.framesDecoded > 0, pictures.packetsLost, pictures.frameWidth);

// Taking the video away again, and the end.
const quiet = new Promise((resolve) => (events[0].track.onmute = resolve));
a.removeTrack(senders[0]);
await connect(a, b);
await quiet;
console.log(
  b.getTransceivers()[0].currentDirection,
  events[0].streams[0].getTracks().length
);
const gone = new Promise((resolve) => (agreed[1].onclose = resolve));
a.close();
await gone;
console.log(a.signalingState, a.connectionState, agreed[0].readyState);
await refused("closed", () => a.createOffer());
b.close();
clearInterval(paint);
worker.terminate();
await sound.close();
