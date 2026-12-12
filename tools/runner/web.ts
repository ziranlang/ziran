import type { openImage } from "../../src/platform/web/runner.ts";

type Open = (
  bytes: Uint8Array,
  write: (text: string) => void
) => ReturnType<typeof openImage>;
type Session = Awaited<ReturnType<Open>>;

declare global {
  interface Window {
    openZx: (bytes: ArrayBuffer, write: Parameters<Open>[1]) => ReturnType<Open>;
  }
}

export function install(open: Open) {
  window.openZx = (bytes, write) => open(new Uint8Array(bytes), write);
  if (location.hash === "#guest") {
    return;
  }
  document.title = "ZX Runner";
  document.body.innerHTML = `
    <style>
      :root { color-scheme: dark }
      body {
        display: flex;
        flex-direction: column;
        height: 100dvh;
        background: #10151c;
        font: 15px system-ui;
      }
      header, form {
        display: flex;
        align-items: center;
        flex-wrap: wrap;
        gap: 12px;
        padding: 12px 16px;
        background: #192331;
      }
      strong { letter-spacing: .04em }
      label, button {
        background: #9be3ca;
        color: #132920;
        border-radius: 6px;
        cursor: pointer;
        font-weight: 600;
        padding: 8px 14px;
      }
      label:focus-within { outline: 2px solid white }
      input[type=file] { position: absolute; width: 1px; opacity: 0 }
      input, select { padding: 8px; border: 1px solid #657280; border-radius: 5px }
      #args { flex: 1; min-width: 8em }
      [hidden] { display: none }
      #status { color: #b2c4d4; overflow-wrap: anywhere }
      iframe { border: 0; flex: 1; width: 100%; min-height: 0 }
      pre {
        white-space: pre-wrap;
        overflow-wrap: anywhere;
        overflow: auto;
        margin: 0;
        padding: 20px;
        line-height: 1.5;
      }
      body:has(iframe:not([hidden])) pre { max-height: 25dvh }
    </style>
    <header>
      <strong>ZX Runner</strong>
      <label>Open .zx<input type="file" accept=".zx"></label>
      <span id="status" role="status">Choose a file or drop it here</span>
    </header>
    <form hidden>
      <select aria-label="Export"></select>
      <input id="args" aria-label="JSON arguments" value="[]" spellcheck="false">
      <button>Call</button>
    </form>
    <pre hidden></pre>`;
  const picker = document.querySelector("input");
  const status = document.getElementById("status");
  const output = document.querySelector("pre");
  const form = document.querySelector("form");
  const names = document.querySelector("select");
  const args = document.querySelector<HTMLInputElement>("#args");
  let current: Session | undefined;
  let guest: HTMLIFrameElement | undefined;
  let generation = 0;
  const log = document.createTextNode("");
  output.append(log);
  function write(chunk: string) {
    output.hidden = false;
    log.appendData(chunk);
    if (log.length > 131072) {
      log.deleteData(0, log.length - 65536);
    }
  }
  function close() {
    current?.dispose();
    current = undefined;
    guest?.remove();
    guest = undefined;
  }
  function load(source: File | URL) {
    const id = ++generation;
    close();
    output.hidden = form.hidden = true;
    log.data = "";
    status.textContent = "Loading…";
    const frame = document.createElement("iframe");
    frame.title = "ZX application";
    frame.hidden = true;
    frame.src = location.pathname + location.search + "#guest";
    guest = frame;
    // Fetch and decode inside the guest realm, so closing the frame also
    // releases the entire program, DOM, listeners and any provider heap.
    frame.onload = async () => {
      frame.onload = null;
      if (generation !== id) {
        return;
      }
      try {
        const host = frame.contentWindow;
        const data = source instanceof URL ? await host.fetch(source) : source;
        if ("ok" in data && !data.ok) {
          throw Error(`Cannot load image (${data.status})`);
        }
        const bytes = await data.arrayBuffer();
        if (generation !== id) {
          return;
        }
        frame.hidden = false;
        const session = await host.openZx(bytes, (text) => {
          if (generation === id) {
            write(text);
          }
        });
        if (generation !== id) {
          session.dispose();
          return;
        }
        if (!session.view && !session.library) {
          session.dispose();
          close();
          status.textContent = "Finished";
          return;
        }
        current = session;
        frame.hidden = !session.view;
        form.hidden = !session.library;
        names.replaceChildren(...session.names.map((name) => new Option(name, name)));
        args.value = "[]";
        status.textContent = session.library
          ? `${session.names.length} exports`
          : "Running";
      } catch (error) {
        if (generation === id) {
          close();
          status.textContent = String(error);
        }
      }
    };
    document.body.append(frame);
  }
  form.onsubmit = async (event) => {
    event.preventDefault();
    const id = generation;
    try {
      if (!current) {
        return;
      }
      const result = await current.call(names.value, JSON.parse(args.value));
      if (id === generation && result !== undefined) {
        write(`${JSON.stringify(result)}\n`);
      }
    } catch (error) {
      if (id === generation) {
        write(`${error}\n`);
      }
    }
  };
  picker.onchange = () => {
    if (picker.files?.length) {
      load(picker.files[0]);
      picker.value = "";
    }
  };
  window.ondragover = (event) => event.preventDefault();
  window.ondrop = (event) => {
    event.preventDefault();
    if (event.dataTransfer?.files.length) {
      load(event.dataTransfer.files[0]);
    }
  };
  window.addEventListener("pagehide", (event) => {
    if (!event.persisted) {
      generation++;
      close();
    }
  });
  const image = new URL(location.href).searchParams.get("image");
  if (image) {
    load(new URL(image, document.baseURI));
  }
}
