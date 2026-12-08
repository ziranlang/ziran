import { installedApi, requestInstalledApp } from "../../modules/app/installed";

// Android verification consumer A: every line comes from one installed
// application call through the generic modules/app contract. Without the
// installed application every line reads unavailable; there is no bundled
// or fallback implementation.

const identity = installedApi(requestInstalledApp("dew", 1, "api"), "dew");
const balance = requestInstalledApp("dew", 1, "balance-text");
const mismatch = requestInstalledApp("dew", 2, "balance-text");

const shown = (value: string | undefined) =>
  value === undefined ? "unavailable" : value;

export default (
  <window title="consumer-a" w={720} h={420} bg="#101010">
    <div padding={24}>
      <h1 color="#fff">consumer-a</h1>
      <p color="#ccc">
        {"dew api=" +
          String(identity === undefined ? "unavailable" : String(identity.api))}
      </p>
      <p color="#ccc">{"dew balance-text=" + shown(balance)}</p>
      <p color="#ccc">{"dew api-2=" + shown(mismatch)}</p>
    </div>
  </window>
);
