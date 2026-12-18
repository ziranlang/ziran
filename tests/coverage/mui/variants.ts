import { view, spacing, tag } from "./probe.ts";

// Exercise host semantics where a component can change the element it renders.
function host(feature: string, element: string) {
  return view(
    feature,
    `${feature.toLowerCase()}-semantic-${element}`,
    `<${feature} component="${element}" id="probe">News</${feature}>`,
    tag,
    `${element.toUpperCase()}/News`
  );
}

export const variants = [
  host("Box", "section"),
  host("Card", "article"),
  host("Container", "section"),
  host("Paper", "aside"),
  host("Stack", "nav"),
  host("Toolbar", "nav"),
  host("AppBar", "footer"),
  host("Typography", "label"),
  host("List", "nav"),
  host("ListItem", "div"),
  host("ListSubheader", "h2"),
  host("Grid", "section"),
  ...[
    "ButtonBase",
    "CardActionArea",
    "Fab",
    "IconButton",
    "ListItemButton",
    "Link"
  ].map((feature) =>
    view(
      feature,
      `${feature.toLowerCase()}-keyboard-activation`,
      `<${feature} id="probe" ${feature === "Link" ? 'component="button"' : ""} onClick={() => set(n + 1)}>{"Open " + n}</${feature}>`,
      (node) => [node === document.activeElement, node.textContent].join("/"),
      ["false/Open 0", "true/Open 0", "true/Open 1", "true/Open 2"],
      {
        imports: ["useState"],
        setup: "const [n, set] = useState(0);",
        steps: [{ key: "Tab" }, { key: "Enter" }, { key: "Space" }]
      }
    )
  ),
  ...["CardActions", "AccordionActions"].map((feature) =>
    view(
      feature,
      `${feature.toLowerCase()}-disable-spacing`,
      `<${feature} id="probe" disableSpacing><button>Save</button><button>Cancel</button></${feature}>`,
      (node) => ((globalThis as any).ziranStyle ?? getComputedStyle)(node.lastElementChild!).marginLeft,
      "0px"
    )
  ),
  view(
    "AccordionDetails",
    "accordion-detail-field-survives-toggle",
    `<Accordion defaultExpanded><AccordionSummary id="heading">Address</AccordionSummary>
      <AccordionDetails><input id="probe" /></AccordionDetails></Accordion>`,
    (node) => (node as HTMLInputElement).value,
    ["", "Lima", "Lima", "Lima"],
    { steps: [{ fill: "#probe", value: "Lima" }, "#heading", "#heading"] }
  ),
  view(
    "AccordionSummary",
    "disabled-summary-not-tabbable",
    `<Accordion disabled><AccordionSummary id="probe">Locked</AccordionSummary><p>Secret</p></Accordion>`,
    (node) =>
      [
        node.matches(":disabled"),
        node.tabIndex,
        node.getAttribute("aria-expanded")
      ].join("/"),
    "true/-1/false"
  ),
  view(
    "Alert",
    "alert-close-callback",
    `<Alert id="probe" onClose={() => set(true)}>{closed ? "Dismissed" : "Warning"}</Alert>`,
    undefined,
    ["Warning", "Dismissed"],
    {
      imports: ["useState"],
      setup: "const [closed,set] = useState(false);",
      steps: ["#probe button"]
    }
  ),
  view(
    "AlertTitle",
    "alert-title-linked-name",
    `<Alert aria-labelledby="probe"><AlertTitle id="probe">Saved</AlertTitle>Up to date</Alert>`,
    (node) =>
      [
        node.closest('[role="alert"]')?.getAttribute("aria-labelledby"),
        node.textContent,
        node.nextSibling?.textContent
      ].join("/"),
    "probe/Saved/Up to date"
  ),
  view(
    "Avatar",
    "avatar-unavailable-image-initial",
    `<Avatar id="probe" src="/team.png" alt="Team" />`,
    (node) => [node.querySelectorAll("img").length, node.textContent].join("/"),
    "0/T",
    { detached: ["#probe img"] }
  ),
  view(
    "AvatarGroup",
    "avatar-total-larger-than-children",
    `<AvatarGroup id="probe" total={9}><Avatar>A</Avatar><Avatar>B</Avatar></AvatarGroup>`,
    (node) => node.textContent!,
    "+7BA"
  ),
  view(
    "Badge",
    "badge-show-zero",
    `<Badge id="probe" badgeContent={0} showZero><span>Mail</span></Badge>`,
    undefined,
    "Mail0"
  ),
  view(
    "Breadcrumbs",
    "collapsed-breadcrumbs-expand",
    `<Breadcrumbs id="probe" maxItems={2}><span>Home</span><span>Work</span><span>Now</span></Breadcrumbs>`,
    (node) =>
      [node.textContent?.includes("Work"), node.querySelectorAll("button").length].join(
        "/"
      ),
    ["false/1", "true/0"],
    { steps: ["#probe button"] }
  ),
  view(
    "ButtonGroup",
    "group-disables-children",
    `<ButtonGroup id="probe" disabled><Button>Save</Button><Button>Reset</Button></ButtonGroup>`,
    (node) => String(node.querySelectorAll("button:disabled").length),
    "2"
  ),
  view(
    "CardContent",
    "content-followed-by-actions",
    `<Card><CardContent id="probe">News</CardContent><CardActions>Share</CardActions></Card>`,
    spacing,
    "16px/16px/16px/16px"
  ),
  view(
    "CardHeader",
    "header-avatar-and-unwrapped-title",
    `<CardHeader id="probe" disableTypography avatar={<Avatar>J</Avatar>} title={<h2>June</h2>} />`,
    (node) =>
      [node.textContent, node.querySelector("h2")?.parentElement?.tagName].join("/"),
    "JJune/DIV"
  ),
  view(
    "CardMedia",
    "media-background-image",
    `<CardMedia id="probe" image="/art.png" title="Art" />`,
    (node) =>
      [node.tagName, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).backgroundImage.includes("/art.png")].join(
        "/"
      ),
    "DIV/true"
  ),
  view(
    "Chip",
    "delete-key-callback",
    `<Chip id="probe" label={removed ? "Removed" : "Tag"} onDelete={() => set(true)} />`,
    undefined,
    ["Tag", "Removed"],
    {
      imports: ["useState"],
      setup: "const [removed,set] = useState(false);",
      steps: [{ press: "#probe", key: "Delete" }]
    }
  ),
  view(
    "CssBaseline",
    "baseline-descendant-inherits-box-sizing",
    `<div><CssBaseline /><div id="probe"><span>Body</span></div></div>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).boxSizing,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node.firstElementChild!).boxSizing
      ].join("/"),
    "border-box/border-box"
  ),
  view(
    "Divider",
    "vertical-separator-orientation",
    `<Divider id="probe" orientation="vertical" flexItem />`,
    (node) =>
      [
        node.getAttribute("role"),
        node.getAttribute("aria-orientation"),
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).alignSelf
      ].join("/"),
    "separator/vertical/stretch"
  ),
  view(
    "Icon",
    "inherit-icon-size",
    `<div style={{fontSize:"31px"}}><Icon id="probe" fontSize="inherit">alarm</Icon></div>`,
    (node) => ((globalThis as any).ziranStyle ?? getComputedStyle)(node).getPropertyValue("font-size"),
    "31px"
  ),
  view(
    "ImageList",
    "quilted-row-height",
    `<ImageList id="probe" variant="quilted" rowHeight={60} gap={4}><ImageListItem rows={2}>A</ImageListItem></ImageList>`,
    (node) => ((globalThis as any).ziranStyle ?? getComputedStyle)(node.firstElementChild!).height,
    "124px"
  ),
  view(
    "ImageListItem",
    "item-preserves-image-alt",
    `<ImageList><ImageListItem id="probe"><img alt="Forest" src="/forest.png"/></ImageListItem></ImageList>`,
    (node) =>
      [
        node.querySelector("img")?.alt,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node.querySelector("img")!).objectFit
      ].join("/"),
    "Forest/cover"
  ),
  view(
    "ImageListItemBar",
    "top-caption-action",
    `<ImageListItemBar id="probe" position="top" title="Photo" actionIcon={<button>Share</button>} />`,
    (node) =>
      [((globalThis as any).ziranStyle ?? getComputedStyle)(node).top, node.querySelector("button")?.textContent].join("/"),
    "0px/Share"
  ),
  ...["ListItemAvatar", "ListItemIcon"].map((feature) =>
    view(
      feature,
      `${feature.toLowerCase()}-align-start`,
      `<ListItem alignItems="flex-start"><${feature} id="probe"><span>A</span></${feature}><ListItemText primary="One" secondary="Two"/></ListItem>`,
      (node) => ((globalThis as any).ziranStyle ?? getComputedStyle)(node).getPropertyValue("margin-top"),
      "8px"
    )
  ),
  view(
    "ListItemSecondaryAction",
    "trailing-action-without-gutters",
    `<ListItem disableGutters><ListItemText primary="Read"/><ListItemSecondaryAction id="probe"><button>X</button></ListItemSecondaryAction></ListItem>`,
    (node) => ((globalThis as any).ziranStyle ?? getComputedStyle)(node).getPropertyValue("right"),
    "0px"
  ),
  view(
    "ListItemText",
    "unwrapped-rich-text",
    `<ListItemText id="probe" disableTypography primary={<strong>Name</strong>} secondary={<small>Role</small>} />`,
    (node) => Array.from(node.children, (n) => n.tagName).join("/"),
    "STRONG/SMALL"
  ),
  view(
    "ScopedCssBaseline",
    "scoped-descendant-and-sibling",
    `<div id="probe"><ScopedCssBaseline><span>Inside</span></ScopedCssBaseline><b>Outside</b></div>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node.querySelector("span")!).boxSizing,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node.querySelector("b")!).boxSizing
      ].join("/"),
    "border-box/content-box"
  ),
  view(
    "Skeleton",
    "skeleton-hides-measuring-child",
    `<Skeleton id="probe" variant="rectangular"><button>Measure</button></Skeleton>`,
    (node) => ((globalThis as any).ziranStyle ?? getComputedStyle)(node.querySelector("button")!).visibility,
    "hidden"
  ),
  view(
    "SvgIcon",
    "decorative-icon-no-title",
    `<SvgIcon id="probe" fontSize="small"><path d="M0 0 L4 4" /></SvgIcon>`,
    (node) =>
      [
        node.getAttribute("aria-hidden"),
        node.querySelectorAll("title").length,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).fontSize
      ].join("/"),
    "true/0/20px"
  ),
  view(
    "GlobalStyles",
    "remove-global-style-on-unmount",
    `<div>{show ? <GlobalStyles styles={{"#probe":{wordSpacing:"9px"}}} /> : null}<button id="probe" onClick={() => set(false)}>Clear</button></div>`,
    (node) => ((globalThis as any).ziranStyle ?? getComputedStyle)(node).getPropertyValue("word-spacing"),
    ["9px", "0px"],
    {
      imports: ["useState"],
      setup: "const [show,set] = useState(true);",
      steps: ["#probe"]
    }
  ),
  view(
    "InitColorSchemeScript",
    "client-preserves-existing-scheme",
    `<div id="probe" data-theme="custom">{show ? <InitColorSchemeScript attribute="data-theme" defaultMode="dark" /> : null}<button onClick={() => set(true)}>Mount</button></div>`,
    (node) =>
      [
        node.getAttribute("data-theme"),
        document.documentElement.getAttribute("data-theme"),
        node.querySelectorAll("script").length
      ].join("/"),
    ["custom//0", "custom//0"],
    {
      imports: ["useState"],
      setup: "const [show,set] = useState(false);",
      steps: ["button"]
    }
  )
];
