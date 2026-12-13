import type { Journey } from "./observe.ts";

export const workflows: Journey[] = [
  {
    id: "vote-reorder-vote-restore",
    app: "poll",
    async run({ page, click, record }) {
      const votes = () =>
        page
          .locator(".brew-name")
          .evaluateAll((nodes) => nodes.map((node) => node.textContent).join(" / "));
      await click("#Coffee");
      await click("#Coffee");
      await click("#Tea");
      record("votes", await votes(), "CoffeeVotes: 2 / TeaVotes: 1");
      await click("#reverse");
      record("reordered", await votes(), "TeaVotes: 1 / CoffeeVotes: 2");
      await click("#Tea");
      await click("#Tea");
      await click("#reverse");
      record("restored", await votes(), "CoffeeVotes: 2 / TeaVotes: 3");
    }
  },
  {
    id: "cart-edit-summary-alert-and-return",
    app: "gallery",
    async run({ page, click, record, fill, text, description }) {
      const tab = (label: string) => click(`[role="tab"]:has-text("${label}")`);
      await tab("Alert");
      record("empty", await text('[role="alert"]'), "Add an item on the Button tab.");
      await tab("Button");
      await click(".cart-actions button:first-child");
      await click(".cart-actions button:nth-child(2)");
      record("count", await text("output"), "2 items in cart");
      await tab("Text field");
      await fill("#library", "");
      record("empty helper", await description("#library"), "Choose a library");
      await fill("#library", "Ziran");
      record("edited helper", await description("#library"), "Using Ziran");
      await tab("Table");
      record(
        "summary",
        (await page.locator(".sample-body td").allTextContents()).join("/"),
        "Library/Ziran/Items in cart/2"
      );
      await tab("Alert");
      record("ready", await text('[role="alert"]'), "Your cart is ready.");
      await tab("Button");
      record("preserved count", await text("output"), "2 items in cart");
    }
  },
  {
    id: "player-volume-and-favorite-survive-tab-change",
    app: "gallery",
    async run({ page, click, key, record, text }) {
      await click(".transport button:enabled");
      await page.locator('.song-settings input[type="range"]').focus();
      await key("ArrowRight");
      await click('[role="tab"]:has-text("Tooltip")');
      await click(".sample-body button");
      await click('[role="tab"]:has-text("Button")');
      await click('[role="tab"]:has-text("Tooltip")');
      record(
        "favorite",
        (await page.locator(".sample-body button").getAttribute("aria-label")) ??
          "missing",
        "Remove from favorites"
      );
      record("volume", await text(".volume-label"), "Volume 66%");
      record(
        "playing",
        (await page.locator(".transport button:enabled").getAttribute("aria-label")) ??
          "missing",
        "Pause music"
      );
    }
  },
  {
    id: "dialog-cancel-reopen-save-and-escape",
    app: "dialog",
    async run({ click, key, text, dismissed, record }) {
      await click("button");
      await click('[role="dialog"] button:has-text("Cancel")');
      await dismissed();
      record("cancel", await text("button"), "OPEN DIALOG");
      await click("button");
      await click('[role="dialog"] button:has-text("Save")');
      await dismissed();
      record("commit", await text("button"), "SAVED · OPEN AGAIN");
      await click("button");
      await key("Escape");
      await dismissed();
      record("escape preserves save", await text("button"), "SAVED · OPEN AGAIN");
    }
  },
  {
    id: "archive-disable-undo-and-repeat",
    app: "archive",
    async run({ page, click, record, text }) {
      const archive = 'button:has-text("Archive message")';
      await click(archive);
      record(
        "archive blocked",
        String(await page.locator(archive).isDisabled()),
        "true"
      );
      record("notification", await text('[role="alert"]'), "Archived UNDO");
      await click('button:has-text("Undo")');
      await page.locator('[role="alert"]').waitFor({ state: "detached" });
      record("restored", String(await page.locator(archive).isEnabled()), "true");
      await click(archive);
      record("repeat", await text('[role="alert"]'), "Archived UNDO");
    }
  },
  {
    id: "preferences-members-invite-and-cancel",
    app: "shell",
    async run({ page, click, record, text, fill, dismissed }) {
      await click("#tab-settings");
      await click("#alerts-switch");
      await click("#autosave-switch");
      await click("#guide-summary");
      record("guide", await text("#guide-text"), "Guide expanded");
      await click("#tab-members");
      record("members", String(await page.locator("#member-list li").count()), "8");
      await click("#btn-open-dialog");
      await fill("#dialog-name", "Alex");
      await fill("#dialog-email", "alex@ziran-lang.org");
      await click("#btn-cancel");
      await dismissed();
      await click("#btn-open-dialog");
      record(
        "discarded draft",
        [
          await page.locator("#dialog-name").inputValue(),
          await page.locator("#dialog-email").inputValue()
        ].join("/"),
        "/"
      );
      await click("#btn-cancel");
      await dismissed();
      await click("#tab-settings");
      record(
        "preferences",
        [
          await text("#alerts-view"),
          await text("#autosave-view"),
          await text("#guide-text")
        ].join("/"),
        "Alerts off/Autosave on/Guide expanded"
      );
    }
  },
  {
    id: "form-correct-email-and-change-preferences",
    app: "form",
    async run({ page, fill, click, key, record, text, description }) {
      await fill("#input-name", "Joana");
      await fill("#input-email", "joana");
      record("invalid helper", await description("#input-email"), "Email needs an @");
      await fill("#input-email", "joana@ziran-lang.org");
      record("valid helper", await description("#input-email"), "Looks good");
      await click("#opt-done");
      await click("#opt-subscribe");
      await click("#size-l");
      await page.locator("#input-volume input").focus();
      await key("ArrowLeft");
      record(
        "controlled summary",
        await text("#form-summary"),
        "Joana - joana@ziran-lang.org - done - unsubscribed - size l - volume 45"
      );
    }
  },
  {
    id: "profile-reject-correct-submit-reopen-and-resave",
    app: "profile",
    async run({ page, fill, click, key, record, text, description, dismissed }) {
      await click("#edit");
      await fill("#name", " A ");
      await click("#save");
      record("rejected", await description("#name"), "Enter at least three characters");
      record("no save", await text("#receipt"), "No changes saved");
      await click('input[type="checkbox"]');
      await fill("#name", "  Alexis  ");
      await key("Enter");
      await dismissed();
      record("committed", await text("#summary"), "Alexis · Weekly updates");
      record("one submit", await text("#receipt"), "Saved version 1");
      await click("#edit");
      record(
        "persisted draft",
        [
          await page.locator("#name").inputValue(),
          await page.locator('input[type="checkbox"]').isChecked()
        ].join("/"),
        "Alexis/true"
      );
      await fill("#name", "Julia");
      await click("#save");
      await dismissed();
      record(
        "second save",
        [await text("#summary"), await text("#receipt")].join("/"),
        "Julia · Weekly updates/Saved version 2"
      );
    }
  },
  {
    id: "profile-cancel-and-escape-discard-draft",
    app: "profile",
    async run({ page, fill, click, key, record, text, dismissed }) {
      await click("#edit");
      await fill("#name", "Alexis");
      await click('input[type="checkbox"]');
      await click("#cancel");
      await dismissed();
      record("cancel", await text("#summary"), "Mira · No updates");
      await click("#edit");
      record(
        "fresh draft",
        [
          await page.locator("#name").inputValue(),
          await page.locator('input[type="checkbox"]').isChecked()
        ].join("/"),
        "Mira/false"
      );
      await fill("#name", "Julia");
      await key("Escape");
      await dismissed();
      record(
        "escape",
        [await text("#summary"), await text("#receipt")].join("/"),
        "Mira · No updates/No changes saved"
      );
    }
  }
];
