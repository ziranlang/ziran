// The registered local storage service, with no reply interception.
import { service } from "ziran";

export function transport() {
  return service("storage");
}
