import { view, tag } from "./probe.ts";

export const overlays = [
  view(
    "Backdrop",
    "backdrop-invisible-layer",
    `<Backdrop id="probe" open invisible />`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).top,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).position,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).backgroundColor
      ].join("/"),
    "0px/fixed/rgba(0, 0, 0, 0)"
  ),
  view(
    "ClickAwayListener",
    "click-outside-only",
    `<div><ClickAwayListener onClickAway={()=>set(n+1)}><button id="probe">{n}</button></ClickAwayListener><button id="away">Away</button></div>`,
    undefined,
    ["0", "0", "1"],
    {
      setup: "const [n,set]=useState(0);",
      imports: ["useState"],
      steps: ["#probe", "#away"]
    }
  ),
  view(
    "Collapse",
    "collapsed-size",
    `<Collapse id="probe" in={false} collapsedSize="12px"><p>Hidden</p></Collapse>`,
    (node) => [node.offsetHeight, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).overflow].join("/"),
    "12/hidden"
  ),
  view(
    "Dialog",
    "modal-dialog",
    `<Dialog open aria-labelledby="title"><DialogTitle id="title">Confirm</DialogTitle></Dialog>`,
    (node) =>
      [
        node.getAttribute("aria-modal"),
        node.getAttribute("aria-labelledby"),
        node.textContent
      ].join("/"),
    "true/title/Confirm",
    { selector: '[role="dialog"]' }
  ),
  view(
    "DialogActions",
    "dialog-action-alignment",
    `<DialogActions id="probe"><button>OK</button></DialogActions>`,
    (node) =>
      [((globalThis as any).ziranStyle ?? getComputedStyle)(node).justifyContent, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).padding].join("/"),
    "flex-end/8px"
  ),
  view(
    "DialogContent",
    "dialog-dividers",
    `<DialogContent id="probe" dividers>Body</DialogContent>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).borderTopStyle,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).borderBottomStyle
      ].join("/"),
    "solid/solid"
  ),
  view(
    "DialogContentText",
    "dialog-paragraph",
    `<DialogContentText id="probe">Help</DialogContentText>`,
    tag,
    "P/Help"
  ),
  view(
    "DialogTitle",
    "dialog-heading",
    `<DialogTitle id="probe">Save?</DialogTitle>`,
    tag,
    "H2/Save?"
  ),
  view(
    "Drawer",
    "permanent-right-drawer",
    `<Drawer id="probe" anchor="right" variant="permanent"><b>Panel</b></Drawer>`,
    (node) => {
      const panel = node.querySelector("b")!.parentElement!;
      return [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(panel).position,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(panel).right,
        panel.textContent
      ].join("/");
    },
    "fixed/0px/Panel"
  ),
  ...["Fade", "Grow", "Slide", "Zoom"].map((feature) =>
    view(
      feature,
      feature.toLowerCase() + "-enter-exit",
      `<div><button id="toggle" onClick={()=>set(!open)}>Toggle</button><${feature} in={open} timeout={0}><div id="probe">Panel</div></${feature}></div>`,
      (node) => ((globalThis as any).ziranStyle ?? getComputedStyle)(node).visibility,
      ["hidden", "visible", "hidden"],
      {
        setup: "const [open,set]=useState(false);",
        imports: ["useState"],
        steps: ["#toggle", "#toggle"],
        ready: ["#probe", "#probe", '#probe[style*="visibility: hidden"]']
      }
    )
  ),
  view(
    "Menu",
    "menu-open-focus",
    `<Menu open anchorReference="anchorPosition" anchorPosition={{top:10,left:15}}><MenuItem>Copy</MenuItem><MenuItem>Paste</MenuItem></Menu>`,
    (node) =>
      [
        node.querySelectorAll('[role="menuitem"]').length,
        document.activeElement?.textContent
      ].join("/"),
    "2/Copy",
    { selector: '[role="menu"]' }
  ),
  view(
    "MenuItem",
    "menu-item-disabled",
    `<MenuList><MenuItem id="probe" disabled>Paste</MenuItem></MenuList>`,
    (node) =>
      [
        node.getAttribute("role"),
        node.getAttribute("aria-disabled"),
        node.textContent
      ].join("/"),
    "menuitem/true/Paste"
  ),
  view(
    "MenuList",
    "menu-keyboard-navigation",
    `<MenuList id="probe" autoFocusItem><MenuItem>A</MenuItem><MenuItem disabled>B</MenuItem><MenuItem>C</MenuItem></MenuList>`,
    (node) =>
      [node.getAttribute("role"), document.activeElement?.textContent].join("/"),
    ["menu/A", "menu/C"],
    { steps: [{ press: '#probe [role="menuitem"]:first-child', key: "ArrowDown" }] }
  ),
  view(
    "Modal",
    "modal-escape",
    `<div><span id="probe">{reason}</span><Modal open onClose={(_event:any,why:string)=>set(why)}><div id="content">Details</div></Modal></div>`,
    undefined,
    ["open", "escapeKeyDown"],
    {
      imports: ["useState"],
      setup: 'const [reason,set]=useState("open");',
      steps: [{ press: "#content", key: "Escape" }]
    }
  ),
  view(
    "NoSsr",
    "client-renders-after-defer",
    `<div id="probe"><NoSsr defer fallback="Pending"><b>Ready</b></NoSsr></div>`,
    undefined,
    "Ready",
    { ready: ["#probe b"] }
  ),
  view(
    "Popover",
    "popover-anchor-position",
    `<Popover open anchorReference="anchorPosition" anchorPosition={{top:60,left:90}} transitionDuration={0}><p id="probe">Anchor</p></Popover>`,
    (node) => [node.parentElement!.style.top, node.parentElement!.style.left].join("/"),
    "60px/90px"
  ),
  view(
    "Popper",
    "popper-placement",
    `<div><button id="anchor">Anchor</button><Popper id="probe" open placement="bottom-start" anchorEl={()=>document.querySelector("#anchor")}><b>Tip</b></Popper></div>`,
    (node) =>
      [
        node.getAttribute("role"),
        node.getAttribute("data-popper-placement"),
        node.textContent
      ].join("/"),
    "tooltip/bottom-start/Tip",
    { ready: ["#probe[data-popper-placement]"] }
  ),
  view(
    "Portal",
    "portal-to-body",
    `<div id="container"><Portal><span id="probe">Away</span></Portal></div>`,
    (node) =>
      [
        node.parentElement?.tagName,
        document.querySelector("#container")?.contains(node),
        node.textContent
      ].join("/"),
    "BODY/false/Away"
  ),
  view(
    "Snackbar",
    "snackbar-anchor",
    `<Snackbar id="probe" open message="Saved" anchorOrigin={{horizontal:"right",vertical:"top"}} />`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).position,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).top,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).right,
        node.textContent
      ].join("/"),
    "fixed/24px/24px/Saved"
  ),
  view(
    "SnackbarContent",
    "snackbar-message-action",
    `<SnackbarContent id="probe" message="Sent" action={<button>Undo</button>} />`,
    (node) =>
      [
        node.getAttribute("role"),
        node.textContent,
        node.querySelector("button")?.textContent
      ].join("/"),
    "alert/SentUndo/Undo"
  ),
  view(
    "SwipeableDrawer",
    "swipeable-escape-close",
    `<div><span id="probe">{status}</span><SwipeableDrawer open onOpen={()=>set("open")} onClose={()=>set("closed")}><button id="content">Inside</button></SwipeableDrawer></div>`,
    undefined,
    ["open", "closed"],
    {
      setup: 'const [status,set]=useState("open");',
      imports: ["useState"],
      steps: [{ press: "#content", key: "Escape" }]
    }
  ),
  view(
    "Tooltip",
    "tooltip-open-label",
    `<Tooltip title="Copy" open><button id="probe">Icon</button></Tooltip>`,
    (node) =>
      [
        node.getAttribute("aria-label"),
        document.querySelector('[role="tooltip"]')?.textContent
      ].join("/"),
    "Copy/Copy",
    { ready: ['[role="tooltip"]'] }
  )
];
