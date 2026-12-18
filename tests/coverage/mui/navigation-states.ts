import { view } from "./probe.ts";

export const navigationStates = [
  view(
    "BottomNavigation",
    "named-bottom-navigation-values",
    `<div><BottomNavigation value={tab} onChange={(_event, name) => set(name)}><BottomNavigationAction value="inbox" label="Inbox"/><BottomNavigationAction value="sent" label="Sent"/></BottomNavigation><output id="probe">{tab}</output></div>`,
    undefined,
    ["inbox", "sent", "inbox"],
    {
      imports: ["useState"],
      setup: 'const [tab,set] = useState("inbox");',
      steps: ["button:last-child", "button:first-child"]
    }
  ),
  view(
    "BottomNavigationAction",
    "disabled-navigation-no-tab-stop",
    `<BottomNavigation><BottomNavigationAction id="probe" label="Hidden" disabled/><BottomNavigationAction id="next" label="Next"/></BottomNavigation>`,
    (node) => [node.matches(":disabled"), document.activeElement?.id].join("/"),
    ["true/", "true/next"],
    { steps: [{ key: "Tab" }] }
  ),
  view(
    "Pagination",
    "pagination-first-and-last-boundaries",
    `<Pagination id="probe" count={12} showFirstButton showLastButton />`,
    (node) =>
      [
        node.querySelector('[aria-current="page"]')?.textContent,
        node.querySelector("button")?.disabled,
        Array.from(node.querySelectorAll("button")).at(-1)?.disabled
      ].join("/"),
    ["1/true/false", "12/false/true", "1/true/false"],
    {
      steps: [
        'button[aria-label="Go to last page"]',
        'button[aria-label="Go to first page"]'
      ]
    }
  ),
  view(
    "PaginationItem",
    "noninteractive-ellipsis",
    `<div id="probe"><PaginationItem type="start-ellipsis" /></div>`,
    (node) => [node.tagName, node.tabIndex, node.textContent].join("/"),
    "DIV/-1/…",
    { selector: "#probe > *" }
  ),
  view(
    "SpeedDial",
    "speed-dial-escape",
    `<SpeedDial id="probe" ariaLabel="Create" open={visible} onClose={() => show(false)} icon={<SpeedDialIcon/>}><SpeedDialAction icon={<span>A</span>} /></SpeedDial>`,
    (node) => node.querySelector("button")!.getAttribute("aria-expanded")!,
    ["true", "false"],
    {
      imports: ["useState"],
      setup: "const [visible,show] = useState(true);",
      steps: [{ press: "#probe button[aria-expanded]", key: "Escape" }]
    }
  ),
  view(
    "SpeedDialAction",
    "disabled-speed-dial-action",
    `<SpeedDial open ariaLabel="Share"><SpeedDialAction disabled icon={<b>Mail</b>} /></SpeedDial>`,
    (node) => [node.matches(":disabled"), node.tabIndex].join("/"),
    "true/-1",
    { selector: '[role="menuitem"]' }
  ),
  view(
    "SpeedDialIcon",
    "speed-dial-default-icon",
    `<SpeedDialIcon id="probe"/>`,
    (node) =>
      [
        node.querySelectorAll("svg").length,
        node.querySelector("svg")?.getAttribute("aria-hidden")
      ].join("/"),
    "1/true"
  ),
  view(
    "Step",
    "explicit-incomplete-step",
    `<Stepper activeStep={1}><Step id="probe" completed={false}><StepLabel>Draft</StepLabel></Step><Step/></Stepper>`,
    (node) => [node.querySelector("svg text")?.textContent, node.textContent].join("/"),
    "1/1Draft"
  ),
  view(
    "StepButton",
    "non-linear-step-navigation",
    `<Stepper nonLinear activeStep={n}><Step><StepButton onClick={() => go(0)}>A</StepButton></Step><Step><StepButton id="probe" onClick={() => go(1)}>B</StepButton></Step></Stepper>`,
    (node) => [node.matches(":disabled"), node.getAttribute("aria-selected")].join("/"),
    ["false/false", "false/true"],
    { imports: ["useState"], setup: "const [n,go] = useState(0);", steps: ["#probe"] }
  ),
  view(
    "StepConnector",
    "horizontal-connector-line",
    `<Stepper connector={<StepConnector id="probe"/>}><Step/><Step/></Stepper>`,
    (node) => ((globalThis as any).ziranStyle ?? getComputedStyle)(node.firstElementChild!).borderTopStyle,
    "solid"
  ),
  view(
    "StepContent",
    "expanded-inactive-content",
    `<Stepper orientation="vertical" activeStep={0}><Step/><Step expanded><StepContent id="probe">Review</StepContent></Step></Stepper>`,
    (node) => [node.textContent, node.getBoundingClientRect().height > 0].join("/"),
    "Review/true"
  ),
  view(
    "StepIcon",
    "error-replaces-step-number",
    `<StepIcon id="probe" icon={3} error />`,
    (node) =>
      [node.querySelectorAll("text").length, node.querySelectorAll("path").length].join(
        "/"
      ),
    "0/1"
  ),
  view(
    "StepLabel",
    "explicit-custom-step-icon",
    `<StepLabel id="probe" icon={<b>!</b>}>Retry</StepLabel>`,
    (node) => [node.querySelector("b")?.textContent, node.textContent].join("/"),
    "!/!Retry"
  ),
  view(
    "Stepper",
    "connector-suppressed",
    `<Stepper id="probe" connector={null}><Step><StepLabel>One</StepLabel></Step><Step><StepLabel>Two</StepLabel></Step></Stepper>`,
    (node) => [node.childElementCount, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).flexDirection].join("/"),
    "2/row"
  ),
  view(
    "Tab",
    "disabled-tab-selection",
    `<Tabs value={0}><Tab label="Open"/><Tab id="probe" label="Closed" disabled /></Tabs>`,
    (node) =>
      [
        node.matches(":disabled"),
        node.tabIndex,
        node.getAttribute("aria-selected")
      ].join("/"),
    "true/-1/false"
  ),
  view(
    "TabScrollButton",
    "vertical-scroll-control",
    `<TabScrollButton id="probe" direction="right" orientation="vertical" />`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).opacity,
        node.offsetHeight,
        node.getAttribute("aria-disabled")
      ].join("/"),
    "0.8/40/"
  ),
  view(
    "Table",
    "sticky-header-table",
    `<Table id="probe" stickyHeader><TableHead><TableRow><TableCell>Title</TableCell></TableRow></TableHead></Table>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).borderCollapse,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node.querySelector("th")!).position
      ].join("/"),
    "separate/sticky"
  ),
  ...["TableHead", "TableBody", "TableFooter"].map((feature) =>
    view(
      feature,
      `${feature.toLowerCase()}-custom-rowgroup`,
      `<Table component="div"><${feature} component="div" id="probe"><TableRow component="div"><TableCell component="div">Total</TableCell></TableRow></${feature}></Table>`,
      (node) =>
        [node.tagName, node.getAttribute("role"), ((globalThis as any).ziranStyle ?? getComputedStyle)(node).display].join(
          "/"
        ),
      "DIV/rowgroup/" +
        (feature === "TableHead"
          ? "table-header-group"
          : feature === "TableBody"
            ? "table-row-group"
            : "table-footer-group")
    )
  ),
  view(
    "TableCell",
    "row-header-and-column-span",
    `<Table><TableBody><TableRow><TableCell id="probe" component="th" scope="row" colSpan={2}>Total</TableCell></TableRow></TableBody></Table>`,
    (node) =>
      [
        node.tagName,
        node.getAttribute("scope"),
        (node as HTMLTableCellElement).colSpan
      ].join("/"),
    "TH/row/2"
  ),
  view(
    "TableContainer",
    "scroll-wide-table",
    `<TableContainer id="probe" style={{width:"180px"}}><Table style={{minWidth:"540px"}}><TableBody><TableRow><TableCell>Name</TableCell></TableRow></TableBody></Table></TableContainer>`,
    (node) =>
      [node.clientWidth, node.scrollWidth, node.scrollWidth > node.clientWidth].join(
        "/"
      ),
    "180/540/true"
  ),
  view(
    "TablePagination",
    "unknown-total-next-page",
    `<TablePagination component="div" id="probe" count={-1} page={p} rowsPerPage={10} rowsPerPageOptions={[10]} onPageChange={(_event,page) => go(page)} />`,
    (node) => node.textContent!.match(/\d+–\d+ of more than \d+/)?.[0] ?? "missing",
    ["1–10 of more than 10", "11–20 of more than 20"],
    {
      imports: ["useState"],
      setup: "const [p,go] = useState(0);",
      steps: ['button[aria-label="Go to next page"]']
    }
  ),
  view(
    "TablePaginationActions",
    "navigate-last-partial-page",
    `<TablePaginationActions id="probe" page={p} rowsPerPage={10} count={21} showLastButton getItemAriaLabel={type => type} onPageChange={(_event,page) => go(page)} />`,
    (node) =>
      Array.from(node.querySelectorAll("button:disabled"), (button) =>
        button.getAttribute("aria-label")
      ).join("/"),
    ["previous", "next/last"],
    {
      imports: ["useState"],
      setup: "const [p,go] = useState(0);",
      steps: ['button[aria-label="last"]']
    }
  ),
  view(
    "TableRow",
    "row-click-selection",
    `<Table><TableBody><TableRow selected={on} id="probe" aria-selected={on} onClick={() => set(!on)}><TableCell>Item</TableCell></TableRow></TableBody></Table>`,
    (node) => node.getAttribute("aria-selected")!,
    ["false", "true", "false"],
    {
      imports: ["useState"],
      setup: "const [on,set] = useState(false);",
      steps: ["#probe td", "#probe td"]
    }
  ),
  view(
    "TableSortLabel",
    "inactive-sort-indicator-hidden",
    `<TableSortLabel id="probe" hideSortIcon>Name</TableSortLabel>`,
    (node) => [node.tabIndex, node.querySelectorAll("svg").length].join("/"),
    "0/0"
  )
];
