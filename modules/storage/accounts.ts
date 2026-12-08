import { sha256 } from "../crypto/sha256";
import type { DocumentStorage } from "./documents";

export interface AccountScope {
  owner: string;
  node: string;
}

// Capture the exact identity once. Selecting a different server must never open
// the previous server's data, even when both servers use the same account ID.
export function accountDocuments(
  storage: DocumentStorage,
  scope: AccountScope
): DocumentStorage {
  const valid =
    typeof scope.owner === "string" &&
    scope.owner.length > 0 &&
    typeof scope.node === "string" &&
    scope.node.length > 0;
  const prefix = valid
    ? "account-" + sha256(JSON.stringify([scope.owner, scope.node])) + "-"
    : "";
  return {
    read: (name: string) =>
      valid ? storage.read(prefix + name) : { ok: false, missing: false, text: "" },
    write: (name: string, text: string) => valid && storage.write(prefix + name, text)
  };
}
