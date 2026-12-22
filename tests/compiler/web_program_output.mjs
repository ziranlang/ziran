import { runBrowser } from "../zx-image/web_browser.mjs";

// web_program_output.mjs FOLDER NAME LAST: the text a page shows once it has LAST.
const [, , folder, name, last] = process.argv;
await runBrowser(folder, name, {
  complete: (text) => text.includes(last),
  check(text) {
    console.log(text.trim() + "\n---");
  }
});
