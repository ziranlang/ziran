import { print } from "ziran";
import * as core from "../../modules/app/links.c";
import * as adapter from "../../modules/app/links";
import * as legacy from "./reference/service";
import * as oldWire from "./reference/wire";
import * as oldContracts from "./reference/contracts";

function check(v: boolean, message: string) {
  if (!v) {
    throw new Error(message);
  }
}

function equal(a: any, b: any, message: string) {
  check(JSON.stringify(a) === JSON.stringify(b), message);
}

function snapshot(source: number, revision: string): any {
  return {
    revision,
    targets: [
      {
        source,
        id: "entry",
        activity: 1,
        mask: 0,
        name: "café 😀",
        name_key: "",
        icon: 0,
        view: "rounds"
      }
    ],
    days: [
      {
        source,
        id: "day-1",
        activity: 1,
        local_date: 20261216,
        started_at: 9007199254740991,
        updated_at: 0,
        rounds: [7, 8],
        details: {
          version: 1,
          duration_seconds: 15,
          repetitions: 0,
          start_seconds: 0,
          end_seconds: 0,
          cycles: 0,
          item: "",
          title: "café 😀"
        }
      }
    ]
  };
}

function registryScenario(api: any): any {
  let live = true,
    commits = 0,
    r1 = "a",
    r2 = "b",
    pending = true;
  const r = api.createLinkRegistry(
    () => live,
    () => {
      commits++;
    }
  );
  const events: any[] = [];
  const p: any = {
    id: "notes",
    source: 0,
    read: () => ({ status: "ok", data: snapshot(0, r1) }),
    edit: (v: any) => ({ status: "ok", revision: v.base + "+" }),
    open: () => "ok"
  };
  const release = r.register(p);
  events.push(
    typeof release,
    r.register(p) === undefined,
    r.register({ id: "Bad", source: 0 }) === undefined,
    r.register({ id: "bad", source: -1 }) === undefined
  );
  r.register({
    id: "other",
    source: 0,
    read: () => ({ status: "ok", data: snapshot(0, r2) }),
    edit: () => ({ status: "ok", revision: "other" })
  });
  const first = r.store.read();
  events.push(first);
  const base = first.data.revision;
  const change: any = {
    base,
    id: "change",
    session_id: "day-1",
    rounds: [9],
    deleted: false
  };
  events.push(r.store.edit(change));
  change.app = "notes";
  events.push(r.store.edit(change));
  r2 = "new";
  events.push(r.store.edit(change));
  r1 = "changed";
  events.push(r.store.edit(change));
  change.base = r.store.read().data.revision;
  p.edit = () => ({
    status: "unavailable",
    revision: "",
    poll: () => (pending ? undefined : { status: "ok", revision: "final" })
  });
  const receipt = r.store.edit(change);
  events.push(receipt.status, receipt.poll());
  pending = false;
  events.push(receipt.poll());
  live = false;
  events.push(
    receipt.poll(),
    r.store.read(),
    r.store.open({ source: 0, app: "notes", id: "entry", local_date: 20261216 })
  );
  live = true;
  events.push(
    r.store.open({ source: 0, id: "entry", local_date: 20261216 }),
    r.store.open({ source: 0, app: "notes", id: "entry", local_date: 20261216 })
  );
  release();
  r.register(p);
  events.push(r.store.edit(change), commits);
  return events;
}

function serviceScenario(api: any): any {
  const events: any[] = [];
  let calls = 0,
    pending = true,
    live = true,
    revision = "r1";
  const scope = { owner: "owner", node: "node" };
  let provider: any = {
    id: "notes",
    source: 0,
    read: () => ({ status: "ok", data: snapshot(0, revision) }),
    open: () => "ok",
    edit: (v: any) => {
      calls++;
      return v.id === "pending"
        ? {
            status: "unavailable",
            revision: "",
            poll: () => (pending ? undefined : { status: "ok", revision: "settled" })
          }
        : { status: "ok", revision: "r2" };
    }
  };
  const service = api.createLinkService("notes", () =>
    live ? { scope, provider } : undefined
  );
  function call(endpoint: string, request: any, account: any = scope): string {
    return service(
      JSON.stringify({
        endpoint,
        request: typeof request === "string" ? request : JSON.stringify(request),
        scope: account
      })
    );
  }
  const ep = api.installedLinksEndpoints;
  events.push(
    service("api"),
    service("{"),
    call(ep.describeLinks, ""),
    call(ep.links, ""),
    call(ep.links, "", { owner: "other", node: "node" })
  );
  const edit: any = {
    base: "r1",
    id: "pending",
    session_id: "day-1",
    deleted: false,
    rounds: [9]
  };
  events.push(
    call(ep.editLink, edit),
    call(ep.editLink, edit),
    call(ep.editLink, { ...edit, rounds: [10] }),
    call(ep.editLink, { ...edit, id: "blocked" })
  );
  events.push(call(ep.editLinkResult, { id: "pending" }));
  pending = false;
  events.push(call(ep.editLinkResult, { id: "pending" }), call(ep.editLink, edit));
  for (let i = 0; i < 33; i++) {
    events.push(call(ep.editLink, { ...edit, id: "edit-" + i }));
  }
  events.push(call(ep.editLinkResult, { id: "pending" }), calls);
  events.push(
    call(ep.editLink, { ...edit, id: "negative", rounds: [-1] }),
    call(ep.editLink, { ...edit, id: "Bad" }),
    call(ep.editLink, { ...edit, id: "too-many", rounds: new Array(257).fill(1) }),
    call(ep.openLink, { source: 0, app: "notes", id: "entry", local_date: 20261216 }),
    call(ep.openLink, { source: 0, app: "other", id: "entry", local_date: 20261216 })
  );
  live = false;
  events.push(call(ep.links, ""));
  live = true;
  provider = { ...provider };
  events.push(call(ep.editLinkResult, { id: "edit-32" }));
  return events;
}

equal(registryScenario(core), registryScenario(legacy), "registry differential");
equal(serviceScenario(core), serviceScenario(legacy), "service differential");
for (const value of ["", "notes.v1", "A", "é", "😀", "a".repeat(64), "a".repeat(65)]) {
  equal(core.validLinkName(value), oldContracts.validLinkName(value), "names");
}
const edit: any = {
  base: "old",
  id: "change",
  session_id: "session",
  deleted: false,
  rounds: [0, 2147483647],
  app: "notes",
  source: 0
};
for (const value of [
  edit,
  { ...edit, app: undefined, source: -100 },
  { ...edit, rounds: [1.5] },
  { ...edit, app: "Bad" }
]) {
  equal(
    core.encodeLinkEdit(value as any),
    oldWire.encodeLinkEdit(value as any),
    "edit wire bytes"
  );
}
for (const value of [
  { source: 2, id: "", local_date: 20261216 },
  { source: 0, app: "notes", id: "café 😀", local_date: 20261216 },
  { source: 1, id: "row", local_date: 1 },
  { source: 0, id: "row", local_date: 1 }
]) {
  equal(
    core.encodeLinkOpen(value as any),
    oldWire.encodeLinkOpen(value as any),
    "open wire bytes"
  );
}
for (const text of [
  undefined,
  "{",
  '{"status":"pending"}',
  '{"status":"ok","data":{"revision":"r2"}}',
  '{"status":"conflict","data":{"revision":"r2"}}',
  JSON.stringify({ status: "ok", data: snapshot(0, "r1") })
]) {
  equal(core.decodeLinkRead(text), oldWire.decodeLinkRead(text), "read wire");
  equal(core.decodeLinkReceipt(text), oldWire.decodeLinkReceipt(text), "receipt wire");
}
const value = snapshot(0, "r1");
check(adapter.validLinks(value), "valid links");
check(value.days[0].mood === 0, "legacy mood default");
check(adapter.canEditSession(value, value.days[0], true), "explicit view");
value.targets[0].view = undefined;
check(!adapter.canEditSession(value, value.days[0], false), "unknown view closed");
value.targets[0].view = "rounds";
check(
  adapter.sessionChange(value, value.days[0], 0, "save-round", "009", "edit")
    ?.rounds[0] === 9,
  "session save"
);
check(
  adapter.sessionChange(value, value.days[0], 0, "save-round", "٠١", "edit") ===
    undefined,
  "ASCII only"
);
check(
  adapter.sessionChange(value, value.days[0], 3, "delete-round", "", "edit") ===
    undefined,
  "round bounds"
);
const store = adapter.linkStore((ep, request) => {
  if (ep === adapter.linkEndpoints.links) {
    return JSON.stringify({ status: "ok", data: snapshot(0, "wire") });
  }
  return '{"status":"ok","data":{"revision":"r3"}}';
});
check(store.read!().data?.revision === "wire", "transport read");
check(store.edit!(edit).revision === "r3", "transport edit");
print("PASS app links legacy-wire registry scope receipts sessions transport");
