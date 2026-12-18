import { view, tag } from "./probe.ts";

export const navigation = [
  view(
    "MobileStepper",
    "mobile-step-wrap",
    `<MobileStepper id="probe" position="static" variant="text" steps={3} activeStep={index}
      backButton={<button id="previous" onClick={() => select((index + 2) % 3)}>Back</button>}
      nextButton={<button id="next" onClick={() => select((index + 1) % 3)}>Next</button>}/>`,
    (node) => node.textContent!.replace(/\s/g, ""),
    ["Back1/3Next", "Back3/3Next", "Back1/3Next", "Back2/3Next"],
    {
      setup: "const [index,select] = useState(0);",
      imports: ["useState"],
      steps: ["#previous", "#next", "#next"]
    }
  ),
  view(
    "BottomNavigation",
    "bottom-navigation-change",
    `<div><BottomNavigation value={choice} onChange={(_event:any,n:number)=>set(n)}><BottomNavigationAction label="Home"/><BottomNavigationAction label="Mail"/></BottomNavigation><p id="probe">{choice}</p></div>`,
    undefined,
    ["0", "1"],
    {
      setup: "const [choice,set]=useState(0);",
      imports: ["useState"],
      steps: ["button:last-child"]
    }
  ),
  view(
    "BottomNavigationAction",
    "navigation-action-link",
    `<BottomNavigationAction id="probe" href="/about" label="About" showLabel/>`,
    (node) => [node.tagName, node.getAttribute("href"), node.textContent].join("/"),
    "A//about/About"
  ),
  view(
    "MobileStepper",
    "mobile-step-count",
    `<MobileStepper id="probe" position="static" variant="text" steps={5} activeStep={2} backButton={<button>Back</button>} nextButton={<button>Next</button>}/>`,
    (node) => node.textContent!.replace(/\s/g, ""),
    "Back3/5Next"
  ),
  view(
    "Pagination",
    "pagination-selected-page",
    `<Pagination id="probe" count={4} defaultPage={2}/>`,
    (node) => node.querySelector('[aria-current="page"]')!.textContent!,
    ["2", "3"],
    { steps: ['#probe button[aria-label="Go to next page"]'] }
  ),
  view(
    "PaginationItem",
    "page-item-label",
    `<PaginationItem id="probe" page={7} disabled/>`,
    (node) => [node.tagName, node.matches(":disabled"), node.textContent].join("/"),
    "BUTTON/true/7"
  ),
  view(
    "SpeedDial",
    "speed-dial-expand",
    `<SpeedDial id="probe" ariaLabel="Actions" icon={<SpeedDialIcon />}><SpeedDialAction title="Send" icon={<span>S</span>} /></SpeedDial>`,
    (node) => node.querySelector("button")!.getAttribute("aria-expanded")!,
    ["false", "true"],
    { steps: [{ hover: "#probe button[aria-expanded]" }] }
  ),
  view(
    "SpeedDialAction",
    "speed-dial-action-name",
    `<SpeedDial open ariaLabel="Options"><SpeedDialAction icon={<span>A</span>} slotProps={{tooltip:{title:"Archive"}}} /></SpeedDial>`,
    (node) => [node.getAttribute("aria-label"), node.textContent].join("/"),
    "Archive/A",
    { selector: '[role="menuitem"]' }
  ),
  view(
    "SpeedDialIcon",
    "speed-dial-custom-icons",
    `<SpeedDialIcon id="probe" icon={<b>Add</b>} openIcon={<i>Close</i>} open />`,
    (node) =>
      [node.querySelector("b")?.textContent, node.querySelector("i")?.textContent].join(
        "/"
      ),
    "Add/Close"
  ),
  view(
    "Step",
    "step-completed",
    `<Stepper activeStep={1}><Step id="probe"><StepLabel>Done</StepLabel></Step><Step><StepLabel>Next</StepLabel></Step></Stepper>`,
    (node) => [node.querySelector("svg path") !== null, node.textContent].join("/"),
    "true/Done"
  ),
  view(
    "StepButton",
    "disabled-step-button",
    `<Stepper activeStep={0}><Step><StepButton>One</StepButton></Step><Step><StepButton id="probe">Two</StepButton></Step></Stepper>`,
    (node) => [node.tagName, node.matches(":disabled"), node.textContent].join("/"),
    "BUTTON/true/2Two"
  ),
  view(
    "StepConnector",
    "vertical-connector",
    `<Stepper orientation="vertical" connector={<StepConnector id="probe"/>}><Step/><Step/></Stepper>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node.firstElementChild!).borderLeftStyle,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node.firstElementChild!).minHeight
      ].join("/"),
    "solid/24px"
  ),
  view(
    "StepContent",
    "collapse-inactive-step",
    `<Stepper orientation="vertical"><Step><StepContent id="probe">First</StepContent></Step><Step><StepContent id="other">Second</StepContent></Step></Stepper>`,
    (node) =>
      [node.textContent, document.querySelector("#other")?.textContent].join("/"),
    "First/"
  ),
  view(
    "StepIcon",
    "step-number",
    `<StepIcon id="probe" icon={4} />`,
    (node) => [node.tagName, node.querySelector("text")?.textContent].join("/"),
    "svg/4"
  ),
  view(
    "StepLabel",
    "optional-step-note",
    `<StepLabel id="probe" optional={<span>Optional</span>}>Address</StepLabel>`,
    undefined,
    "AddressOptional"
  ),
  view(
    "Stepper",
    "stepper-orientation",
    `<Stepper id="probe" orientation="vertical"><Step><StepLabel>A</StepLabel></Step><Step><StepLabel>B</StepLabel></Step></Stepper>`,
    (node) => [((globalThis as any).ziranStyle ?? getComputedStyle)(node).flexDirection, node.textContent].join("/"),
    "column/1A2B"
  ),
  view(
    "Tab",
    "selected-tab",
    `<Tabs value="b"><Tab label="A" value="a"/><Tab id="probe" label="B" value="b"/></Tabs>`,
    (node) =>
      [
        node.getAttribute("role"),
        node.getAttribute("aria-selected"),
        node.tabIndex,
        node.textContent
      ].join("/"),
    "tab/true/0/B"
  ),
  view(
    "Tabs",
    "tabs-switch-value",
    `<Tabs id="probe" value={v} onChange={(_e:any,n:number)=>set(n)}><Tab label="One"/><Tab label="Two"/></Tabs>`,
    (node) => node.querySelector('[role="tab"][aria-selected="true"]')!.textContent!,
    ["One", "Two"],
    {
      setup: "const [v,set]=useState(0);",
      imports: ["useState"],
      steps: ['#probe [role="tab"]:last-child']
    }
  ),
  view(
    "TabScrollButton",
    "horizontal-scroll-control",
    `<TabScrollButton id="probe" orientation="horizontal" direction="left" disabled/>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).opacity,
        node.querySelectorAll("svg").length,
        node.offsetWidth
      ].join("/"),
    "0/1/40"
  ),
  view(
    "Table",
    "labelled-grid",
    `<Table id="probe" aria-label="Items"><caption>Rows</caption></Table>`,
    (node) =>
      [
        node.tagName,
        node.getAttribute("aria-label"),
        node.querySelector("caption")?.textContent
      ].join("/"),
    "TABLE/Items/Rows"
  ),
  ...[
    ["TableBody", "TBODY"],
    ["TableHead", "THEAD"],
    ["TableFooter", "TFOOT"]
  ].map(([feature, name]) =>
    view(
      feature,
      feature.toLowerCase() + "-cell-context",
      `<Table><${feature} id="probe"><TableRow><TableCell>Total</TableCell></TableRow></${feature}></Table>`,
      (node) =>
        [
          node.tagName,
          node.querySelector("tr")?.firstElementChild?.tagName,
          node.textContent
        ].join("/"),
      `${name}/${name === "THEAD" ? "TH" : "TD"}/Total`
    )
  ),
  view(
    "TableCell",
    "column-sort-and-align",
    `<Table><TableHead><TableRow><TableCell id="probe" align="right" sortDirection="desc">Price</TableCell></TableRow></TableHead></Table>`,
    (node) =>
      [
        node.tagName,
        node.getAttribute("scope"),
        node.getAttribute("aria-sort"),
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).textAlign
      ].join("/"),
    "TH/col/descending/right"
  ),
  view(
    "TableContainer",
    "table-scroll",
    `<TableContainer id="probe"><Table/></TableContainer>`,
    (node) =>
      [((globalThis as any).ziranStyle ?? getComputedStyle)(node).overflowX, node.querySelector("table") !== null].join(
        "/"
      ),
    "auto/true"
  ),
  view(
    "TablePagination",
    "table-page-range",
    `<TablePagination id="probe" component="div" count={23} page={2} rowsPerPage={10} onPageChange={()=>{}} />`,
    (node) =>
      [
        node.textContent?.includes("21–23 of 23"),
        node.querySelector("button:last-child")?.matches(":disabled")
      ].join("/"),
    "true/true"
  ),
  view(
    "TablePaginationActions",
    "page-buttons-at-start",
    `<TablePaginationActions id="probe" page={0} rowsPerPage={10} count={32} getItemAriaLabel={(type:string)=>type} onPageChange={()=>{}} />`,
    (node) =>
      Array.from(
        node.querySelectorAll("button"),
        (b) => b.getAttribute("aria-label") + ":" + b.disabled
      ).join("/"),
    "previous:true/next:false"
  ),
  view(
    "TableRow",
    "row-structure",
    `<Table><TableBody><TableRow id="probe"><TableCell>A</TableCell><TableCell>B</TableCell></TableRow></TableBody></Table>`,
    tag,
    "TR/AB"
  ),
  view(
    "TableSortLabel",
    "active-sort-indicator",
    `<TableSortLabel id="probe" active direction="desc" hideSortIcon>Size</TableSortLabel>`,
    (node) =>
      [
        node.getAttribute("role"),
        node.querySelectorAll("svg").length,
        node.textContent
      ].join("/"),
    "button/1/Size"
  )
];
