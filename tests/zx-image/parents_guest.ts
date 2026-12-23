// An installed application whose image names a parent for the class number of its host.
import { tagged } from "./parents_own.c";

export function ParentsGuestService(request: string): string {
  return request === "api" ? '{"id":"parents-guest","api":1}' : tagged(request);
}
