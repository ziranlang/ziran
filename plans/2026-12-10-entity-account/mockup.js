const art = '<img src="assets/entity-flower.png" alt="" width="128" height="128" />';
const origin = '<p class="origin">api.waozi.xyz</p>';
const params = new URLSearchParams(location.search);
const device = params.get("device") === "phone" ? "phone" : "desktop";
const tone = params.get("theme") === "dark" ? "dark" : "light";
const active = screens.find(([id]) => id === params.get("screen")) ?? screens[0];
const capture = params.get("capture") === "1";
const flow = params.get("flow") ?? "";
const localAccount = flow === "local";
const hasKey = localAccount || flow === "retained";
const afterPassword = flow === "sign-in";
const importSources = ["entry", "sign-in", "account", "need-key"];
const importSource = importSources.includes(params.get("from"))
  ? params.get("from")
  : "entry";

function url(screen, layout = device, theme = tone, nextFlow = flow) {
  const query = new URLSearchParams({ screen, device: layout, theme });
  if (capture) {
    query.set("capture", "1");
  }
  if (nextFlow) {
    query.set("flow", nextFlow);
  }
  if (screen === "pick-key" || screen === "import") {
    query.set("from", importSources.includes(active[0]) ? active[0] : importSource);
  }
  return `mockup.html?${query}`;
}

function action(label, screen, kind = "primary", nextFlow = flow) {
  return `<a class="action ${kind}" href="${url(screen, device, tone, nextFlow)}">${label}</a>`;
}

function steps(primary, ...secondary) {
  return `<div class="actions">${primary}${secondary.join("")}</div>`;
}

const passwordAutofill = {
  username: "username",
  password: "current-password",
  "current-password": "current-password",
  "new-password": "new-password"
};

function field(label, id, type = "password", extra = "") {
  const reveal =
    type === "password" && label.toLowerCase().includes("password")
      ? `<button type="button" aria-label="Show ${label.toLowerCase()}" aria-controls="${id}" aria-pressed="false">Show</button>`
      : "";
  return `<div class="field"><label for="${id}">${label}</label><div class="field-control">
    <input id="${id}" type="${type}" autocomplete="${passwordAutofill[id] ?? "off"}" ${extra} />${reveal}
  </div></div>`;
}

function row(title, detail, target) {
  return `<a class="setting" href="${url(target)}"><span>${title}<small>${detail}</small></span>
    <span class="chevron" aria-hidden="true"></span></a>`;
}

function panel(title, body, back, options = {}) {
  const away = back ? action("← Back", back, "back") : "";
  const context = options.server ? origin : "";
  return `<section class="product-panel">
    ${away}<div class="panel-header"><h1>${title}</h1>${context}</div>${body}</section>`;
}

const phonePin = 'inputmode="numeric"';
const intro = (text) => `<p class="intro">${text}</p>`;
const layouts = {
  entry: () =>
    panel(
      "Account",
      steps(
        action("Sign in", "sign-in"),
        action("Create account", "sign-up", "outline"),
        action("Import key", "pick-key", "text")
      ),
      "",
      { server: true }
    ),
  "sign-in": () =>
    panel(
      "Sign in",
      field("Username or account ID", "username", "text", 'value="mira"') +
        field("Password", "password") +
        steps(
          action("Sign in", hasKey ? "two-factor" : "need-key"),
          action("Import key", "pick-key", "text")
        ),
      "entry",
      { server: true }
    ),
  "sign-up": () =>
    panel(
      "Create account",
      field(
        "Username",
        "username",
        "text",
        localAccount ? 'value="mira" readonly' : 'placeholder="Choose a username"'
      ) +
        field("Password", "new-password") +
        steps(
          action("Create account", "account", "primary", ""),
          action("I already have an account", "sign-in", "text")
        ),
      "entry",
      { server: true }
    ),
  account: () =>
    panel(
      "Account",
      `<div class="identity">${art}<span>@mira</span><strong>Mira</strong></div>
    <div class="settings"><h2>Server</h2>${origin}
      ${
        localAccount
          ? row("Sign in", "", "sign-in") + row("Create account", "", "sign-up")
          : row("Change password", "", "change-password") +
            row("Sign out", "", "sign-out")
      }
    </div>
    <div class="settings"><h2>On this device</h2>
      ${row("Device PIN", "Off", "pin-setup")}
      ${row("Import key", "", "pick-key")}
      ${row("Export private key", "Anyone with the file can use your identity.", "export")}
    </div>`,
      ""
    ),
  "need-key": () =>
    panel(
      "Bring your private key",
      intro("Password accepted. Import your key to open your data on this device.") +
        steps(
          action("Import key", "pick-key", "primary", "sign-in"),
          action("Back to sign-in", "sign-in", "text", "")
        ),
      "",
      { server: true }
    ),
  "pick-key": () =>
    panel(
      "Import key",
      intro("Choose your Entity key file.") +
        steps(action("Choose file", "import"), action("Cancel", importSource, "text")),
      importSource
    ),
  import: () =>
    panel(
      "Import key",
      `<div class="chosen-file"><span>Selected file</span><strong>entity-mira.key</strong></div>` +
        field("Account", "account-id", "text", 'value="32a7c9e1…9f11b804" readonly') +
        steps(
          action(
            "Use this key",
            afterPassword ? "two-factor" : "account",
            "primary",
            afterPassword ? "sign-in" : "local"
          ),
          action("Cancel", "pick-key", "text")
        ),
      "pick-key"
    ),
  export: () =>
    panel(
      "Save private key",
      field("File name", "file-name", "text", 'value="entity-mira.key"') +
        steps(action("Save", "account"), action("Cancel", "account", "text")),
      ""
    ),
  "change-password": () =>
    panel(
      "Change password",
      field("Current password", "current-password") +
        field("New password", "new-password") +
        steps(action("Save password", "account"), action("Cancel", "account", "text")),
      "account",
      { server: true }
    ),
  "two-factor": () =>
    panel(
      "Verify sign-in",
      field("Authenticator or recovery code", "code", "text") +
        steps(
          action("Verify", "account", "primary", ""),
          action("Cancel", "sign-in", "text", afterPassword ? "" : flow)
        ),
      "",
      { server: true }
    ),
  "pin-setup": () =>
    panel(
      "Set device PIN",
      intro("Unlocks Entity on this device.") +
        field("PIN", "pin", "password", phonePin) +
        field("Confirm PIN", "confirm-pin", "password", phonePin) +
        steps(action("Set PIN", "unlock"), action("Skip", "account", "text")),
      "account"
    ),
  "pin-change": () =>
    panel(
      "Change device PIN",
      field("Current PIN", "current-pin", "password", phonePin) +
        field("New PIN", "new-pin", "password", phonePin) +
        field("Confirm PIN", "confirm-pin", "password", phonePin) +
        steps(action("Save PIN", "account"), action("Turn off PIN", "account", "text")),
      "account"
    ),
  unlock: () =>
    panel(
      "Unlock Entity",
      field("Device PIN", "pin", "password", phonePin) +
        steps(
          action("Unlock", "account"),
          action("Forgot PIN?", "pin-recovery", "text")
        ),
      ""
    ),
  "pin-recovery": () =>
    panel(
      "Reset device PIN",
      intro("Verify with your device lock to set a new PIN.") +
        steps(
          action("Verify on this device", "pin-setup"),
          action("Cancel", "unlock", "text")
        ),
      "unlock"
    ),
  "sign-out": () =>
    panel(
      "Sign out?",
      intro("Sync stops on this device. Your key stays here, protected.") +
        steps(
          action("Sign out", "entry", "primary", "retained"),
          action("Cancel", "account", "text")
        ),
      "account"
    )
};

const [screen, title] = active;
const workspace = document.querySelector("#workspace");
const selector = document.querySelector("#screen");
document.documentElement.dataset.theme = tone;
document.body.dataset.device = device;
document.body.dataset.capture = capture ? "yes" : "no";
document.title = `Entity · ${title} · Proposed`;
document.querySelector("#review-context").textContent =
  `${title} / ${device} / ${tone}`;
selector.replaceChildren(
  ...screens.map(([id, label]) => new Option(label, id, false, id === screen))
);
selector.addEventListener("change", () => location.assign(url(selector.value)));
for (const [layout, theme] of variants) {
  const link = document.createElement("a");
  link.href = url(screen, layout, theme);
  link.textContent = `${layout} ${theme}`;
  if (layout === device && theme === tone) {
    link.setAttribute("aria-current", "page");
  }
  document.querySelector("#variants").append(link);
}
workspace.dataset.screen = screen;
workspace.innerHTML = `<div class="art-panel" aria-hidden="true">${art}</div>${layouts[screen]()}`;
for (const button of workspace.querySelectorAll("button[aria-controls]")) {
  button.addEventListener("click", () => {
    const input = document.getElementById(button.getAttribute("aria-controls"));
    const revealed = input.type === "password";
    input.type = revealed ? "text" : "password";
    button.setAttribute("aria-pressed", String(revealed));
    const verb = revealed ? "Hide" : "Show";
    button.textContent = verb;
    button.setAttribute(
      "aria-label",
      `${verb} ${input.labels[0].textContent.toLowerCase()}`
    );
  });
}
