import { parseJson } from "ziran";
import { service } from "ziran/host";
import { isObject } from "../json/json";

export interface DocumentStorage {
  read: (name: string) => { ok: boolean; missing: boolean; text: string };
  write: (name: string, text: string) => boolean;
}

export interface RemovableDocuments extends DocumentStorage {
  remove: (name: string) => boolean;
}

const storage = service("storage");

function invoke(request: Record<string, unknown>): Record<string, unknown> | undefined {
  const response = storage(JSON.stringify(request));
  if (response === undefined) {
    return undefined;
  }
  const parsed = parseJson(response);
  return parsed.ok && isObject(parsed.value) ? parsed.value : undefined;
}

export function documents(namespace: string): RemovableDocuments {
  return {
    read: (name: string) => {
      const reply = invoke({ op: "read", namespace, name });
      return reply !== undefined &&
        reply.ok === true &&
        typeof reply.missing === "boolean" &&
        typeof reply.text === "string"
        ? { ok: true, missing: reply.missing, text: reply.text }
        : { ok: false, missing: false, text: "" };
    },
    write: (name: string, text: string) => {
      const reply = invoke({ op: "write", namespace, name, text });
      return reply !== undefined && reply.ok === true;
    },
    remove: (name: string) => {
      const reply = invoke({ op: "remove", namespace, name });
      return reply !== undefined && reply.ok === true;
    }
  };
}
