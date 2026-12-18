import { view } from "./probe.ts";

export const formStates = [
  ...["CircularProgress", "LinearProgress"].map((feature) =>
    view(
      feature,
      `${feature.toLowerCase()}-indeterminate-name`,
      `<${feature} id="probe" aria-label="Uploading" variant="indeterminate" />`,
      (node) =>
        [
          node.getAttribute("role"),
          node.getAttribute("aria-label"),
          node.hasAttribute("aria-valuenow")
        ].join("/"),
      "progressbar/Uploading/false"
    )
  ),
  ...["FilledInput", "Input", "InputBase", "OutlinedInput"].map((feature) =>
    view(
      feature,
      `${feature.toLowerCase()}-read-only-form-value`,
      `<form id="probe"><${feature} name="account" defaultValue="Mira" readOnly /><${feature} name="omitted" defaultValue="Hidden" disabled /></form>`,
      (node) => {
        const data = new FormData(node as HTMLFormElement);
        return [
          node.querySelector("input")?.readOnly,
          data.get("account"),
          data.has("omitted")
        ].join("/");
      },
      ["true/Mira/false", "true/Mira/false"],
      { steps: [{ press: "#probe input:first-of-type:enabled", key: "x" }] }
    )
  ),
  view(
    "FormControl",
    "control-state-propagates-after-change",
    `<div><button id="toggle" onClick={() => set(!locked)}>Toggle</button><FormControl disabled={locked} error={!locked}><Input id="probe"/></FormControl></div>`,
    (node) => [node.matches(":disabled"), node.getAttribute("aria-invalid")].join("/"),
    ["false/true", "true/false", "false/true"],
    {
      imports: ["useState"],
      setup: "const [locked,set] = useState(false);",
      steps: ["#toggle", "#toggle"]
    }
  ),
  view(
    "FormControlLabel",
    "required-labelled-control",
    `<FormControlLabel id="probe" required label="Agree" control={<Checkbox/>}/>`,
    (node) =>
      [
        node.querySelector("input")?.required,
        node.textContent?.trim().endsWith("*")
      ].join("/"),
    "true/true"
  ),
  view(
    "FormGroup",
    "labelled-column-order",
    `<FormGroup id="probe"><FormControlLabel label="Email" control={<Switch/>}/><FormControlLabel label="SMS" control={<Checkbox/>}/></FormGroup>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).flexDirection,
        node.textContent,
        node.querySelectorAll("input").length
      ].join("/"),
    "column/EmailSMS/2"
  ),
  view(
    "FormHelperText",
    "reserve-one-line-for-message",
    `<FormHelperText id="probe">{" "}</FormHelperText>`,
    (node) =>
      [node.offsetHeight > 0, node.querySelector('[aria-hidden="true"]') !== null].join(
        "/"
      ),
    "true/true"
  ),
  ...["FormLabel", "InputLabel"].map((feature) =>
    view(
      feature,
      `${feature.toLowerCase()}-focus-by-label`,
      `<div><${feature} id="probe" htmlFor="address">Street</${feature}><input id="address" /></div>`,
      () => document.activeElement?.id ?? "",
      ["", "address"],
      { steps: ["#probe"] }
    )
  ),
  view(
    "InputAdornment",
    "start-adornment-enabled",
    `<InputAdornment id="probe" position="start"><button>Unit</button></InputAdornment>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).marginRight,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).pointerEvents,
        node.querySelector("button")?.textContent
      ].join("/"),
    "8px/auto/Unit"
  ),
  view(
    "NativeSelect",
    "native-select-keyboard-disabled-option",
    `<div id="probe"><NativeSelect defaultValue="a"><option value="a">A</option><option value="b" disabled>B</option><option value="c">C</option></NativeSelect></div>`,
    (node) => node.querySelector("select")!.value,
    ["a", "c", "a"],
    { steps: [{ press: "select", key: "ArrowDown" }, { key: "ArrowUp" }] }
  ),
  view(
    "Radio",
    "radio-native-name-exclusivity",
    `<div id="probe"><Radio name="plan" defaultChecked value="basic"/><Radio name="plan" value="pro"/></div>`,
    (node) =>
      Array.from(
        node.querySelectorAll<HTMLInputElement>("input:checked"),
        (item) => item.value
      ).join(","),
    ["basic", "pro"],
    { steps: ['input[value="pro"]'] }
  ),
  view(
    "Rating",
    "rating-select-and-clear",
    `<div id="probe"><Rating name="stars" defaultValue={1} max={3}/></div>`,
    (node) => node.querySelector<HTMLInputElement>("input:checked")?.value ?? "none",
    ["1", "3", ""],
    { steps: ['label:has-text("3 Stars")', 'label:has-text("3 Stars")'] }
  ),
  view(
    "Select",
    "select-commit-menu-option",
    `<div id="probe"><Select defaultValue="a"><MenuItem value="a">A</MenuItem><MenuItem value="b">B</MenuItem></Select></div>`,
    (node) =>
      [
        node.querySelector('[role="combobox"]')?.getAttribute("aria-expanded"),
        node.querySelector("input")?.value
      ].join("/"),
    ["false/a", "true/a", "false/b"],
    { steps: ['[role="combobox"]', '[role="option"]:has-text("B")'] }
  ),
  view(
    "Slider",
    "slider-home-end-boundaries",
    `<Slider id="probe" min={10} max={40} step={5} defaultValue={25} />`,
    (node) => node.querySelector("input")!.value,
    ["25", "10", "10", "40", "40"],
    {
      steps: [
        { press: "#probe input", key: "Home" },
        { key: "ArrowLeft" },
        { key: "End" },
        { key: "ArrowRight" }
      ]
    }
  ),
  view(
    "Switch",
    "switch-keyboard-controlled",
    `<div id="probe"><Switch checked={on} onChange={(_event,checked) => set(checked)}/><output>{on ? "enabled" : "off"}</output></div>`,
    (node) =>
      [
        node.querySelector("input")?.checked,
        node.querySelector("output")?.textContent
      ].join("/"),
    ["false/off", "true/enabled", "false/off"],
    {
      imports: ["useState"],
      setup: "const [on,set] = useState(false);",
      steps: [{ press: "input", key: "Space" }, { key: "Space" }]
    }
  ),
  view(
    "TextareaAutosize",
    "textarea-shrink-after-clear",
    `<TextareaAutosize id="probe" defaultValue={"a\\nb\\nc"} minRows={1} style={{lineHeight:"18px",border:0,padding:0}}/>`,
    (node) => String(node.clientHeight),
    ["54", "18"],
    { steps: [{ fill: "#probe", value: "" }] }
  ),
  view(
    "ToggleButton",
    "toggle-controlled-keyboard",
    `<ToggleButton id="probe" value="mute" selected={on} onChange={() => set(!on)}>Mute</ToggleButton>`,
    (node) => node.getAttribute("aria-pressed")!,
    ["false", "true", "false"],
    {
      imports: ["useState"],
      setup: "const [on,set] = useState(false);",
      steps: [{ press: "#probe", key: "Space" }, { key: "Enter" }]
    }
  ),
  view(
    "ToggleButtonGroup",
    "multiple-toggle-independent",
    `<ToggleButtonGroup id="probe" value={items} onChange={(_event,value) => set(value)}><ToggleButton value="a">A</ToggleButton><ToggleButton value="b">B</ToggleButton></ToggleButtonGroup>`,
    (node) =>
      Array.from(
        node.querySelectorAll('[aria-pressed="true"]'),
        (item) => item.textContent
      ).join(""),
    ["A", "AB", "B"],
    {
      imports: ["useState"],
      setup: 'const [items,set] = useState(["a"]);',
      steps: ["#probe button:last-child", "#probe button:first-child"]
    }
  )
];
