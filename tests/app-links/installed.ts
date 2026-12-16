import { print } from "ziran";
import { createLinkRegistry, installedLinks } from "../../modules/app/links";
import { sleep } from "../../modules/process/process";

const registry = createLinkRegistry(
  () => true,
  () => {}
);
const discovery = installedLinks(registry, { owner: "owner", node: "node" });
discovery.refresh();
let found = false;
for (let i = 0; i < 100; i++) {
  discovery.frame();
  const read = registry.store.read!();
  if (read.status === "ok" && read.data?.targets[0]?.app === "sdk-links-notes") {
    found = true;
    if (read.data.targets[0].name !== "café 😀") {
      throw new Error("Unicode");
    }
    break;
  }
  sleep(10);
}
if (!found) {
  throw new Error("installed source0 provider not discovered");
}
discovery.release();
if (registry.store.read!().status !== "unavailable") {
  throw new Error("release");
}
print("PASS app links installed source0 discovery");
