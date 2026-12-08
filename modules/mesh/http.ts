import {start,poll,cancel} from "../http/text";
import {startLogin} from "./login";
import type {LoginOptions} from "./login";

export function login(options:LoginOptions) {
  return startLogin(options,{start,poll,cancel});
}
