import type { LinkProvider } from "../../modules/app/links";
import { print } from "ziran";
import {
  validLinkName,
  roundSeconds,
  encodeLinkEdit,
  createLinkService
} from "../../modules/app/links";

function check(v: boolean) {
  if (!v) {
    throw new Error("links smoke");
  }
}

check(validLinkName("notes.v1") && !validLinkName("Notes"));
check(roundSeconds("009") === 9);
check(
  encodeLinkEdit({
    base: "r1",
    id: "edit-1",
    session_id: "row",
    deleted: false,
    rounds: [7]
  }) === '{"base":"r1","id":"edit-1","session_id":"row","deleted":false,"rounds":[7]}'
);
const provider: LinkProvider = {
  id: "notes",
  source: 0,
  read: () => ({ status: "ok", data: { revision: "r1", targets: [], days: [] } }),
  edit: () => ({ status: "ok", revision: "r2" })
};
const service = createLinkService("notes", () => ({
  scope: { owner: "a", node: "b" },
  provider
}));
check(service("api") === '{"id":"notes","api":1}');
check(
  service(
    JSON.stringify({
      endpoint: "habits.v1.links.describe",
      request: "",
      scope: { owner: "a", node: "b" }
    })
  ) === '{"source":0,"read":true,"edit":true,"open":false}'
);
print("PASS app links smoke");
