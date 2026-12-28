// Build this view for Windows. The window and the timed clipboard service
// both need platform/windows/clipboard.c and must share one implementation.
import { timedClipboard } from "ziran/clipboard/timed";

export default (
  <window title="Clipboard link test" w={240} h={140}>
    <button
      onClick={() => {
        timedClipboard('{"command":"write","value":"test","seconds":1}');
      }}
    >
      Copy for one second
    </button>
  </window>
);
