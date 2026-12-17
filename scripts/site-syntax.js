import Prism from "prismjs/components/prism-core.js";
import "prismjs/components/prism-markup.js";
import "prismjs/components/prism-css.js";
import "prismjs/components/prism-clike.js";
import "prismjs/components/prism-javascript.js";
import "prismjs/components/prism-typescript.js";
import "prismjs/components/prism-jsx.js";
import "prismjs/components/prism-tsx.js";
import "prismjs/components/prism-c.js";
import "prismjs/components/prism-java.js";
import "prismjs/components/prism-lua.js";
import "prismjs/components/prism-python.js";
import "prismjs/components/prism-bash.js";
import "prismjs/components/prism-json.js";
import "prismjs/components/prism-toml.js";
import "prismjs/components/prism-ignore.js";

Prism.languages.insertBefore("lua", "comment", { directive: /^--!view(?=\r?\n|$)/ });
Prism.languages.insertBefore("c", "keyword", { builtin: /\b(?:zx_value|Value)\b/ });
Prism.languages.insertBefore("bash", "function", {
  command: {
    pattern: /(^|[\s;&|])(?:(?:\.\.?\/)+)?ziran(?:-ui)?(?=\s|$)/,
    lookbehind: true,
    alias: "function"
  }
});
// Only commands are shell code in sessions that also show program output.
Prism.languages.console = {
  input: { pattern: /^\.\/ziran\s.+$/m, inside: Prism.languages.bash }
};

for (const code of document.querySelectorAll('pre > code[class^="language-"]')) {
  if (!code.textContent) {
    continue;
  }
  Prism.highlightElement(code);
  const focus = code.dataset.focus;
  if (focus) {
    for (const token of code.querySelectorAll(
      ".function, .tag .class-name, .tag .tag"
    )) {
      if (token.textContent.replace(/^<\/?/, "") === focus) {
        token.classList.add("focus-tag");
      }
    }
  }
}
