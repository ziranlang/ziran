import { view, checked } from "./probe.ts";

export const forms = [
  view(
    "Autocomplete",
    "autocomplete-suggestions",
    `<Autocomplete id="city" options={["Paris","Porto","Rome"]} renderInput={params=><TextField {...params} label="City"/>} />`,
    (node) =>
      Array.from(node.querySelectorAll('[role="option"]'), (o) => o.textContent).join(
        ","
      ),
    ["", "Paris,Porto"],
    {
      selector: "body",
      steps: [{ fill: "#city", value: "P" }],
      ready: ["#city", '[role="option"]:first-child']
    }
  ),
  view(
    "Checkbox",
    "checkbox-toggle",
    `<Checkbox id="probe" defaultChecked />`,
    (node) => String((node as HTMLInputElement).checked),
    ["true", "false"],
    { steps: ["#probe"] }
  ),
  ...["CircularProgress", "LinearProgress"].map((feature) =>
    view(
      feature,
      feature === "CircularProgress" ? "circular-determinate" : "linear-determinate",
      `<${feature} id="probe" variant="determinate" value={37} />`,
      (node) =>
        [
          node.getAttribute("role"),
          node.getAttribute("aria-valuenow"),
          Boolean(node.querySelector("svg circle"))
        ].join("/"),
      feature === "CircularProgress" ? "progressbar/37/true" : "progressbar/37/false"
    )
  ),
  ...["FilledInput", "Input", "InputBase", "OutlinedInput"].map((feature) =>
    view(
      feature,
      feature.toLowerCase() + "-input-props",
      `<${feature} id="probe" name="city" defaultValue="Paris" required />`,
      (node) => {
        const input = node as HTMLInputElement;
        return [
          input.tagName,
          input.required,
          input.name,
          input.value,
          Boolean(input.parentElement?.querySelector("fieldset"))
        ].join("/");
      },
      [
        "INPUT/true/city/Paris/" + (feature === "OutlinedInput"),
        "INPUT/true/city/Lima/" + (feature === "OutlinedInput")
      ],
      { steps: [{ fill: "#probe", value: "Lima" }] }
    )
  ),
  view(
    "FormControl",
    "form-context",
    `<FormControl id="probe" error disabled required><Input /></FormControl>`,
    (node) => {
      const input = node.querySelector("input")!;
      return [input.disabled, input.required, input.getAttribute("aria-invalid")].join(
        "/"
      );
    },
    "true/true/true"
  ),
  view(
    "FormControlLabel",
    "activate-by-label",
    `<FormControlLabel id="probe" label="Allow" control={<Checkbox />}/>`,
    checked,
    ["checkbox/false/false", "checkbox/true/false"],
    { steps: ["#probe"] }
  ),
  view(
    "FormGroup",
    "form-row",
    `<FormGroup id="probe" row><input/><input/></FormGroup>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).display,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).flexDirection,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).flexWrap
      ].join("/"),
    "flex/row/wrap"
  ),
  view(
    "FormHelperText",
    "error-helper",
    `<FormHelperText id="probe" error>Missing</FormHelperText>`,
    (node) => [node.tagName, node.textContent, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).color].join("/"),
    "P/Missing/rgb(211, 47, 47)"
  ),
  view(
    "FormLabel",
    "required-asterisk",
    `<FormLabel id="probe" required htmlFor="name">Name</FormLabel>`,
    (node) =>
      [
        node.tagName,
        node.getAttribute("for"),
        node.textContent?.trim().endsWith("*")
      ].join("/"),
    "LABEL/name/true"
  ),
  view(
    "InputAdornment",
    "adornment-end",
    `<InputAdornment id="probe" position="end" disablePointerEvents>kg</InputAdornment>`,
    (node) =>
      [
        node.textContent,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).pointerEvents,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).marginLeft
      ].join("/"),
    "kg/none/8px"
  ),
  view(
    "InputLabel",
    "shrunken-input-label",
    `<InputLabel id="probe" shrink htmlFor="name">Name</InputLabel>`,
    (node) =>
      [node.tagName, node.getAttribute("for"), node.getAttribute("data-shrink")].join(
        "/"
      ),
    "LABEL/name/true"
  ),
  view(
    "NativeSelect",
    "native-select-value",
    `<div id="probe"><NativeSelect defaultValue="b"><option value="a">A</option><option value="b">B</option></NativeSelect></div>`,
    (node) =>
      [
        node.querySelector("select")?.value,
        node.querySelector("option:checked")?.textContent
      ].join("/"),
    "b/B"
  ),
  view(
    "Radio",
    "select-radio",
    `<div id="probe"><Radio name="answer" /></div>`,
    checked,
    ["radio/false/false", "radio/true/false"],
    { steps: ["#probe input"] }
  ),
  view(
    "RadioGroup",
    "radio-exclusive-value",
    `<RadioGroup id="probe" defaultValue="a" name="choice"><Radio value="a"/><Radio value="b"/></RadioGroup>`,
    (node) =>
      [
        node.getAttribute("role"),
        node.querySelectorAll(":checked").length,
        node.querySelector<HTMLInputElement>(":checked")?.value
      ].join("/"),
    ["radiogroup/1/a", "radiogroup/1/b"],
    { steps: ['input[value="b"]'] }
  ),
  view(
    "Rating",
    "readonly-rating-label",
    `<Rating id="probe" readOnly value={3} max={4} />`,
    (node) =>
      [
        node.getAttribute("role"),
        node.getAttribute("aria-label"),
        node.querySelectorAll("svg").length
      ].join("/"),
    "img/3 Stars/4"
  ),
  view(
    "Select",
    "selected-menu-label",
    `<div id="probe"><Select value="b"><MenuItem value="a">Alpha</MenuItem><MenuItem value="b">Beta</MenuItem></Select></div>`,
    (node) =>
      [
        node.querySelector('[role="combobox"]')?.textContent,
        node.querySelector<HTMLInputElement>("input")?.value
      ].join("/"),
    "Beta/b"
  ),
  view(
    "Slider",
    "slider-key-step",
    `<Slider id="probe" defaultValue={10} step={5} min={5} max={20}/>`,
    (node) => {
      const slider = node.querySelector("input")!;
      return [slider.min, slider.max, slider.value].join("/");
    },
    ["5/20/10", "5/20/15"],
    { steps: [{ press: "#probe input", key: "ArrowRight" }] }
  ),
  view(
    "Switch",
    "switch-toggle",
    `<div id="probe"><Switch defaultChecked /></div>`,
    checked,
    ["checkbox/true/false", "checkbox/false/false"],
    { steps: ["#probe input"] }
  ),
  view(
    "TextareaAutosize",
    "textarea-grow",
    `<TextareaAutosize id="probe" minRows={2} maxRows={4} style={{lineHeight:"20px",padding:0,border:0}} />`,
    (node) => String(node.clientHeight),
    ["40", "80"],
    { steps: [{ fill: "#probe", value: "one\ntwo\nthree\nfour\nfive" }] }
  ),
  view(
    "ToggleButton",
    "toggle-pressed",
    `<ToggleButton id="probe" value="x" selected>Bold</ToggleButton>`,
    (node) =>
      [node.tagName, node.getAttribute("aria-pressed"), node.textContent].join("/"),
    "BUTTON/true/Bold"
  ),
  view(
    "ToggleButtonGroup",
    "exclusive-toggle",
    `<ToggleButtonGroup id="probe" exclusive value={v} onChange={(_e:any,value:string)=>set(value)}><ToggleButton value="a">A</ToggleButton><ToggleButton value="b">B</ToggleButton></ToggleButtonGroup>`,
    (node) =>
      Array.from(node.querySelectorAll("button"), (b) =>
        b.getAttribute("aria-pressed")
      ).join("/"),
    ["true/false", "false/true"],
    {
      imports: ["useState"],
      setup: 'const [v,set]=useState("a");',
      steps: ["#probe button:last-child"]
    }
  )
];
