const script = `
  const source = new MediaSource();
  source.addEventListener("sourceopen", () => postMessage(source.readyState));
  source.addEventListener("sourceclose", () => postMessage(source.readyState));
  const handle = source.handle;
  const errors = [];
  function attempt(transfer) {
    try { postMessage(handle, transfer); } catch (error) { errors.push(error.name); }
  }
  attempt([]);
  attempt([handle, handle]);
  postMessage({ handle, alias: source.handle }, { transfer: [handle] });
  attempt([handle]);
  postMessage(errors.join());
`;
const url = URL.createObjectURL(new Blob([script], { type: "text/javascript" }));
const worker = new Worker(url);
const video = document.createElement("video");
document.body.appendChild(video);
worker.onmessage = ({ data }) => {
  if (typeof data === "object") {
    console.log(data.handle === data.alias, data.handle instanceof MediaSourceHandle);
    video.srcObject = data.handle;
    console.log(video.srcObject === data.handle);
  } else {
    console.log(data);
    if (data === "open") {
      video.srcObject = null;
    } else if (data === "closed") {
      worker.terminate();
      URL.revokeObjectURL(url);
    }
  }
};
