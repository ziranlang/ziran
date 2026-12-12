import { service } from "ziran";
import { host, lua, twice, isObject, scroll, theme, clipboard } from "./providers";

// Keep the common imports reachable when compiling this profile.
export const common = { host, lua, twice, isObject, scroll, theme, clipboard };

// Desktop and PTY declare web: null. Their ZX clients surface that absence.
export const desktop = service("desktop");
export const namespace = service("namespace");
export const process = service("process");
export const terminal = service("terminal");

export default <window />;
