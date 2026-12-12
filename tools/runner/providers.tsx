// Build-time capability set for the general runner. This image never starts.
import { native, service } from "ziran";

export const host: (name: string) => unknown = native("host.service");
export const lua: () => unknown = native("lua.open");
export const twice: (value: number) => number = native("math.twice");
export const isObject: (value: unknown) => boolean = native("json.isObject");
export const scroll = service("scroll");
export const theme = service("theme");
export const clipboard = service("clipboard");

export default <window />;
