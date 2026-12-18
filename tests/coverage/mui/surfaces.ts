import { view, spacing, layout, pressable } from "./probe.ts";

export const surfaces = [
  view(
    "Accordion",
    "accordion-expanded-region",
    `<Accordion id="probe" defaultExpanded><AccordionSummary id="heading" aria-controls="body">More</AccordionSummary><AccordionDetails>Details</AccordionDetails></Accordion>`,
    (node) =>
      [
        node.querySelector("button")?.getAttribute("aria-expanded"),
        node.querySelector('[role="region"]')?.getAttribute("aria-labelledby"),
        node.querySelector("#body")?.textContent
      ].join("/"),
    "true/heading/Details"
  ),
  view(
    "AccordionActions",
    "accordion-action-alignment",
    `<AccordionActions id="probe"><button>Save</button></AccordionActions>`,
    layout,
    "flex/row/center/flex-end"
  ),
  view(
    "AccordionDetails",
    "accordion-detail-insets",
    `<AccordionDetails id="probe">Details</AccordionDetails>`,
    spacing,
    "8px/16px/16px/16px"
  ),
  view(
    "AccordionSummary",
    "accordion-toggle",
    `<Accordion><AccordionSummary id="probe">Details</AccordionSummary><p>Content</p></Accordion>`,
    (node) => node.getAttribute("aria-expanded")!,
    ["false", "true", "false"],
    { steps: ["#probe", "#probe"] }
  ),
  view(
    "AlertTitle",
    "alert-title-weight",
    `<AlertTitle id="probe">Success</AlertTitle>`,
    (node) => node.textContent + "/" + ((globalThis as any).ziranStyle ?? getComputedStyle)(node).fontWeight,
    "Success/500"
  ),
  view(
    "AppBar",
    "sticky-app-bar",
    `<AppBar id="probe" position="sticky">News</AppBar>`,
    (node) =>
      [node.tagName, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).position, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).top].join(
        "/"
      ),
    "HEADER/sticky/0px"
  ),
  view(
    "AvatarGroup",
    "avatar-surplus",
    `<AvatarGroup id="probe" max={3}><Avatar>A</Avatar><Avatar>B</Avatar><Avatar>C</Avatar><Avatar>D</Avatar></AvatarGroup>`,
    (node) => [node.childElementCount, node.textContent].join("/"),
    "3/+2BA"
  ),
  view(
    "Badge",
    "badge-limit",
    `<Badge id="probe" badgeContent={15} max={9}><span>Mail</span></Badge>`,
    (node) => node.lastElementChild!.textContent!,
    "9+"
  ),
  view(
    "Breadcrumbs",
    "breadcrumb-separator",
    `<Breadcrumbs id="probe" separator="→"><a href="/">Home</a><span>Current</span></Breadcrumbs>`,
    (node) =>
      [
        node.tagName,
        node.querySelector("ol")?.childElementCount,
        node.textContent
      ].join("/"),
    "NAV/3/Home→Current"
  ),
  view(
    "ButtonBase",
    "base-disabled",
    `<ButtonBase id="probe" disabled>Go</ButtonBase>`,
    pressable,
    "BUTTON/button/true/Go"
  ),
  view(
    "ButtonGroup",
    "vertical-button-group",
    `<ButtonGroup id="probe" orientation="vertical"><Button>A</Button><Button>B</Button></ButtonGroup>`,
    (node) =>
      [
        node.getAttribute("role"),
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).flexDirection,
        node.querySelectorAll("button").length
      ].join("/"),
    "group/column/2"
  ),
  view(
    "CardActionArea",
    "card-link",
    `<CardActionArea id="probe" href="/news">Open</CardActionArea>`,
    (node) => [node.tagName, node.getAttribute("href"), node.textContent].join("/"),
    "A//news/Open"
  ),
  view(
    "CardActions",
    "card-action-spacing",
    `<CardActions id="probe"><button>A</button><button>B</button></CardActions>`,
    (node) =>
      ((globalThis as any).ziranStyle ?? getComputedStyle)(node).display +
      "/" +
      ((globalThis as any).ziranStyle ?? getComputedStyle)(node.lastElementChild!).marginLeft,
    "flex/8px"
  ),
  view(
    "CardContent",
    "card-last-content-insets",
    `<CardContent id="probe">Read</CardContent>`,
    spacing,
    "16px/16px/24px/16px"
  ),
  view(
    "CardHeader",
    "card-title-and-subheader",
    `<CardHeader id="probe" title="Tasks" subheader="Today" action={<button>Add</button>} />`,
    (node) => [node.textContent, node.querySelector("button")?.textContent].join("/"),
    "TasksTodayAdd/Add"
  ),
  view(
    "CardMedia",
    "card-image-source",
    `<CardMedia id="probe" component="img" image="/banner.png" alt="Lake" />`,
    (node) =>
      [node.tagName, node.getAttribute("src"), node.getAttribute("alt")].join("/"),
    "IMG//banner.png/Lake"
  ),
  view(
    "Container",
    "container-width-breakpoint",
    `<Container id="probe" maxWidth="sm" disableGutters>Inside</Container>`,
    (node) =>
      [((globalThis as any).ziranStyle ?? getComputedStyle)(node).maxWidth, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).paddingLeft].join("/"),
    "600px/0px"
  ),
  view(
    "CssBaseline",
    "document-default-spacing",
    `<div id="probe"><CssBaseline /></div>`,
    () =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(document.body).margin,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(document.documentElement).boxSizing
      ].join("/"),
    "0px/border-box"
  ),
  view(
    "Fab",
    "floating-action",
    `<Fab id="probe" size="small">+</Fab>`,
    (node) => [node.tagName, node.offsetWidth, node.offsetHeight].join("/"),
    "BUTTON/40/40"
  ),
  view(
    "Grid",
    "grid-column-span",
    `<Grid id="probe" container columns={8}><Grid size={2}>Quarter</Grid><Grid size={6}>Rest</Grid></Grid>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).display,
        Math.round(
          (node.firstElementChild!.getBoundingClientRect().width / node.offsetWidth) *
            100
        )
      ].join("/"),
    "flex/25"
  ),
  view(
    "Icon",
    "decorative-font-icon",
    `<Icon id="probe" fontSize="small">alarm</Icon>`,
    (node) =>
      [
        node.getAttribute("aria-hidden"),
        node.textContent,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).fontSize
      ].join("/"),
    "true/alarm/20px"
  ),
  view(
    "IconButton",
    "disabled-icon-button",
    `<IconButton id="probe" disabled aria-label="Remove">×</IconButton>`,
    pressable,
    "BUTTON/button/true/×"
  ),
  view(
    "ImageList",
    "gallery-columns",
    `<ImageList id="probe" cols={3} gap={7}><ImageListItem>A</ImageListItem></ImageList>`,
    (node) =>
      [
        node.tagName,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).gridTemplateColumns.split(" ").length,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).gap
      ].join("/"),
    "UL/3/7px"
  ),
  view(
    "ImageListItem",
    "gallery-item-span",
    `<ImageList><ImageListItem id="probe" cols={2} rows={3}>A</ImageListItem></ImageList>`,
    (node) =>
      [
        node.tagName,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).gridColumnEnd,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).gridRowEnd
      ].join("/"),
    "LI/span 2/span 3"
  ),
  view(
    "ImageListItemBar",
    "gallery-caption",
    `<ImageListItemBar id="probe" position="below" title="Lake" subtitle="Winter" />`,
    (node) => [node.textContent, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).position].join("/"),
    "LakeWinter/relative"
  ),
  view(
    "Link",
    "link-underline",
    `<Link id="probe" href="/detail" underline="always">More</Link>`,
    (node) =>
      [
        node.tagName,
        node.getAttribute("href"),
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).textDecorationLine
      ].join("/"),
    "A//detail/underline"
  ),
  view(
    "ListItemAvatar",
    "avatar-column",
    `<ListItemAvatar id="probe"><Avatar>A</Avatar></ListItemAvatar>`,
    (node) => [((globalThis as any).ziranStyle ?? getComputedStyle)(node).minWidth, node.textContent].join("/"),
    "56px/A"
  ),
  view(
    "ListItemButton",
    "list-item-disabled",
    `<ListItemButton id="probe" disabled>Read</ListItemButton>`,
    (node) =>
      [
        node.getAttribute("role"),
        node.getAttribute("aria-disabled"),
        node.tabIndex
      ].join("/"),
    "button/true/-1"
  ),
  view(
    "ListItemIcon",
    "list-icon-alignment",
    `<ListItemIcon id="probe"><span>+</span></ListItemIcon>`,
    (node) =>
      [((globalThis as any).ziranStyle ?? getComputedStyle)(node).display, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).minWidth].join("/"),
    "inline-flex/36px"
  ),
  view(
    "ListItemSecondaryAction",
    "list-trailing-action",
    `<ListItemSecondaryAction id="probe"><button>Del</button></ListItemSecondaryAction>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).position,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).right,
        node.textContent
      ].join("/"),
    "absolute/16px/Del"
  ),
  view(
    "ListItemText",
    "primary-and-secondary",
    `<ListItemText id="probe" primary="Name" secondary="Detail" />`,
    (node) => Array.from(node.children, (n) => n.textContent).join("/"),
    "Name/Detail"
  ),
  view(
    "ListSubheader",
    "list-sticky-heading",
    `<ListSubheader id="probe">Today</ListSubheader>`,
    (node) =>
      [node.tagName, node.textContent, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).position].join("/"),
    "LI/Today/sticky"
  ),
  view(
    "ScopedCssBaseline",
    "scoped-box-sizing",
    `<ScopedCssBaseline id="probe"><p>Body</p></ScopedCssBaseline>`,
    (node) =>
      [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).boxSizing,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(document.body).boxSizing
      ].join("/"),
    "border-box/content-box"
  ),
  view(
    "Skeleton",
    "circular-placeholder",
    `<Skeleton id="probe" variant="circular" animation={false} width={36} height={36}/>`,
    (node) =>
      [
        node.offsetWidth,
        node.offsetHeight,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).borderRadius,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).animationName
      ].join("/"),
    "36/36/50%/none"
  ),
  view(
    "SvgIcon",
    "svg-accessible-title",
    `<SvgIcon id="probe" titleAccess="Next" viewBox="0 0 16 16"><path d="M0 0 L8 8" /></SvgIcon>`,
    (node) =>
      [
        node.getAttribute("role"),
        node.getAttribute("viewBox"),
        node.querySelector("title")?.textContent
      ].join("/"),
    "img/0 0 16 16/Next"
  ),
  view(
    "Toolbar",
    "dense-toolbar",
    `<Toolbar id="probe" variant="dense" disableGutters>Bar</Toolbar>`,
    (node) =>
      [((globalThis as any).ziranStyle ?? getComputedStyle)(node).minHeight, ((globalThis as any).ziranStyle ?? getComputedStyle)(node).paddingLeft].join("/"),
    "48px/0px"
  ),
  view(
    "GlobalStyles",
    "apply-global-rule",
    `<div id="probe"><GlobalStyles styles={{"#probe":{letterSpacing:"3px"}}} />Text</div>`,
    (node) => ((globalThis as any).ziranStyle ?? getComputedStyle)(node).letterSpacing,
    "3px"
  ),
  view(
    "InitColorSchemeScript",
    "skip-server-script-on-client",
    `<div id="probe"><InitColorSchemeScript attribute="data-theme" defaultMode="dark"/><b>Client</b></div>`,
    (node) =>
      [
        node.querySelectorAll("script").length,
        document.documentElement.hasAttribute("data-theme"),
        node.textContent
      ].join("/"),
    "0/false/Client"
  )
];
