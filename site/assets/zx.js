const versions = {
  "04": {
    status: "Current SDK format",
    title: "ZX04 · one packed instruction header",
    description:
      "Typed functions and blocks share one instruction framing: opcode, result type and operand count fit in a single word. The typed graph is optimized before encoding.",
    fields: [
      ["Magic", "5a 58 30 34"],
      ["Revision", "04 00 00 00"],
      ["Image length", "u32 bytes"],
      ["Features", "00 00 00 00"]
    ],
    body: "Text → Bytes → Signatures → Imports → Modules → Functions → Resources → Entry → Locations"
  },
  "03": {
    status: "Archived specification · rebuild from source to run",
    title: "ZX03 · typed functions and basic blocks",
    description:
      "Introduced explicit signatures, imports and typed control flow. Each instruction stored separate opcode, type and operand-count words. ZX04 retains the typed operations and packs that framing into one word.",
    fields: [
      ["Magic", "5a 58 30 33"],
      ["Revision", "03 00 00 00"],
      ["Image length", "u32 bytes"],
      ["Features", "00 00 00 00"]
    ],
    body: "Instruction: Opcode (u32) → Result type (u32) → Operand count (u32) → Operands"
  },
  "02": {
    status: "Archived specification · rebuild from source to run",
    title: "ZX02 · modules and register instructions",
    description:
      "Stored module exports, functions, registers and embedded resources. Its eight-byte header led straight into the string table. Web builds could use compact strings and instruction records.",
    fields: [
      ["Magic", "5a 58 30 32"],
      ["Revision", "02 00 00 00"],
      ["At byte 8", "String count"],
      ["Following", "String records"]
    ],
    body: "Strings → Modules → Functions → Entry points → Resources"
  },
  "01": {
    status: "Archived specification · rebuild from source to run",
    title: "ZX01 · scene records and handler bytecode",
    description:
      "Application images carried a scene tree, styles, state and event handlers. Libraries used ZXL1 magic. The format’s name and its one-byte version field were distinct: this application snapshot used version 3.",
    fields: [
      ["App magic", "5a 58 30 31"],
      ["Version + reserved", "03 00 00 00"],
      ["Library magic", "5a 58 4c 31"],
      ["Version + reserved", "01 00 00 00"]
    ],
    body: "Tagged records → Scene elements / Styles / State / Handlers / Assets → End (ff)"
  }
};

function selectVersion(version) {
  const data = versions[version];
  document.getElementById("version-status").textContent = data.status;
  document.getElementById("version-title").textContent = data.title;
  document.getElementById("version-description").textContent = data.description;
  const reference = document.getElementById("version-reference");
  reference.href = `docs/zx${version}.html`;
  reference.textContent = `Read the ZX${version} wire specification →`;
  document.getElementById("version-wire-label").textContent =
    version === "01"
      ? "ZX01 / ZXL1 · historical headers"
      : `ZX${version} · ${version === "02" ? "header and table start" : "first 16 bytes"}`;
  const wire = document.getElementById("version-wire");
  wire.replaceChildren(
    ...data.fields.map(([label, value]) => {
      const field = document.createElement("div");
      const name = document.createElement("small");
      name.textContent = label;
      const code = document.createElement("code");
      code.textContent = value;
      field.append(name, code);
      return field;
    })
  );
  document.getElementById("version-body").textContent = data.body;
  for (const button of document.querySelectorAll("[data-version]")) {
    button.setAttribute("aria-pressed", String(button.dataset.version === version));
  }
}

for (const button of document.querySelectorAll("[data-version]")) {
  button.addEventListener("click", () => {
    selectVersion(button.dataset.version);
    const url = new URL(location.href);
    if (button.dataset.version === "04") {
      url.searchParams.delete("version");
    } else {
      url.searchParams.set("version", button.dataset.version);
    }
    history.replaceState(null, "", url);
  });
}
const requested = new URL(location.href).searchParams.get("version");
if (Object.hasOwn(versions, requested)) {
  selectVersion(requested);
}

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
