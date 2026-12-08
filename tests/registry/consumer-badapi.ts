import { print } from "ziran";
import { requestInstalledApp } from "../../modules/app/installed";

export function main() {
  print("consumer-badapi identity=" + String(requestInstalledApp("badapi", 2, "api")));
}
