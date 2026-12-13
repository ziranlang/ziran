import { installedApi, requestInstalledApp } from "../../modules/app/installed";

// Android verification consumer B: the same generic contract as consumer A
// in a second application process, so the shared installed application is
// resolved independently by name from two installed Ziran applications.

const identity = installedApi(requestInstalledApp("dew", 1, "api"), "dew");
const balance = requestInstalledApp("dew", 1, "balance-text");
const mismatch = requestInstalledApp("dew", 2, "balance-text");

const shown = (value: string | undefined) =>
  value === undefined ? "unavailable" : value;

export default (
  <window title="consumer-b" w={720} h={420} bg="#101010">
    <div padding={24}>
      <h1 color="#fff">consumer-b</h1>
      <p color="#ccc">
        {"dew api=" +
          String(identity === undefined ? "unavailable" : String(identity.api))}
      </p>
      <p color="#ccc">{"dew balance-text=" + shown(balance)}</p>
      <p color="#ccc">{"dew api-2=" + shown(mismatch)}</p>
    </div>
  </window>
);
