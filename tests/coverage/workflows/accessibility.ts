import type { Journey } from "./observe.ts";

export const accessibility: Journey[] = [
  {
    id: "poll-heading-order-and-decorative-art",
    app: "poll",
    async run({ tree, record, click }) {
      const headings = () => tree(["heading", "image"], ["level"]);
      const title = "heading What should we brew? level=1";
      record(
        "initial headings, no decorative images",
        await headings(),
        `${title} | heading Coffee level=2 | heading Tea level=2`
      );
      await click("#reverse");
      record(
        "reordered headings",
        await headings(),
        `${title} | heading Tea level=2 | heading Coffee level=2`
      );
    }
  },
  {
    id: "modal-name-background-isolation-and-restoration",
    app: "dialog",
    async run({ tree, record, click, dismissed }) {
      const controls = () => tree(["dialog", "button"], ["modal"]);
      record("launcher", await controls(), "button OPEN DIALOG");
      await click("button");
      record(
        "modal with no background controls",
        await controls(),
        "dialog Save changes? modal=true | button CANCEL | button SAVE"
      );
      await click('[role="dialog"] button:has-text("Cancel")');
      await dismissed();
      record("launcher restored", await controls(), "button OPEN DIALOG");
    }
  },
  {
    id: "profile-required-name-error-and-recovery",
    app: "profile",
    async run({ tree, record, click, fill }) {
      const field = () =>
        tree(["textbox"], ["required", "invalid", "description", "value"]);
      await click("#edit");
      record(
        "initial field",
        await field(),
        "textbox Display name required=true invalid=false description=Shown on your profile value=Mira"
      );
      await fill("#name", "Al");
      await click("#save");
      record(
        "short name rejected",
        await field(),
        "textbox Display name required=true invalid=true description=Enter at least three characters value=Al"
      );
      await fill("#name", "Alex");
      record(
        "error cleared",
        await field(),
        "textbox Display name required=true invalid=false description=Shown on your profile value=Alex"
      );
    }
  },
  {
    id: "mixed-parent-checkbox-and-labelled-children",
    app: "checks",
    async run({ tree, record, click }) {
      const selection = () => tree(["checkbox"], ["checked"]);
      record(
        "partial",
        await selection(),
        "checkbox Select all checked=mixed | checkbox Photos checked=true | checkbox Videos checked=false"
      );
      await click('label:has-text("Videos")');
      record(
        "all",
        await selection(),
        "checkbox Select all checked=true | checkbox Photos checked=true | checkbox Videos checked=true"
      );
      await click('label:has-text("Select all")');
      record(
        "none",
        await selection(),
        "checkbox Select all checked=false | checkbox Photos checked=false | checkbox Videos checked=false"
      );
    }
  },
  {
    id: "gallery-player-name-disabled-transport-and-range",
    app: "gallery",
    async run({ tree, record, click }) {
      const transport = async () =>
        (await tree(["button"], ["disabled"]))
          .split(" | ")
          .filter((button) =>
            /^button (Previous|Play music|Pause music|Next)\b/.test(button)
          )
          .join(" | ");
      record(
        "transport",
        await transport(),
        "button Previous disabled=true | button Play music | button Next disabled=true"
      );
      await click(".transport button:enabled");
      record(
        "playing",
        await transport(),
        "button Previous disabled=true | button Pause music | button Next disabled=true"
      );
      record(
        "volume",
        await tree(["slider"], ["valuemin", "valuemax", "value"]),
        "slider Volume valuemin=0 valuemax=100 value=65"
      );
    }
  },
  {
    id: "gallery-tablist-selection-and-named-table",
    app: "gallery",
    async run({ tree, record, click }) {
      const tabs = () => tree(["tablist", "tab"], ["selected"]);
      record(
        "initial selection",
        await tabs(),
        "tablist Components | tab BUTTON selected=true | tab TEXT FIELD selected=false | tab TABLE selected=false | tab ALERT selected=false | tab TOOLTIP selected=false"
      );
      await click('[role="tab"]:has-text("Table")');
      record(
        "selection after navigation",
        await tabs(),
        "tablist Components | tab BUTTON selected=false | tab TEXT FIELD selected=false | tab TABLE selected=true | tab ALERT selected=false | tab TOOLTIP selected=false"
      );
      record(
        "cart",
        await tree(["table", "cell"]),
        "table Cart summary | cell Library | cell Material UI | cell Items in cart | cell 0"
      );
    }
  },
  {
    id: "form-tab-order-and-checked-state",
    app: "form",
    async run({ key, record, tree, focus }) {
      const sequence: string[] = [];
      for (let i = 0; i < 3; i++) {
        await key("Tab");
        sequence.push(await focus());
      }
      record(
        "first fields",
        sequence.slice(0, 2).join(" → "),
        "input-name → input-email"
      );
      const tasks = async () =>
        (await tree(["checkbox"], ["focused", "checked"]))
          .split(" | ")
          .filter((item) => item.startsWith("checkbox Task complete"))
          .join(" | ");
      record(
        "third tab",
        await tasks(),
        "checkbox Task complete focused=true checked=false"
      );
      await key("Space");
      record(
        "space",
        await tasks(),
        "checkbox Task complete focused=true checked=true"
      );
      await key("Shift+Tab");
      record("reverse tab", await focus(), "input-email");
    }
  },
  {
    id: "live-cart-status-and-alert",
    app: "gallery",
    async run({ tree, record, click, text }) {
      record(
        "live output",
        await tree(["status"], ["live", "atomic"]),
        "status live=polite atomic=true"
      );
      await click(".cart-actions button:first-child");
      record("updated output", await text("output"), "1 item in cart");
      await click('[role="tab"]:has-text("Alert")');
      record(
        "live alert",
        await tree(["alert", "status"], ["live", "atomic"]),
        "alert live=assertive atomic=true"
      );
      record("alert text", await text('[role="alert"]'), "Your cart is ready.");
    }
  }
];
