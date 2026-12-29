import { programs } from "./api.ts";

// Each non-default initializer must survive construction and dispatch. Keep
// reference identity checks for object fields and inspect the copied port list.
function event(
  name: string,
  fields: Record<string, string>,
  setup = "",
  extra: string[] = []
) {
  const init = Object.entries(fields)
    .map(([key, value]) => `${key}:${value}`)
    .join(",");
  const checks = Object.entries(fields).map(([key, value]) =>
    key === "ports"
      ? "e.ports.length===1 && e.ports[0]===channel.port1"
      : `e.${key}===${value}`
  );
  const keys = Object.keys(fields);
  programs.push({
    features: [
      `DOM interface/${name}`,
      `DOM dictionary/${name}Init`,
      ...keys.map((key) => `DOM attribute/${name}.${key}`),
      ...(["MessageEvent", "PopStateEvent"].includes(name)
        ? keys.map((key) => `DOM dict-member/${name}Init.${key}`)
        : []),
      ...extra
    ],
    body: `${setup}
 const e=new window.${name}("probe",{${init}});
 const target=document.createElement("div");
 target.dispatchEvent(e);
 print(e.type==="probe" && e.target===target && ${checks.join(" && ")});`,
    expected: "true"
  });
}

const button = 'const button=document.createElement("button");';
event("CommandEvent", { command: '"--save"', source: "button" }, button);
event(
  "ToggleEvent",
  { oldState: '"closed"', newState: '"open"', source: "button" },
  button
);
event("SubmitEvent", { submitter: "button" }, button);
event("DragEvent", { dataTransfer: "data" }, "const data=new DataTransfer();");
event(
  "ErrorEvent",
  {
    message: '"bad input"',
    filename: '"app.js"',
    lineno: "7",
    colno: "23",
    error: "problem"
  },
  'const problem=new Error("input");'
);
event("FormDataEvent", { formData: "data" }, "const data=new FormData();");
event("HashChangeEvent", {
  oldURL: '"https://waozi.xyz/#a"',
  newURL: '"https://waozi.xyz/#b"'
});
event(
  "MessageEvent",
  {
    origin: '"https://waozi.xyz"',
    lastEventId: '"x7"',
    data: "payload",
    ports: "[channel.port1]",
    source: "channel.port2"
  },
  "const payload={n:7};const channel=new MessageChannel();",
  ["DOM typedef/MessageEventSource"]
);
event("PageTransitionEvent", { persisted: "true" });
event(
  "PopStateEvent",
  { state: "state", hasUAVisualTransition: "true" },
  "const state={n:9};"
);
event(
  "PromiseRejectionEvent",
  { promise: "promise", reason: "reason" },
  'const promise=Promise.resolve(42);const reason=new Error("reason");'
);
event("StorageEvent", {
  key: '"key"',
  oldValue: '"first"',
  newValue: '"second"',
  url: '"https://waozi.xyz/"'
});
event(
  "TrackEvent",
  { track: "track" },
  'const track=document.createElement("video").addTextTrack("captions");'
);
