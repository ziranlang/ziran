import { parseJson } from "ziran";
import { isObject } from "../json/json";

export type Status =
  "failed" | "ok" | "missing" | "unavailable" | "conflict" | "invalid";

export interface Reply {
  status: Status;
  data: unknown;
}

export function replyStatus(value: unknown): Status {
  if (!isObject(value)) {
    return "failed";
  }
  const status = value.status;
  if (status === "ok") {
    return "ok";
  }
  if (status === "missing") {
    return "missing";
  }
  if (status === "unavailable") {
    return "unavailable";
  }
  if (status === "conflict") {
    return "conflict";
  }
  if (status === "invalid") {
    return "invalid";
  }
  return "failed";
}

export function reply(text: string | undefined): Reply {
  if (text === undefined) {
    return { status: "unavailable", data: undefined };
  }
  const parsed = parseJson(text),
    value = parsed.ok ? parsed.value : undefined;
  return { status: replyStatus(value), data: isObject(value) ? value.data : undefined };
}

export function revisionReply(text: string | undefined): {
  status: Status;
  revision: string;
} {
  const result = reply(text);
  if (result.status !== "ok") {
    return { status: result.status, revision: "" };
  }
  return isObject(result.data) &&
    typeof result.data.revision === "string" &&
    result.data.revision !== ""
    ? { status: "ok", revision: result.data.revision }
    : { status: "failed", revision: "" };
}
