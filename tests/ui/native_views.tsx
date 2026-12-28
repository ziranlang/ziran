import { signal } from "ziran";

const show = signal(true);
export default (
  <window title="Native views" w={390} h={844}>
    <button id="remove" onClick={() => (show.value = false)}>
      Remove
    </button>
    <div id="viewport" style="width:300px;height:140px;overflow:auto;display:block">
      <div style="height:40px" />
      {show.value && (
        <div nativeView="CameraService/1/42" style="width:100%;height:220px" />
      )}
      <div style="height:240px" />
    </div>
  </window>
);
