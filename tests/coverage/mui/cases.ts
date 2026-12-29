import { providers } from "./providers.ts";
import { themeTools } from "./theme-tools.ts";
import { options } from "./options.ts";
import { hooks } from "./hooks.ts";
import { colors } from "./colors.ts";
import { props } from "./props.ts";
import { slots } from "./slots.ts";
import { helpers } from "./helpers.ts";
import { classes } from "./classes.ts";
import { variants } from "./variants.ts";
import { formStates } from "./form-states.ts";
import { overlayStates } from "./overlay-states.ts";
import { navigationStates } from "./navigation-states.ts";
import { interactions } from "./interactions.ts";
import { surfaces } from "./surfaces.ts";
import { forms } from "./forms.ts";
import { navigation } from "./navigation.ts";
import { overlays } from "./overlays.ts";
import type { Probe } from "../components/run.ts";

export const cases: Probe[] = [
  ...classes,
  ...helpers,
  ...slots,
  ...themeTools,
  ...providers,
  ...options,
  ...hooks,
  ...colors,
  ...props,
  ...surfaces,
  ...forms,
  ...navigation,
  ...overlays,
  ...interactions,
  ...variants,
  ...formStates,
  ...overlayStates,
  ...navigationStates,
  {
    id: "button-click-and-disable",
    feature: "Button",
    imports: ["useState"],
    source: `function App() {
      const [sent, set] = useState(false);
      return <Button id="probe" variant="contained" disabled={sent}
        onClick={() => set(true)}>{sent ? "Sent" : "Send"}</Button>;
    }`,
    read: (node) =>
      [
        node.tagName,
        node.getAttribute("type"),
        node.matches(":disabled"),
        node.textContent
      ].join("/"),
    steps: ["#probe"],
    expected: ["BUTTON/button/false/Send", "BUTTON/button/true/Sent"]
  },
  {
    id: "button-submit-and-width",
    feature: "Button",
    source: `function App() {
      return <div><Button id="probe" type="submit" fullWidth variant="outlined">Next</Button></div>;
    }`,
    read: (node) =>
      node.getAttribute("type") +
      "/" +
      (node.offsetWidth === node.parentElement!.clientWidth),
    expected: ["submit/true"]
  },
  {
    id: "box-role-and-content",
    feature: "Box",
    source: `function App() {
      return <Box id="probe" role="region" className="outer"><span>Inbox</span></Box>;
    }`,
    read: (node) =>
      [
        node.tagName,
        node.getAttribute("role"),
        node.classList.contains("outer"),
        node.firstElementChild?.textContent
      ].join("/"),
    expected: ["DIV/region/true/Inbox"]
  },
  {
    id: "card-outlined-surface",
    feature: "Card",
    source: `function App() {
      return <Card id="probe" variant="outlined"><p>Balance</p></Card>;
    }`,
    read: (node) =>
      [
        node.tagName,
        node.textContent,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).borderTopStyle,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).borderTopWidth
      ].join("/"),
    expected: ["DIV/Balance/solid/1px"]
  },
  {
    id: "paper-elevation-zero",
    feature: "Paper",
    source: `function App() {
      return <Paper id="probe" elevation={0} square>Sheet</Paper>;
    }`,
    read: (node) =>
      [
        node.textContent,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).borderRadius,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).boxShadow
      ].join("/"),
    expected: ["Sheet/0px/none"]
  },
  {
    id: "stack-row-and-spacing",
    feature: "Stack",
    source: `function App() {
      return <Stack id="probe" direction="row" spacing={2}><span>A</span><span>B</span></Stack>;
    }`,
    read: (node) => {
      const [a, b] = Array.from(node.children, (child) =>
        child.getBoundingClientRect()
      );
      return [
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).display,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).flexDirection,
        Math.round(b.left - a.right)
      ].join("/");
    },
    expected: ["flex/row/16"]
  },
  {
    id: "typography-semantic-tag",
    feature: "Typography",
    source: `function App() {
      return <Typography id="probe" variant="h6" component="h1">Reports</Typography>;
    }`,
    read: (node) =>
      [
        node.tagName,
        node.textContent,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).fontSize
      ].join("/"),
    expected: ["H1/Reports/20px"]
  },
  {
    id: "divider-horizontal-rule",
    feature: "Divider",
    source: `function App() { return <Divider id="probe" />; }`,
    read: (node) => [node.tagName, node.getBoundingClientRect().height].join("/"),
    expected: ["HR/1"]
  },
  {
    id: "chip-label",
    feature: "Chip",
    source: `function App() { return <Chip id="probe" label="In review" />; }`,
    expected: ["In review"]
  },
  {
    id: "alert-role-and-outline",
    feature: "Alert",
    source: `function App() {return <Alert id="probe" variant="outlined" severity="warning">Low battery</Alert>;}`,
    read: (node) =>
      [
        node.getAttribute("role"),
        node.textContent,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).borderTopWidth
      ].join("/"),
    expected: ["alert/Low battery/1px"]
  },
  {
    id: "avatar-initials-and-size",
    feature: "Avatar",
    source: `function App() {return <Avatar id="probe">JD</Avatar>;}`,
    read: (node) => [node.textContent, node.offsetWidth, node.offsetHeight].join("/"),
    expected: ["JD/40/40"]
  },
  {
    id: "list-ordered-children",
    feature: "List",
    source: `function App() {return <List id="probe"><li>Jan</li><li>Feb</li></List>;}`,
    read: (node) =>
      node.tagName +
      "/" +
      Array.from(node.children, (child) => child.textContent).join("/"),
    expected: ["UL/Jan/Feb"]
  },
  {
    id: "list-item-semantics",
    feature: "ListItem",
    source: `function App() {return <ul><ListItem id="probe">February</ListItem></ul>;}`,
    read: (node) =>
      [
        node.tagName,
        node.textContent,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).display
      ].join("/"),
    expected: ["LI/February/flex"]
  },
  {
    id: "text-field-controlled-value",
    feature: "TextField",
    source: `function App() {return <TextField id="probe" label="Name" value="Mira" disabled />;}`,
    read: (node) =>
      [
        (node as HTMLInputElement).value,
        node.matches(":disabled"),
        node.ownerDocument.querySelector('label[for="probe"]')?.textContent
      ].join("/"),
    expected: ["Mira/true/Name"]
  },
  {
    id: "text-field-change-event",
    feature: "TextField",
    imports: ["useState"],
    source: `function App() {
      const [value, setValue] = useState("Mira");
      return <div><TextField id="name" label="Name" value={value}
        onChange={(event) => setValue(event.target.value)} />
        <p id="probe">{value}</p></div>;
    }`,
    steps: [
      { fill: "#name", value: "Ada" },
      { fill: "#name", value: "Mia" }
    ],
    expected: ["Mira", "Ada", "Mia"]
  }
];
