// Real local durable storage, isolated by verify.py's per-cell XDG directories.
import { documents } from "ziran/storage/documents";

export function localDocuments() {
  return documents("sdk-remaining-accounts");
}
