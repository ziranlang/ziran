const art = '<img src="assets/entity-flower.png" alt="" width="128" height="128" />';
const origin = '<p class="origin">api.waozi.xyz</p>';
const params = new URLSearchParams(location.search);
const device = params.get("device") === "phone" ? "phone" : "desktop";
const tone = params.get("theme") === "dark" ? "dark" : "light";
const active = screens.find(([id]) => id === params.get("screen")) ?? screens[0];
const capture = params.get("capture") === "1";
const resetFlow = params.get("flow") === "reset";

function url(screen, layout = device, theme = tone, flow = resetFlow) {
  const query = new URLSearchParams({ screen, device: layout, theme });
  if (capture) {
    query.set("capture", "1");
  }
  if (flow) {
    query.set("flow", "reset");
  }
  return `mockup.html?${query}`;
}

function action(label, screen, kind = "primary", flow = resetFlow) {
  return `<a class="action ${kind}" href="${url(screen, device, tone, flow)}">${label}</a>`;
}

function steps(primary, ...secondary) {
  return `<div class="actions">${primary}${secondary.join("")}</div>`;
}

function field(label, id, type = "password", extra = "") {
  const reveal =
    type === "password" && label.toLowerCase().includes("password")
      ? `<button type="button" aria-label="Show ${label.toLowerCase()}" aria-controls="${id}" aria-pressed="false">Show</button>`
      : "";
  return `<div class="field"><label for="${id}">${label}</label><div class="field-control">
    <input id="${id}" type="${type}" autocomplete="off" ${extra} />${reveal}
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
const notice = (text, type = "info") => `<p class="notice ${type}">${text}</p>`;
const layouts = {
  entry: () =>
    panel(
      "Account",
      steps(
        action("Sign in", "sign-in"),
        action("Create account", "sign-up", "outline"),
        action("Import private key", "pick-key", "text")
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
          action("Sign in", "need-key"),
          action("Forgot password?", "reset", "text"),
          action("Restore older account", "legacy", "text")
        ),
      "entry",
      { server: true }
    ),
  "sign-up": () =>
    panel(
      "Create account",
      field("Username", "username", "text", 'placeholder="Choose a username"') +
        field(
          "Password",
          "password",
          "password",
          'placeholder="At least 15 characters"'
        ) +
        steps(
          action("Create account", "account"),
          action("I already have an account", "sign-in", "text")
        ),
      "entry",
      { server: true }
    ),
  account: () =>
    panel(
      "Account",
      `<div class="identity">${art}<div><strong>Mira</strong><span>@mira</span></div></div>
    <div class="settings"><h2>Server</h2>${origin}
      ${row("Change password", "", "change-password")}
      ${row("Sign out", "", "sign-out")}
    </div>
    <div class="settings"><h2>On this device</h2>
      ${row("Device PIN", "Off", "pin-setup")}
      ${row("Export private key", "", "export")}
    </div>`,
      ""
    ),
  migrate: () =>
    panel(
      "Set a server password",
      intro("Use your existing account, @mira.") +
        field(
          "New password",
          "new-password",
          "password",
          'placeholder="At least 15 characters"'
        ) +
        steps(action("Set password", "account"), action("Later", "account", "text")),
      "account",
      { server: true }
    ),
  "need-key": () =>
    panel(
      "Bring your private key",
      intro("Password accepted. Import your key to open your data on this device.") +
        steps(
          action("Import private key", "pick-key"),
          action("Back to sign-in", "sign-in", "text")
        ),
      "",
      { server: true }
    ),
  "pick-key": () =>
    panel(
      "Import private key",
      intro("Choose your Entity key file.") +
        steps(
          action("Choose file", "import"),
          action("Cancel", resetFlow ? "reset" : "entry", "text", false)
        ),
      resetFlow ? "reset" : "entry"
    ),
  import: () =>
    panel(
      "Import private key",
      `<div class="chosen-file"><span>Selected file</span><strong>entity-mira.key</strong></div>` +
        field("Account", "account-id", "text", 'value="32a7c9e1…9f11b804" readonly') +
        steps(
          action("Use this key", "two-factor"),
          action("Cancel", "pick-key", "text")
        ),
      "pick-key"
    ),
  legacy: () =>
    panel(
      "Restore older account",
      intro("Use the password for your older server copy.") +
        field("Username or account ID", "username", "text") +
        field("Old backup password", "old-password") +
        steps(
          action("Restore account", "legacy-review"),
          action("Import a key file", "pick-key", "text")
        ),
      "sign-in",
      { server: true }
    ),
  "legacy-review": () =>
    panel(
      "Use this account?",
      intro("Your older copy contains the key for this account.") +
        field(
          "Account ID",
          "account-id",
          "text",
          'value="32a7c9e1…9f11b804" readonly'
        ) +
        steps(
          action("Use this account", "migrate"),
          action("Cancel", "sign-in", "text")
        ),
      "legacy",
      { server: true }
    ),
  export: () =>
    panel(
      "Export private key",
      notice(
        "Anyone with this file can use your identity. Store it somewhere private.",
        "caution"
      ) +
        `<div class="chosen-file"><span>File</span><strong>entity-mira.key</strong></div>` +
        steps(action("Save key file", "account"), action("Cancel", "account", "text")),
      "account"
    ),
  "change-password": () =>
    panel(
      "Change password",
      field("Current password", "current-password") +
        field(
          "New password",
          "new-password",
          "password",
          'placeholder="At least 15 characters"'
        ) +
        steps(
          action("Save password", "account"),
          action("Forgot password?", "reset", "text")
        ),
      "account",
      { server: true }
    ),
  reset: () =>
    panel(
      "Reset password",
      intro("Use a device with your key, or import your key file.") +
        steps(
          action("Use this device’s key", "two-factor", "primary", true),
          action("Import private key", "pick-key", "text", true)
        ),
      "sign-in",
      { server: true }
    ),
  "reset-new": () =>
    panel(
      "Choose a new password",
      field(
        "New password",
        "new-password",
        "password",
        'placeholder="At least 15 characters"'
      ) +
        steps(action("Reset password", "sign-in"), action("Cancel", "sign-in", "text")),
      "reset",
      { server: true }
    ),
  "two-factor": () =>
    panel(
      resetFlow ? "Verify password reset" : "Verify sign-in",
      field("Authenticator or recovery code", "code", "text") +
        steps(
          action("Verify", resetFlow ? "reset-new" : "account"),
          action("Cancel", "sign-in", "text", false)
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
        steps(action("Sign out", "entry"), action("Cancel", "account", "text")),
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
