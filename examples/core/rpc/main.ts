import { print } from "ziran";
import { revisionReply } from "../../../modules/rpc/reply.ts";

export function main() {
  const response = revisionReply('{"status":"ok","data":{"revision":"r2"}}');
  if (response.status === "ok") {
    print(response.revision);
  }
  print(revisionReply("not json").status);
}
