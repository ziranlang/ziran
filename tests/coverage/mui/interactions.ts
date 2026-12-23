import { view } from "./probe.ts";

// Use the keyboard on the currently focused control. Targeting each key at a
// locator would silently move focus back when a rerender loses it.
const keys = (...names: string[]) => names.map((key) => ({ key }));

export const interactions = [
  view(
    "Tabs",
    "tabs-manual-keyboard-activation",
    `<Tabs id="probe" value={tab} onChange={(_event, value) => setTab(value)}>
      <Tab label="One" /><Tab label="Two" disabled /><Tab label="Three" />
    </Tabs>`,
    (node) =>
      [
        document.activeElement?.getAttribute("role") === "tab"
          ? document.activeElement.textContent
          : "none",
        node.querySelector('[aria-selected="true"]')?.textContent
      ].join("/"),
    ["none/One", "One/One", "Three/One", "Three/Three", "One/Three", "One/One"],
    {
      imports: ["useState"],
      setup: "const [tab, setTab] = useState(0);",
      steps: keys("Tab", "ArrowRight", "Enter", "Home", "Space")
    }
  ),
  view(
    "RadioGroup",
    "radio-arrows-skip-disabled-and-wrap",
    `<RadioGroup id="probe" name="speed" defaultValue="slow">
      <Radio value="slow" /><Radio value="rush" disabled /><Radio value="fast" />
    </RadioGroup>`,
    (node) =>
      [
        node.querySelector<HTMLInputElement>(":focus")?.value,
        node.querySelector<HTMLInputElement>(":checked")?.value
      ].join("/"),
    ["/slow", "slow/slow", "fast/fast", "slow/slow", "fast/fast"],
    { steps: keys("Tab", "ArrowDown", "ArrowDown", "ArrowUp") }
  ),
  view(
    "Checkbox",
    "checkbox-space-and-disabled-tab-order",
    `<div id="probe"><Checkbox id="first" checked={on} onChange={(_event, value) => setOn(value)} />
      <Checkbox disabled id="skip" /><Button id="send">{on ? "Send" : "Wait"}</Button></div>`,
    (node) =>
      [
        document.activeElement?.id,
        node.querySelector<HTMLInputElement>("input")?.checked,
        node.querySelector("button")?.textContent
      ].join("/"),
    [
      "/false/Wait",
      "first/false/Wait",
      "first/true/Send",
      "send/true/Send",
      "first/true/Send",
      "first/false/Wait"
    ],
    {
      imports: ["useState"],
      setup: "const [on, setOn] = useState(false);",
      steps: keys("Tab", "Space", "Tab", "Shift+Tab", "Space")
    }
  ),
  view(
    "TextField",
    "required-email-invalid-then-enter",
    `<form id="probe" onSubmit={event => { event.preventDefault(); submit(count + 1); }}>
      <TextField id="email" label="Email" type="email" name="email" required />
      <Button id="send" type="submit">Send</Button><output>{count}</output>
    </form>`,
    (node) => {
      const field = node.querySelector("input")!;
      return [
        field.validity.valueMissing,
        field.validity.typeMismatch,
        node.querySelector("output")?.textContent,
        field === document.activeElement
      ].join("/");
    },
    [
      "true/false/0/false",
      "true/false/0/true",
      "false/true/0/true",
      "false/true/0/true",
      "false/false/0/true",
      "false/false/1/true"
    ],
    {
      imports: ["useState"],
      setup: "const [count, submit] = useState(0);",
      steps: [
        "#send",
        { fill: "#email", value: "incomplete" },
        { key: "Enter" },
        { fill: "#email", value: "test@ziran-lang.org" },
        { key: "Enter" }
      ]
    }
  ),
  view(
    "TextField",
    "custom-error-description-and-recovery",
    `<div id="probe"><TextField id="nickname" label="Nickname" value={name}
      error={name.length < 3} helperText={name.length < 3 ? "Too short" : "Available"}
      onChange={event => setName(event.target.value)} /></div>`,
    (node) => {
      const input = node.querySelector("input")!;
      const helper = document.getElementById(
        input.getAttribute("aria-describedby") ?? ""
      );
      return [
        input.value,
        input.getAttribute("aria-invalid"),
        helper?.textContent
      ].join("/");
    },
    ["Mira/false/Available", "Mi/true/Too short", "Mia/false/Available"],
    {
      imports: ["useState"],
      setup: 'const [name, setName] = useState("Mira");',
      steps: [
        { fill: "#nickname", value: "Mi" },
        { fill: "#nickname", value: "Mia" }
      ]
    }
  ),
  view(
    "Autocomplete",
    "autocomplete-highlight-cancel-reopen-commit",
    `<Autocomplete id="city" options={["Paris", "Porto", "Rome"]}
      renderInput={params => <TextField {...params} label="City" />} />`,
    (node) => {
      const input = node.querySelector<HTMLInputElement>("#city")!;
      const active = document.getElementById(
        input.getAttribute("aria-activedescendant") ?? ""
      );
      return [
        input.value,
        input.getAttribute("aria-expanded"),
        active?.textContent,
        input === document.activeElement
      ].join("/");
    },
    [
      "/false//false",
      "P/true//true",
      "P/true/Paris/true",
      "P/false//true",
      "P/true//true",
      "P/true/Paris/true",
      "P/true/Porto/true",
      "Porto/false//true"
    ],
    {
      selector: "body",
      ready: ["#city", '[role="listbox"]'],
      steps: [
        { fill: "#city", value: "P" },
        ...keys("ArrowDown", "Escape", "ArrowDown", "ArrowDown", "ArrowDown", "Enter")
      ]
    }
  ),
  view(
    "Dialog",
    "dialog-trap-escape-and-return-focus",
    `<div><Button id="open" onClick={() => show(true)}>Edit</Button>
      <Dialog open={open} transitionDuration={0} aria-labelledby="title"
        onClose={(_event, value) => { reason(value); show(false); }}>
        <DialogTitle id="title">Edit</DialogTitle>
        <DialogActions><Button id="cancel" autoFocus>Cancel</Button><Button id="save">Save</Button></DialogActions>
      </Dialog><span id="reason">{closed}</span></div>`,
    (node) =>
      [
        document.activeElement?.id,
        Boolean(node.querySelector('[role="dialog"]')),
        node.querySelector("#reason")?.textContent
      ].join("/"),
    [
      "/false/",
      "open/false/",
      "cancel/true/",
      "save/true/",
      "cancel/true/",
      "save/true/",
      "open/false/escapeKeyDown"
    ],
    {
      selector: "body",
      imports: ["useState"],
      setup:
        'const [open, show] = useState(false); const [closed, reason] = useState("");',
      steps: keys("Tab", "Enter", "Tab", "Tab", "Shift+Tab", "Escape"),
      ready: ["#open", "", "#cancel"],
      detached: ["", "", "", "", "", "", '[role="dialog"]']
    }
  ),
  // Inside, Escape and beside: an app keeps its window open by the reason.
  ...[
    ["Dialog", "<DialogContent id='inside'>Text</DialogContent>"],
    ["Modal", "<div id='inside' style={{ width: 100, height: 40 }}>Text</div>"],
    ["Drawer", "<div id='inside' style={{ width: 100, height: 40 }}>Text</div>"]
  ].map(([name, content]) =>
    view(
      name,
      `${name.toLowerCase()}-close-reasons`,
      `<div><span id="reason">{told}</span>
        <${name} open onClose={(_event, reason) => tell(old => old + reason + " ")}>
          ${content}</${name}></div>`,
      (node) => node.querySelector("#reason")!.textContent!.trim(),
      ["", "", "escapeKeyDown", "escapeKeyDown backdropClick"],
      {
        selector: "body",
        imports: ["useState"],
        setup: 'const [told, tell] = useState("");',
        ready: ["#inside"],
        steps: ["#inside", ...keys("Escape"), { at: [700, 560] }]
      }
    )
  ),
  view(
    "MenuList",
    "menu-home-end-wrap-and-typeahead",
    `<MenuList id="probe" autoFocusItem><MenuItem>Archive</MenuItem><MenuItem disabled>Copy</MenuItem>
      <MenuItem>Move</MenuItem><MenuItem>Print</MenuItem></MenuList>`,
    (node) => node.querySelector(":focus")?.textContent ?? "none",
    ["Archive", "Print", "Archive", "Print", "Archive", "Move"],
    { steps: keys("End", "ArrowDown", "ArrowUp", "Home", "m") }
  ),
  view(
    "Accordion",
    "accordion-keyboard-expanded-and-collapse",
    `<Accordion id="probe"><AccordionSummary id="heading" aria-controls="details">Details</AccordionSummary>
      <AccordionDetails>More information</AccordionDetails></Accordion>`,
    (node) =>
      [
        document.activeElement?.id,
        node.querySelector("button")?.getAttribute("aria-expanded"),
        node.querySelector('[role="region"]')?.getAttribute("aria-labelledby")
      ].join("/"),
    [
      "/false/heading",
      "heading/false/heading",
      "heading/true/heading",
      "heading/false/heading"
    ],
    { steps: keys("Tab", "Enter", "Space") }
  )
];
