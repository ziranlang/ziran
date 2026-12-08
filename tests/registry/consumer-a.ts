import { print } from "ziran";
import { installedApi, requestInstalledApp } from "../../modules/app/installed";

export function main() {
  const identity = installedApi(requestInstalledApp("probe", 1, "api"), "probe");
  print("consumer-a probe api=" + String(identity === undefined ? 0 : identity.api));
  const version = requestInstalledApp("probe", 1, "version");
  print("consumer-a probe version=" + String(version));
  const mismatch = requestInstalledApp("probe", 2, "version");
  print("consumer-a probe api-2=" + String(mismatch));
}
