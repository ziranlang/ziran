// Run on a private display. A console program needs the Windows clipboard
// host even when it has no view and never links the window renderer.
import { print } from "ziran";
import { clipboard_read, clipboard_write } from "ziran/clipboard/client.c";

const text = "Clipboard Ω 世界";
if (!clipboard_write(text) || clipboard_read() !== text) {
  throw new Error("Windows clipboard round trip failed");
}
print("Windows clipboard round trip passed");
