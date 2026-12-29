import { view, tag } from "./probe.ts";

export const overlayStates = [
  ...["Fade", "Grow", "Slide", "Zoom", "Collapse"].map((feature) =>
    view(
      feature,
      `${feature.toLowerCase()}-mount-and-unmount`,
      `<div id="probe"><button id="action" onClick={() => set(!open)}>Toggle</button>
      <${feature} in={open} timeout={0} mountOnEnter unmountOnExit><div id="panel">Ready</div></${feature}></div>`,
      (node) => node.querySelector("#panel")?.textContent ?? "absent",
      ["absent", "Ready", "absent"],
      {
        imports: ["useState"],
        setup: "const [open,set] = useState(false);",
        steps: ["#action", "#action"],
        ready: ["#action", "#panel"],
        detached: ["", "", "#panel"]
      }
    )
  ),
  view(
    "Backdrop",
    "backdrop-click-dismiss",
    `<div><Backdrop open={open} id="layer" onClick={() => set(false)}/><output id="probe">{open ? "busy" : "closed"}</output></div>`,
    undefined,
    ["busy", "closed"],
    {
      imports: ["useState"],
      setup: "const [open,set] = useState(true);",
      steps: ["#layer"]
    }
  ),
  view(
    "ClickAwayListener",
    "disabled-mouse-listener",
    `<div><ClickAwayListener mouseEvent={false} onClickAway={() => set(n + 1)}><button id="probe">{n}</button></ClickAwayListener><button id="outside">Outside</button></div>`,
    undefined,
    ["0", "0"],
    {
      imports: ["useState"],
      setup: "const [n,set] = useState(0);",
      steps: ["#outside"]
    }
  ),
  view(
    "DialogActions",
    "dialog-actions-without-spacing",
    `<DialogActions id="probe" disableSpacing><button>Cancel</button><button>Confirm</button></DialogActions>`,
    (node) =>
      ((globalThis as any).ziranStyle ?? getComputedStyle)(node.lastElementChild!)
        .marginLeft,
    "0px"
  ),
  view(
    "DialogContent",
    "dialog-content-scroll-without-dividers",
    `<DialogContent id="probe">Details</DialogContent>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).overflowY,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).borderTopWidth
      ].join("/"),
    "auto/0px"
  ),
  ...["DialogContentText", "DialogTitle"].map((feature) =>
    view(
      feature,
      `${feature.toLowerCase()}-custom-element`,
      `<${feature} id="probe" component="${feature === "DialogTitle" ? "h3" : "section"}">Details</${feature}>`,
      tag,
      feature === "DialogTitle" ? "H3/Details" : "SECTION/Details"
    )
  ),
  view(
    "Drawer",
    "temporary-drawer-escape-reason",
    `<div><p id="probe">{reason}</p><Drawer open onClose={(_event, name) => set(name)}><button id="action">Done</button></Drawer></div>`,
    undefined,
    ["open", "escapeKeyDown"],
    {
      imports: ["useState"],
      setup: 'const [reason,set] = useState("open");',
      steps: [{ press: "#action", key: "Escape" }]
    }
  ),
  view(
    "Menu",
    "menu-tab-dismissal-reason",
    `<div><p id="probe">{reason}</p><Menu open onClose={(_event, name) => set(name)} anchorReference="anchorPosition" anchorPosition={{top:30,left:20}}><MenuItem>Copy</MenuItem></Menu></div>`,
    undefined,
    ["open", "tabKeyDown"],
    {
      imports: ["useState"],
      setup: 'const [reason,set] = useState("open");',
      steps: [{ key: "Tab" }]
    }
  ),
  view(
    "MenuItem",
    "menu-item-keyboard-activate",
    `<MenuList autoFocusItem><MenuItem id="probe" onClick={() => set(!on)}>{on ? "Unpin" : "Pin"}</MenuItem></MenuList>`,
    undefined,
    ["Pin", "Unpin", "Pin"],
    {
      imports: ["useState"],
      setup: "const [on,set] = useState(false);",
      steps: [{ key: "Enter" }, { key: "Space" }]
    }
  ),
  view(
    "Modal",
    "closed-modal-keeps-hidden-content",
    `<Modal open={false} keepMounted><div id="probe">Draft</div></Modal>`,
    (node) =>
      [
        node.textContent,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).visibility
      ].join("/"),
    "Draft/hidden"
  ),
  view(
    "NoSsr",
    "client-content-updates",
    `<NoSsr><button id="probe" onClick={() => set(n + 1)}>{n}</button></NoSsr>`,
    undefined,
    ["0", "1"],
    { imports: ["useState"], setup: "const [n,set] = useState(0);", steps: ["#probe"] }
  ),
  view(
    "Popover",
    "popover-escape-reason",
    `<div><output id="probe">{reason}</output><Popover open anchorReference="anchorPosition" anchorPosition={{top:60,left:20}} onClose={(_event,name) => set(name)}><button id="close">Actions</button></Popover></div>`,
    undefined,
    ["open", "escapeKeyDown"],
    {
      imports: ["useState"],
      setup: 'const [reason,set] = useState("open");',
      steps: [{ press: "#close", key: "Escape" }]
    }
  ),
  view(
    "Popper",
    "popper-closed-keep-mounted",
    `<Popper open={false} keepMounted id="probe"><span>Draft</span></Popper>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).display,
        node.textContent
      ].join("/"),
    "none/Draft"
  ),
  view(
    "Portal",
    "portal-disable-keeps-parent",
    `<div id="parent"><Portal disablePortal><button id="probe">Local</button></Portal></div>`,
    (node) => node.parentElement!.id,
    "parent"
  ),
  view(
    "Snackbar",
    "snackbar-escape-reason",
    `<div><span id="probe">{reason}</span><Snackbar open message="Updated" onClose={(_event,name) => set(name)}/></div>`,
    undefined,
    ["open", "escapeKeyDown"],
    {
      imports: ["useState"],
      setup: 'const [reason,set] = useState("open");',
      steps: [{ key: "Escape" }]
    }
  ),
  view(
    "SnackbarContent",
    "undo-updates-message",
    `<SnackbarContent id="probe" message={done ? "Recovered" : "Deleted"} action={<button onClick={() => set(true)}>Undo</button>} />`,
    undefined,
    ["DeletedUndo", "RecoveredUndo"],
    {
      imports: ["useState"],
      setup: "const [done,set] = useState(false);",
      steps: ["#probe button"]
    }
  ),
  view(
    "SwipeableDrawer",
    "closed-drawer-keeps-hidden-panel",
    `<SwipeableDrawer open={false} onOpen={() => {}} onClose={() => {}}><button id="probe">Inbox</button></SwipeableDrawer>`,
    (node) =>
      [
        node.textContent,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).visibility
      ].join("/"),
    "Inbox/hidden"
  ),
  view(
    "Tooltip",
    "tooltip-as-description",
    `<Tooltip title="More details" describeChild open><button id="probe">Help</button></Tooltip>`,
    (node) =>
      [
        node.textContent,
        document.getElementById(node.getAttribute("aria-describedby") ?? "")
          ?.textContent,
        node.hasAttribute("aria-label")
      ].join("/"),
    "Help/More details/false",
    { ready: ['[role="tooltip"]'] }
  )
];
overlayStates.push({
  feature: "Unstable_TrapFocus",
  id: "mui-trap-wrap",
  source: `function App(){return <div id="probe"><button id="outside">Outside</button><Unstable_TrapFocus open><div id="scope" tabIndex={-1}><button id="first">One</button><button disabled>Skip</button><button id="last">Last</button></div></Unstable_TrapFocus></div>}`,
  steps: [{ key: "Tab" }, { key: "Tab" }, { key: "Tab" }, { key: "Shift+Tab" }],
  read: () => document.activeElement?.id ?? "",
  expected: ["scope", "first", "last", "first", "last"]
});
overlayStates.push({
  feature: "ModalManager",
  id: "mui-modal-stack",
  imports: ["useState"],
  source: `function App(){const [trace,set]=useState("start");return <div><div id="host"><span id="page">Page</span><div id="dialog1"/><div id="dialog2"/></div><button id="probe" onClick={()=>{const m=new ModalManager();const host=document.getElementById("host")!;const a={mount:host,modalRef:document.getElementById("dialog1")};const b={mount:host,modalRef:document.getElementById("dialog2")};const page=document.getElementById("page")!;const first=m.add(a,host);m.mount(a,{disableScrollLock:true});const values=[first,m.add(a,host),m.add(b,host),m.isTopModal(b),page.getAttribute("aria-hidden"),a.modalRef?.getAttribute("aria-hidden"),m.remove(b),m.isTopModal(a),m.remove(a),page.getAttribute("aria-hidden"),m.remove(a)];set(values.join("/"));}}>{trace}</button></div>}`,
  steps: ["#probe"],
  expected: ["start", "0/0/1/true/true/true/1/true/0//-1"]
});
