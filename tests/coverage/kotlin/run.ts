import { grammar } from "../grammar.ts";
import { reference } from "./oracle.ts";

export function kotlin(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  return grammar("kotlin", root, scratch, env, reference);
}
