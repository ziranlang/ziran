import { signal } from "ziran";
import flower from "./flower.png";
import { TextField } from "../../modules/mui/text-field";
import "../../modules/mui";
import "./showcase.css";

const screen = signal("account");
const dark = signal(false);
const disabled = signal(false);
const local = signal(false);
const username = signal("mira");
const password = signal("");
const filename = signal("entity-mira.key");
const pin = signal("");
const confirmation = signal("");
const error = signal("");
const status = signal("");
const submissions = signal(0);

function go(next: string) {
  screen.value = next;
  error.value = "";
  status.value = "";
  return true;
}

function validPin(value: string) {
  if (value.length < 4) {
    return false;
  }
  for (let i = 0; i < value.length; i++) {
    if (value[i] < "0" || value[i] > "9") {
      return false;
    }
  }
  return true;
}

function submit() {
  error.value = "";
  status.value = "";
  if (screen.value === "sign-in" && !password.value) {
    error.value = "Enter your password.";
  } else if (screen.value === "pin" && !validPin(pin.value)) {
    error.value = "Use at least four digits.";
  } else if (screen.value === "pin" && pin.value !== confirmation.value) {
    error.value = "PINs do not match.";
  } else {
    submissions.value = submissions.value + 1;
    status.value = "Form submitted. Connect your application handler here.";
  }
}

export function Screen() {
  return (
    <main className={dark.value ? "mui mui-dark account-demo" : "mui account-demo"}>
      <nav className="demo-nav" aria-label="Cookbook screens">
        <div className="demo-links">
          <a id="nav-account" href="#account" onClick={() => go("account")}>
            Account
          </a>
          <a id="nav-sign-in" href="#sign-in" onClick={() => go("sign-in")}>
            Sign in
          </a>
          <a id="nav-import" href="#import" onClick={() => go("import")}>
            Import
          </a>
          <a id="nav-export" href="#export" onClick={() => go("export")}>
            Export
          </a>
          <a id="nav-pin" href="#pin" onClick={() => go("pin")}>
            PIN
          </a>
        </div>
        <div className="demo-links">
          <button
            id="toggle-local"
            type="button"
            className="mui-text"
            onClick={() => {
              local.value = !local.value;
            }}
          >
            {local.value ? "Signed-in example" : "Local example"}
          </button>
          <button
            id="toggle-theme"
            type="button"
            className="mui-text"
            onClick={() => {
              dark.value = !dark.value;
            }}
          >
            {dark.value ? "Light" : "Dark"}
          </button>
          <button
            id="toggle-disabled"
            type="button"
            className="mui-text"
            onClick={() => {
              disabled.value = !disabled.value;
            }}
          >
            {disabled.value ? "Enable fields" : "Disable fields"}
          </button>
        </div>
      </nav>
      <div className="demo-stage">
        <article className="demo-app mui-card">
          <header className="demo-appbar">
            <img src={flower} alt="" width={32} height={32} />
            <span>Entity</span>
          </header>
          <div className="mui-split-card demo-workspace">
            <aside className="mui-split-art">
              <img src={flower} alt="" width={196} height={196} />
            </aside>
            <section className="mui-split-body demo-panel">
              <section when={screen.value === "account"}>
                <header className="demo-heading">
                  <h1>Account</h1>
                </header>
                <div className="demo-identity">
                  <img
                    className="mui-avatar"
                    src={flower}
                    alt="Mira's avatar"
                    width={72}
                    height={72}
                  />
                  <span>@mira</span>
                  <strong>Mira</strong>
                  <small when={local.value}>Only on this device</small>
                </div>
                <section className="demo-settings">
                  <h2>{local.value ? "Account" : "Server"}</h2>
                  <p when={!local.value} className="demo-origin">
                    entity.waozi.xyz
                  </p>
                  <a
                    when={local.value}
                    className="mui-setting-row"
                    href="#sign-in"
                    onClick={() => go("sign-in")}
                  >
                    <span>Sign in</span>
                    <span className="mui-setting-chevron" aria-hidden="true">
                      ›
                    </span>
                  </a>
                  <button
                    when={!local.value}
                    type="button"
                    className="mui-setting-row"
                    onClick={() => go("sign-in")}
                  >
                    <span className="mui-setting-content">Change password</span>
                    <span className="mui-setting-chevron" aria-hidden="true">
                      ›
                    </span>
                  </button>
                  <button
                    when={!local.value}
                    type="button"
                    className="mui-setting-row"
                    onClick={() => {
                      status.value =
                        "Sign out action activated. Connect your application handler here.";
                    }}
                  >
                    <span className="mui-setting-content">Sign out</span>
                    <span className="mui-setting-chevron" aria-hidden="true">
                      ›
                    </span>
                  </button>
                </section>
                <section className="demo-settings">
                  <h2>On this device</h2>
                  <a className="mui-setting-row" href="#pin" onClick={() => go("pin")}>
                    <span className="mui-setting-content">
                      Device PIN<small className="mui-setting-detail">Off</small>
                    </span>
                    <span className="mui-setting-chevron" aria-hidden="true">
                      ›
                    </span>
                  </a>
                  <a
                    className="mui-setting-row"
                    href="#import"
                    onClick={() => go("import")}
                  >
                    <span className="mui-setting-content">Import key</span>
                    <span className="mui-setting-chevron" aria-hidden="true">
                      ›
                    </span>
                  </a>
                  <a
                    className="mui-setting-row"
                    href="#export"
                    onClick={() => go("export")}
                  >
                    <span className="mui-setting-content">
                      Export private key
                      <small className="mui-setting-detail">
                        Anyone with the file can use your identity.
                      </small>
                    </span>
                    <span className="mui-setting-chevron" aria-hidden="true">
                      ›
                    </span>
                  </a>
                </section>
              </section>
              <section when={screen.value === "sign-in"}>
                <header className="demo-heading">
                  <a
                    className="demo-back"
                    href="#account"
                    onClick={() => go("account")}
                  >
                    ← Back
                  </a>
                  <h1>Sign in</h1>
                  <p className="demo-origin">entity.waozi.xyz</p>
                </header>
                <form
                  id="sign-in-form"
                  className="mui-form"
                  onSubmit={submit}
                  noValidate
                >
                  <TextField
                    id="username"
                    name="username"
                    label={() => "Username or account ID"}
                    value={() => username.value}
                    onInput={(value) => {
                      username.value = value;
                    }}
                    autoComplete="username"
                    disabled={() => disabled.value}
                  />
                  <TextField
                    id="password"
                    name="password"
                    label={() => "Password"}
                    type="password"
                    value={() => password.value}
                    onInput={(value) => {
                      password.value = value;
                      error.value = "";
                    }}
                    autoComplete="current-password"
                    reveal
                    error={() => error.value}
                    disabled={() => disabled.value}
                  />
                  <div className="mui-form-actions">
                    <button
                      id="sign-in-submit"
                      type="submit"
                      className="mui-filled"
                      disabled={disabled.value}
                    >
                      Sign in
                    </button>
                    <a
                      className="demo-text-action"
                      href="#import"
                      onClick={() => go("import")}
                    >
                      Import key
                    </a>
                  </div>
                </form>
              </section>
              <section when={screen.value === "import"}>
                <header className="demo-heading">
                  <a
                    className="demo-back"
                    href="#account"
                    onClick={() => go("account")}
                  >
                    ← Back
                  </a>
                  <h1>Import key</h1>
                </header>
                <form
                  id="import-form"
                  className="mui-form"
                  onSubmit={submit}
                  noValidate
                >
                  <div className="demo-file">
                    <span>Example selected file</span>
                    <strong>entity-mira.key</strong>
                  </div>
                  <TextField
                    id="account-id"
                    label={() => "Account"}
                    value={() => "32a7c9e1…9f11b804"}
                    onInput={() => {}}
                    readOnly={() => true}
                    disabled={() => disabled.value}
                  />
                  <div className="mui-form-actions">
                    <button
                      type="submit"
                      className="mui-filled"
                      disabled={disabled.value}
                    >
                      Use this key
                    </button>
                    <a
                      className="demo-text-action"
                      href="#account"
                      onClick={() => go("account")}
                    >
                      Cancel
                    </a>
                  </div>
                </form>
              </section>
              <section when={screen.value === "export"}>
                <header className="demo-heading">
                  <h1>Save private key</h1>
                </header>
                <form
                  id="export-form"
                  className="mui-form"
                  onSubmit={submit}
                  noValidate
                >
                  <TextField
                    id="file-name"
                    label={() => "File name"}
                    value={() => filename.value}
                    onInput={(value) => {
                      filename.value = value;
                    }}
                    disabled={() => disabled.value}
                  />
                  <div className="mui-form-actions">
                    <button
                      type="submit"
                      className="mui-filled"
                      disabled={disabled.value}
                    >
                      Save
                    </button>
                    <a
                      className="demo-text-action"
                      href="#account"
                      onClick={() => go("account")}
                    >
                      Cancel
                    </a>
                  </div>
                </form>
              </section>
              <section when={screen.value === "pin"}>
                <header className="demo-heading">
                  <a
                    className="demo-back"
                    href="#account"
                    onClick={() => go("account")}
                  >
                    ← Back
                  </a>
                  <h1>Set device PIN</h1>
                </header>
                <form id="pin-form" className="mui-form" onSubmit={submit} noValidate>
                  <p className="demo-intro">Unlocks Entity on this device.</p>
                  <TextField
                    id="pin"
                    label={() => "PIN"}
                    type="password"
                    inputMode="numeric"
                    autoComplete="new-password"
                    value={() => pin.value}
                    onInput={(value) => {
                      pin.value = value;
                      error.value = "";
                    }}
                    maxLength={12}
                    disabled={() => disabled.value}
                  />
                  <TextField
                    id="confirm-pin"
                    label={() => "Confirm PIN"}
                    type="password"
                    inputMode="numeric"
                    autoComplete="new-password"
                    value={() => confirmation.value}
                    onInput={(value) => {
                      confirmation.value = value;
                      error.value = "";
                    }}
                    error={() => error.value}
                    maxLength={12}
                    disabled={() => disabled.value}
                  />
                  <div className="mui-form-actions">
                    <button
                      id="pin-submit"
                      type="submit"
                      className="mui-filled"
                      disabled={disabled.value}
                    >
                      Set PIN
                    </button>
                    <a
                      className="demo-text-action"
                      href="#account"
                      onClick={() => go("account")}
                    >
                      Skip
                    </a>
                  </div>
                </form>
              </section>
              <p
                id="form-status"
                className="demo-status"
                role="status"
                when={status.value !== ""}
              >
                {status.value}
              </p>
              <small id="submit-count" when={submissions.value > 0}>
                Submissions: {submissions.value}
              </small>
            </section>
          </div>
        </article>
        <p className="demo-note">
          UI cookbook · sample identity and file · no authentication or key storage
        </p>
      </div>
    </main>
  );
}

export default (
  <window title="Account forms cookbook" w={1000} h={820} bg="#edf1f4">
    <Screen />
  </window>
);
