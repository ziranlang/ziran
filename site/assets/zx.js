const stages = {
  source: [
    "01 · Language frontends",
    "C99, TypeScript, JavaScript, Lua, Python and Java frontends translate supported language features into the shared graph. Language-specific coercions and observable effects remain explicit."
  ],
  graph: [
    "02 · Shared optimizer",
    "Every frontend reaches the same typed graph. The optimizer works before the image is written, so portable execution and native compilation consume the same optimized program."
  ],
  image: [
    "03 · Portable bytes",
    "Encode functions, signatures, imports and resources into ZX04. The file contains no CPU addresses, LLVM IR or execution profiles. Download and package these same portable bytes."
  ],
  host: [
    "04 · Verify, then execute",
    "The host validates the entire image and resolves required providers before initialization. Run verified instructions portably, or compile the same graph for a native package. Device I/O stays in providers."
  ]
};
for (const button of document.querySelectorAll("[data-stage]")) {
  button.addEventListener("click", () => {
    const [label, detail] = stages[button.dataset.stage];
    document.getElementById("stage-label").textContent = label;
    document.getElementById("stage-detail").textContent = detail;
    for (const item of document.querySelectorAll("[data-stage]")) {
      item.setAttribute("aria-pressed", String(item === button));
    }
  });
}
