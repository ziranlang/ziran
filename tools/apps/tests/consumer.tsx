// The shared web consumer fixture: one greeting request through the
// reserved `apps` binding, resolved once at page start like every native
// consumer view. Built twice (consumer-a, consumer-b) from this one view.
import { print } from "ziran";
import { installedApi, requestInstalledApp } from "../../../modules/app/installed";

export function consumerView(name: string) {
  const identity = installedApi(requestInstalledApp("greeting", 1, "api"), "greeting");
  const greeting = requestInstalledApp("greeting", 1, "greet");
  let line = "INSTALLED:" + name + ":unavailable";
  if (identity) {
    line = "INSTALLED:" + name + ":api " + identity.api;
  }
  print(line);
  let heard = "unavailable";
  if (greeting !== undefined) {
    heard = greeting;
  }
  return (
    <window title={name} w={480} h={160}>
      <label>{name + " heard: " + heard}</label>
    </window>
  );
}
