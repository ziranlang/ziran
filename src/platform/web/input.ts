// Standard input on a page. A program reads lines, and the browser asks for each
// one in a dialog. It shows the output line the program has not finished, which
// is where C, Lua and Python print their question.
export function pageInput() {
  let line = "";
  let bytes = new Uint8Array();
  let next = 0;
  return {
    // Follow the program's output to know its unfinished line.
    wrote(text: string) {
      const end = text.lastIndexOf("\n");
      line = end < 0 ? line + text : text.slice(end + 1);
    },
    // The next byte, or -1 when the reader cancels: the end of the input.
    read() {
      if (next === bytes.length) {
        const answer = globalThis.prompt(line);
        line = "";
        if (answer === null) {
          return -1;
        }
        bytes = new TextEncoder().encode(answer + "\n");
        next = 0;
      }
      return bytes[next++];
    }
  };
}

// The error output of a console program. It has no view that could show why it
// stopped, so its last page content is the reason.
export function pageErrors() {
  let text = "";
  let line = "";
  function flush() {
    if (line) {
      console.error(line);
      line = "";
    }
  }
  return {
    write(chunk: string) {
      text += chunk;
      const lines = (line + chunk).split("\n");
      line = lines.pop()!;
      lines.forEach((complete) => console.error(complete));
    },
    flush,
    // Without an error, only what the program itself wrote.
    show(error: unknown = "") {
      flush();
      // A program that ends itself, as Python does after an uncaught exception,
      // has already written its reason.
      const { stack } = Object(error);
      const traced =
        typeof stack === "string" && stack.includes("\nstack traceback:\n");
      const reason = traced ? stack : String(error);
      const ended = reason.includes("process termination requires");
      const content = (text + (ended ? "" : reason)).trim();
      if (content && typeof document === "undefined") {
        // In a worker the text is already on the console, but for the error.
        ended || console.error(reason);
      } else if (content) {
        const message = document.createElement("pre");
        message.setAttribute("role", "alert");
        message.style.cssText = "margin:8px;white-space:pre-wrap";
        message.textContent = content;
        document.body.append(message);
      }
    }
  };
}
