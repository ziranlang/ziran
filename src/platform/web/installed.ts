// Browser installed applications.

// The native runtime keeps one shared registry under the user's home
// directory and resolves the current installation of every application at
// each service call (see src/zx/apps.c). Browser pages share neither a
// filesystem nor a process boundary, so this module keeps the same registry
// layout in the origin's Cache Storage under the cache name "ziran-apps":
//
//   __ziran-apps/<id>/current                       install.json pointer
//   __ziran-apps/<id>/revisions/<seq>/artifact.zx   ZX image bytes
//
// Every page of the origin reads the same store, so an installation is
// shared across tabs exactly like the native registry is shared across
// processes. An installation stores the artifact bytes first and flips the
// current pointer second, so a concurrent reader always observes one
// complete revision. Pages refresh their snapshot after installing and
// whenever another document of the origin reports an installation over the
// "ziran-apps" BroadcastChannel. Every refresh re-reads the store and
// verifies each artifact digest, so a call resolves the last verified
// snapshot the way the native reader resolves the last atomically flipped
// pointer. A service call validates the envelope and compares the metadata
// with the request. Portable installations run in a child runtime without host
// capabilities except for an explicitly installed provider's one named
// binding. The provider is trusted same-origin JavaScript and carries its
// own digest and identity. An installed application cannot resolve other
// installations. Live installations route to the mounted browser runtime.
import { decode, isCurrentZxImage } from "../../zx/format.ts";
import { LiveApps, liveUnavailable, type LiveTarget } from "./live-apps.ts";
import { Runtime } from "./runtime.ts";
import type { SceneView } from "./ui.ts";

const CACHE_NAME = "ziran-apps";
const CHANNEL_NAME = "ziran-apps";
const POINTER_PREFIX = "__ziran-apps";
const IMAGE_LIMIT = 16 * 1024 * 1024;
const POINTER_LIMIT = 4096;
const MESSAGE_LIMIT = 1024 * 1024;
const PROBE_LIMIT = 4096;
const SEQUENCE_MAX = 2147483647;
const DISCOVERY_LIMIT = 128;
const textEncoder = new TextEncoder();
const hexDigest = /^[0-9a-f]{64}$/;
const serviceName = /^[a-z][a-z0-9-]{0,62}$/;
const contractName = /^[a-z][a-z0-9.-]{0,126}$/;

interface Provider {
  call(request: string): string | undefined;
  dispose?(): void;
}

interface ProviderModule {
  binding: string;
  prepare(): Provider;
}

/** One resolved installation of the shared store. */
interface Installation {
  id: string;
  api: number;
  sequence: number;
  digest: string;
  bytes: Uint8Array;
  live?: true;
  capabilities?: Record<string, number>;
  serviceDigest?: string;
  provider?: ProviderModule;
}

/** One loaded child runtime keyed by the artifact identity and contract. */
interface Child {
  key: string;
  service?: (request: string) => string | undefined;
  provider?: Provider;
}

/** The validated install.json record of one installation request. */
export interface InstallRecord {
  id: string;
  api: number;
  sequence: number;
  artifact: string;
  sha256: string;
  live?: true;
  service_sha256?: string;
  capabilities?: Record<string, number>;
}

let installations = new Map<string, Installation>();
const children = new Map<string, Child>();
let depth = 0;
let storeNoted = false;
let refreshGeneration = 0;
let prepareProviders = false;
type ServedView = Pick<
  SceneView,
  "signal" | "refresh" | "setServing" | "advanceServiceFrames"
>;
type ExportAt = (module: number, index: number) => unknown;

let mounted:
  | { runtime: Runtime; digest: string; view: ServedView; exportAt: ExportAt }
  | undefined;
let suspended = false;
const liveApps = new LiveApps(liveMatches, verifyLiveTarget, boundedMessage);

let channel: BroadcastChannel | undefined;
if (typeof BroadcastChannel !== "undefined") {
  channel = new BroadcastChannel(CHANNEL_NAME);
  channel.onmessage = () => {
    void refreshInstalledApps();
  };
}

/* The sha256 digest of one artifact as lowercase hex. */
async function sha256Hex(bytes: Uint8Array): Promise<string> {
  const digest = await crypto.subtle.digest(
    "SHA-256",
    bytes as unknown as BufferSource
  );
  const digits = "0123456789abcdef";
  let text = "";
  for (const byte of new Uint8Array(digest)) {
    text += digits.charAt(byte >>> 4) + digits.charAt(byte & 15);
  }
  return text;
}

function note(id: string, message: string): void {
  console.warn(`ziran: installed app ${id}: ${message}`);
}

function validName(id: string): boolean {
  return serviceName.test(id) && id !== "apps";
}

function positiveInteger(value: unknown): number | undefined {
  if (typeof value !== "number" || value < 1 || value > SEQUENCE_MAX) {
    return undefined;
  }
  if (Math.floor(value) !== value) {
    return undefined;
  }
  return value;
}

/* The store keys are origin-rooted absolute URLs, so every page resolves
   the same records regardless of its own document path. */
function storeKey(path: string): string {
  return new URL(`/${POINTER_PREFIX}/${path}`, self.location.origin).href;
}

function parseObject(text: string): Record<string, unknown> | undefined {
  let parsed: unknown;
  try {
    parsed = JSON.parse(text);
  } catch {
    return undefined;
  }
  if (parsed === null || typeof parsed !== "object" || Array.isArray(parsed)) {
    return undefined;
  }
  return parsed as Record<string, unknown>;
}

/* The install.json pointer: the application id, contract version, monotonic
   sequence, artifact name and sha256 digest, mirroring the native registry. */
function parsePointer(id: string, text: string): InstallRecord | undefined {
  const object = parseObject(text);
  if (!object) {
    return undefined;
  }
  const api = positiveInteger(object.api),
    sequence = positiveInteger(object.sequence),
    sha256 = object.sha256,
    service = object.service_sha256;
  if (
    object.id !== id ||
    api === undefined ||
    sequence === undefined ||
    object.artifact !== "artifact.zx" ||
    typeof sha256 !== "string" ||
    !hexDigest.test(sha256) ||
    (service !== undefined &&
      (typeof service !== "string" || !hexDigest.test(service))) ||
    (object.live !== undefined && (object.live !== true || service !== undefined))
  ) {
    return undefined;
  }
  const record: InstallRecord = { id, api, sequence, artifact: "artifact.zx", sha256 };
  if (object.live === true) {
    record.live = true;
  }
  if (typeof service === "string") {
    record.service_sha256 = service;
  }
  const capabilities = object.capabilities;
  if (capabilities !== undefined) {
    if (
      capabilities === null ||
      typeof capabilities !== "object" ||
      Array.isArray(capabilities)
    ) {
      return undefined;
    }
    const versions = capabilities as Record<string, unknown>;
    const names = Object.keys(versions).sort();
    if (names.length > 32) {
      return undefined;
    }
    record.capabilities = Object.create(null) as Record<string, number>;
    for (const name of names) {
      const version = positiveInteger(versions[name]);
      if (version === undefined || !contractName.test(name)) {
        return undefined;
      }
      record.capabilities[name] = version;
    }
  }
  return record;
}

function childKey(installation: Installation): string {
  return `${installation.sequence}:${installation.digest}:${installation.api}:${installation.serviceDigest || ""}`;
}

function liveRevision(sequence: number, digest: string, api: number): string {
  return `${sequence}:${digest}:${api}`;
}

function liveMatches(target: LiveTarget): boolean {
  const installation = installations.get(target.id);
  return (
    installation?.live === true &&
    installation.api === target.api &&
    liveRevision(installation.sequence, installation.digest, installation.api) ===
      target.revision &&
    typeof target.contract === "string" &&
    contractName.test(target.contract) &&
    positiveInteger(target.version) !== undefined &&
    installation.capabilities?.[target.contract] === target.version
  );
}

/* The writer uses this same lock. Dispatch and receipt each use the live
   pointer and its verified artifact, even before a snapshot refresh arrives. */
async function verifyLiveTarget(
  target: LiveTarget,
  expires: number,
  accept: () => void
): Promise<void> {
  const remaining = expires - Date.now();
  if (remaining <= 0) {
    return;
  }
  const signal = AbortSignal.timeout(remaining);
  try {
    await navigator.locks.request(
      `${CACHE_NAME}:${target.id}`,
      { mode: "shared", signal },
      async () => {
        const cache = await caches.open(CACHE_NAME);
        const pointer = await readBytes(
          await cache.match(storeKey(`${target.id}/current`)),
          POINTER_LIMIT
        );
        const record =
          pointer && parsePointer(target.id, new TextDecoder().decode(pointer));
        if (
          record?.live === true &&
          record.api === target.api &&
          liveRevision(record.sequence, record.sha256, record.api) ===
            target.revision &&
          record.capabilities?.[target.contract] === target.version &&
          (await verifiedAsset(
            cache,
            storeKey(`${record.id}/revisions/${record.sequence}/artifact.zx`),
            record.sha256
          )) &&
          expires > Date.now()
        ) {
          accept();
        }
      }
    );
  } catch (error) {
    if (!signal.aborted) {
      note(target.id, failure(error, "the live installation could not be verified"));
    }
  }
}

function dropChild(id: string) {
  const child = children.get(id);
  children.delete(id);
  try {
    child?.provider?.dispose?.();
  } catch (error) {
    note(id, failure(error, "provider disposal failed"));
  }
}

async function readBytes(response: Response | undefined, limit: number) {
  if (!response?.body) {
    return undefined;
  }
  const reader = response.body.getReader(),
    chunks: Uint8Array[] = [];
  let length = 0;
  for (;;) {
    const { done, value } = await reader.read();
    if (done) {
      break;
    }
    length += value.length;
    if (length > limit) {
      await reader.cancel();
      return undefined;
    }
    chunks.push(value);
  }
  const bytes = new Uint8Array(length);
  let offset = 0;
  for (const chunk of chunks) {
    bytes.set(chunk, offset);
    offset += chunk.length;
  }
  return bytes;
}

async function verifiedAsset(cache: Cache, key: string, digest: string) {
  const bytes = await readBytes(await cache.match(key), IMAGE_LIMIT);
  return bytes?.length && (await sha256Hex(bytes)) === digest ? bytes : undefined;
}

async function loadProvider(
  bytes: Uint8Array,
  record: InstallRecord
): Promise<ProviderModule> {
  const source = new TextDecoder("utf-8", { fatal: true }).decode(bytes);
  const url = URL.createObjectURL(new Blob([source], { type: "text/javascript" }));
  try {
    const { binding, identity, prepare } = await import(url);
    if (
      identity?.id !== record.id ||
      identity.api !== record.api ||
      typeof binding !== "string" ||
      !validName(binding) ||
      typeof prepare !== "function"
    ) {
      throw Error("provider identity or binding does not match install.json");
    }
    return { binding, prepare };
  } finally {
    URL.revokeObjectURL(url);
  }
}

/* "dew" exports "DewService": the CamelCase application id plus "Service". */
function serviceExportName(id: string): string {
  let name = "",
    start = true;
  for (const character of id) {
    if (character === "-") {
      start = true;
      continue;
    }
    name += start ? character.toUpperCase() : character;
    start = false;
  }
  return `${name}Service`;
}

/* One console line per failure, like the native stderr notes. */
function failure(error: unknown, context: string): string {
  if (error instanceof Error) {
    return error.message;
  }
  return `${context}: ${String(error)}`;
}

/* Re-read every current pointer of the shared store, verify each artifact
   digest and replace the resolved snapshot. Broken installations are noted
   and left out, exactly like unreadable native registry entries. */
export async function refreshInstalledApps(): Promise<void> {
  const generation = ++refreshGeneration;
  if (typeof caches === "undefined") {
    if (!storeNoted) {
      storeNoted = true;
      console.warn(
        "ziran: installed applications: this origin cannot keep a shared store (Cache Storage is unavailable)"
      );
    }
    installations = new Map();
    for (const id of children.keys()) {
      dropChild(id);
    }
    liveApps.unbind();
    return;
  }
  const cache = await caches.open(CACHE_NAME);
  const resolved = new Map<string, Installation>();
  for (const request of await cache.keys()) {
    const path = new URL(request.url).pathname;
    if (!path.startsWith(`/${POINTER_PREFIX}/`) || !path.endsWith("/current")) {
      continue;
    }
    const id = path.slice(POINTER_PREFIX.length + 2, path.length - "/current".length);
    if (!validName(id) || id.includes("/")) {
      continue;
    }
    const pointer = await readBytes(await cache.match(request), POINTER_LIMIT);
    if (!pointer) {
      note(id, "cannot read install.json within the pointer limit");
      continue;
    }
    const metadata = parsePointer(id, new TextDecoder().decode(pointer));
    if (!metadata) {
      note(id, "current pointer is not a valid install.json");
      continue;
    }
    const revision = `${id}/revisions/${metadata.sequence}`;
    const bytes = await verifiedAsset(
      cache,
      storeKey(`${revision}/artifact.zx`),
      metadata.sha256
    );
    if (!bytes) {
      note(id, "artifact does not match the recorded digest or cannot be read");
      continue;
    }
    if (!isCurrentZxImage(bytes)) {
      // Its digest matched, so the file is as it was installed.
      note(id, "built with another Ziran; update the app (not a current ZX image)");
      continue;
    }
    const installation: Installation = {
      id,
      api: metadata.api,
      sequence: metadata.sequence,
      digest: metadata.sha256,
      bytes,
      live: metadata.live,
      capabilities: metadata.capabilities,
      serviceDigest: metadata.service_sha256
    };
    if (metadata.service_sha256) {
      const provider = await verifiedAsset(
        cache,
        storeKey(`${revision}/service.js`),
        metadata.service_sha256
      );
      if (!provider) {
        note(id, "provider is missing or does not match the recorded digest");
        continue;
      }
      if (prepareProviders) {
        if (generation !== refreshGeneration) {
          return;
        }
        try {
          const previous = installations.get(id);
          installation.provider =
            previous?.provider && childKey(previous) === childKey(installation)
              ? previous.provider
              : await loadProvider(provider, metadata);
        } catch (error) {
          note(id, failure(error, "provider could not be loaded"));
          continue;
        }
      }
    }
    resolved.set(id, installation);
  }
  if (generation !== refreshGeneration) {
    return;
  }
  for (const [id, child] of children) {
    const installation = resolved.get(id);
    if (!installation || installation.live || child.key !== childKey(installation)) {
      dropChild(id);
    }
  }
  installations = resolved;
  bindMountedApp();
}

export async function activateInstalledApps(): Promise<void> {
  prepareProviders = true;
  await refreshInstalledApps();
}

/** Attach the real mounted ZX instance and the exact bytes used to decode it. */
export async function attachMountedApp(
  runtime: Runtime,
  bytes: Uint8Array,
  view: ServedView,
  exportAt: ExportAt = (module, index) => runtime.exportAt(module, index)
): Promise<void> {
  if (typeof caches === "undefined" || !navigator.locks || !isCurrentZxImage(bytes)) {
    return;
  }
  const { signal } = view;
  suspended = false;
  addEventListener(
    "pagehide",
    () => {
      suspended = true;
      liveApps.dispose();
    },
    { signal }
  );
  addEventListener(
    "pageshow",
    (event) => {
      if (event.persisted) {
        suspended = false;
        void refreshInstalledApps();
      }
    },
    { signal }
  );
  const digest = await sha256Hex(bytes);
  if (signal.aborted) {
    return;
  }
  mounted = { runtime, digest, view, exportAt };
  signal.addEventListener("abort", () => {
    if (mounted?.view === view) {
      liveApps.unbind();
      mounted = undefined;
    }
  });
  bindMountedApp();
}

function bindMountedApp(): void {
  if (!mounted || suspended) {
    return;
  }
  const { runtime, digest, view, exportAt } = mounted;
  const entry = runtime.program.modules[runtime.program.root];
  const strings = runtime.program.strings;
  for (const installation of installations.values()) {
    if (!installation.live || installation.digest !== digest) {
      continue;
    }
    const name = serviceExportName(installation.id);
    const index = entry.exports.findIndex((item) => strings[item.name] === name);
    if (index < 0) {
      continue;
    }
    const handler = exportAt(runtime.program.root, index);
    if (typeof handler !== "function") {
      continue;
    }
    const call = (request: string) => {
      try {
        if (request !== "api") {
          view.advanceServiceFrames();
        }
        depth++;
        try {
          const reply = handler(request);
          if (request !== "api") {
            view.refresh();
          }
          return boundedMessage(reply) ? reply : undefined;
        } finally {
          depth--;
        }
      } catch (error) {
        note(installation.id, failure(error, "the live service failed"));
        return undefined;
      }
    };
    liveApps.bind(
      installation.id,
      liveRevision(installation.sequence, digest, installation.api),
      () => {
        const probe = call("api");
        const identity = boundedMessage(probe, PROBE_LIMIT) && parseObject(probe);
        return (
          identity &&
          identity.id === installation.id &&
          identity.api === installation.api
        );
      },
      call,
      view.setServing
    );
    return;
  }
  liveApps.unbind();
}

function decodeInstallBytes(base64: unknown, asset: string) {
  if (typeof base64 !== "string" || base64.length > Math.ceil(IMAGE_LIMIT / 3) * 4) {
    throw Error(`${asset} bytes must arrive as one bounded base64 string`);
  }
  let binary: string;
  try {
    binary = atob(base64);
  } catch {
    throw Error(`${asset} bytes are not valid base64`);
  }
  if (!binary.length || binary.length > IMAGE_LIMIT) {
    throw Error(`${asset} must contain between 1 byte and 16 MiB`);
  }
  const bytes = new Uint8Array(binary.length);
  for (let i = 0; i < binary.length; i++) {
    bytes[i] = binary.charCodeAt(i);
  }
  return bytes;
}

async function storeRevisionFile(
  cache: Cache,
  key: string,
  bytes: Uint8Array<ArrayBuffer>,
  hash: string
) {
  if (await cache.match(key)) {
    if (!(await verifiedAsset(cache, key, hash))) {
      throw Error("conflict: this revision already contains different content");
    }
  } else {
    await cache.put(key, new Response(bytes));
  }
}

/* Install one revision into the shared store. The stable id, contract
   version, sequence, artifact name and recorded digest are validated like
   the native deployment script; a lower sequence is rejected as a downgrade,
   the same sequence is accepted only for identical content and metadata, and
   a higher sequence stores the artifact bytes before the pointer flips, so
   readers always see one complete revision. */
export async function installBrowserApp(
  metadata: unknown,
  artifact: string | Uint8Array,
  base64Service?: string
): Promise<InstallRecord> {
  if (metadata === null || typeof metadata !== "object" || Array.isArray(metadata)) {
    throw Error("metadata must be one install.json object");
  }
  const request = metadata as Record<string, unknown>;
  const id = request.id;
  if (typeof id !== "string" || !validName(id)) {
    throw Error(`invalid application id: ${JSON.stringify(request.id)}`);
  }
  const api = positiveInteger(request.api),
    sequence = positiveInteger(request.sequence);
  if (api === undefined || sequence === undefined) {
    throw Error("api and sequence must be integers between 1 and 2147483647");
  }
  if (request.artifact !== "artifact.zx") {
    throw Error("artifact must be artifact.zx");
  }
  const record = parsePointer(
    id,
    JSON.stringify({
      id,
      api,
      sequence,
      artifact: request.artifact,
      sha256: request.sha256,
      live: request.live,
      service_sha256: request.service_sha256,
      capabilities: request.capabilities
    })
  );
  if (!record) {
    throw Error("invalid digest, live mode or capability metadata");
  }
  if (typeof artifact !== "string" && artifact.length > IMAGE_LIMIT) {
    throw Error("artifact exceeds the installation limit");
  }
  const bytes =
    typeof artifact === "string"
      ? decodeInstallBytes(artifact, "artifact")
      : artifact.slice();
  if (!isCurrentZxImage(bytes)) {
    throw Error(
      "this app's file is damaged, or it was built with another Ziran. " +
        "Update the app, or build it again (not a current ZX image)"
    );
  }
  const service = record.service_sha256;
  if ((service !== undefined) !== (base64Service !== undefined)) {
    throw Error("service_sha256 and service.js must be supplied together");
  }
  const provider =
    service === undefined ? undefined : decodeInstallBytes(base64Service, "provider");
  const pointer = JSON.stringify(record);
  if (pointer.length > POINTER_LIMIT) {
    throw Error("install.json exceeds the pointer limit");
  }
  if (typeof caches === "undefined" || !navigator.locks) {
    throw Error(
      "this origin cannot keep a shared store (Cache Storage or Web Locks is unavailable)"
    );
  }
  const cache = await caches.open(CACHE_NAME);
  if ((await sha256Hex(bytes)) !== record.sha256) {
    throw Error("artifact digest does not match the recorded sha256");
  }
  if (provider && (await sha256Hex(provider)) !== service) {
    throw Error("provider digest does not match the recorded service_sha256");
  }
  await navigator.locks.request(`${CACHE_NAME}:${id}`, async () => {
    const pointerKey = storeKey(`${id}/current`);
    const current = await cache.match(pointerKey);
    const revision = `${id}/revisions/${sequence}`;
    const artifactKey = storeKey(`${revision}/artifact.zx`);
    const providerKey = storeKey(`${revision}/service.js`);
    if (current) {
      const currentBytes = await readBytes(current, POINTER_LIMIT);
      const text = currentBytes ? new TextDecoder().decode(currentBytes) : "";
      const installed = parsePointer(id, text);
      if (!installed) {
        throw Error("the current pointer is not a valid install.json");
      }
      if (sequence < installed.sequence) {
        throw Error(
          `downgrade rejected: sequence ${sequence} is below installed ${installed.sequence}`
        );
      }
      if (sequence === installed.sequence) {
        if (
          JSON.stringify(installed) !== pointer ||
          !(await verifiedAsset(cache, artifactKey, record.sha256)) ||
          (service && !(await verifiedAsset(cache, providerKey, service)))
        ) {
          throw Error(
            `conflict: sequence ${sequence} of ${id} already holds different content or metadata`
          );
        }
        return;
      }
    }
    const recordKey = storeKey(`${revision}/install.json`);
    const staged = await cache.match(recordKey);
    const stagedBytes = await readBytes(staged, POINTER_LIMIT);
    if (staged && (!stagedBytes || new TextDecoder().decode(stagedBytes) !== pointer)) {
      throw Error(`conflict: revision ${sequence} of ${id} has different metadata`);
    }
    if (!staged) {
      await cache.put(recordKey, new Response(pointer));
    }
    await storeRevisionFile(cache, artifactKey, bytes, record.sha256);
    if (provider && service) {
      await storeRevisionFile(cache, providerKey, provider, service);
    }
    await cache.put(pointerKey, new Response(pointer));
  });
  await refreshInstalledApps();
  if (channel) {
    channel.postMessage("installed");
  }
  return record;
}

export async function installLiveBrowserApp(directory: string): Promise<InstallRecord> {
  const url = new URL(directory, location.href);
  if (
    url.origin !== location.origin ||
    url.username ||
    url.password ||
    url.search ||
    url.hash ||
    !url.pathname.endsWith("/")
  ) {
    throw Error("expected a same-origin application directory ending in /");
  }
  const fetchAsset = async (name: string, limit: number) => {
    const response = await fetch(new URL(name, url), { redirect: "error" });
    const bytes = response.ok ? await readBytes(response, limit) : undefined;
    if (!bytes) {
      throw Error(`cannot read ${name} within the installation limit`);
    }
    return bytes;
  };
  const manifest = await fetchAsset("install.json", POINTER_LIMIT);
  const metadata = JSON.parse(
    new TextDecoder("utf-8", { fatal: true }).decode(manifest)
  );
  if (metadata?.live !== true) {
    throw Error("the installation record must declare a live application");
  }
  return installBrowserApp(metadata, await fetchAsset("index-web.zx", IMAGE_LIMIT));
}

function boundedMessage(text: unknown, limit = MESSAGE_LIMIT): text is string {
  return (
    typeof text === "string" &&
    text.length <= limit &&
    textEncoder.encode(text).length <= limit
  );
}

/* An installed child can call only its own provider's declared binding. */
function loadChild(id: string, installation: Installation): Child {
  const key = childKey(installation);
  const cached = children.get(id);
  if (cached && cached.key === key) {
    return cached;
  }
  dropChild(id);
  const child: Child = { key };
  children.set(id, child);
  try {
    const program = decode(installation.bytes);
    const module = installation.provider;
    const provider = module?.prepare();
    if (
      installation.serviceDigest &&
      (!module || !provider || typeof provider.call !== "function")
    ) {
      throw Error("provider did not initialize a service");
    }
    if (
      provider &&
      provider.dispose !== undefined &&
      typeof provider.dispose !== "function"
    ) {
      throw Error("provider disposal must be a function");
    }
    child.provider = provider;
    const runtime = new Runtime(program, {
      write: () => {},
      now: () => 0,
      readData: (_namespace, _key, initial) => initial,
      writeData: () => {},
      callService(name, request) {
        if (!provider || name !== module?.binding || !boundedMessage(request)) {
          return undefined;
        }
        const reply = provider.call(request);
        return boundedMessage(reply) ? reply : undefined;
      }
    });
    runtime.initialize();
    const entry = program.modules[program.root];
    const service = runtime.export(program.strings[entry.id], serviceExportName(id));
    if (typeof service !== "function") {
      throw Error("the artifact does not export the installed service");
    }
    const handler = service as (request: string) => string | undefined;
    const probe = handler("api"),
      identity = boundedMessage(probe, PROBE_LIMIT) ? parseObject(probe) : undefined;
    if (identity?.id !== id || identity.api !== installation.api) {
      throw Error("identity reply does not match install.json");
    }
    child.service = handler;
  } catch (error) {
    note(id, failure(error, "the installed service could not initialize"));
    dropChild(id);
    child.provider = undefined;
    children.set(id, child);
  }
  return child;
}

/* Resolve one `{"id":..,"api":..,"request":..}` envelope against the shared
   store exactly like the native zx_apps_service: the current installation
   is validated at call time and the reply is one string, or undefined when
   the installation is unavailable. */
export function appsServiceCall(request: string): string | undefined {
  if (depth || !boundedMessage(request)) {
    return undefined;
  }
  const envelope = parseObject(request);
  if (!envelope) {
    return undefined;
  }
  const version = positiveInteger(envelope.version);
  if (envelope.mode === "poll") {
    return liveApps.poll(envelope.invocation);
  }
  if (envelope.mode === "start") {
    const { id, contract, request: inner, foreground } = envelope;
    const api = positiveInteger(envelope.api);
    if (
      typeof id !== "string" ||
      !validName(id) ||
      api === undefined ||
      typeof contract !== "string" ||
      !contractName.test(contract) ||
      version === undefined ||
      typeof inner !== "string" ||
      (foreground !== undefined && typeof foreground !== "boolean")
    ) {
      return liveUnavailable;
    }
    const installation = installations.get(id);
    if (!installation) {
      return liveUnavailable;
    }
    const target = {
      id,
      api,
      revision: liveRevision(
        installation.sequence,
        installation.digest,
        installation.api
      ),
      contract,
      version
    };
    return liveMatches(target)
      ? liveApps.start(target, inner, foreground === true && document.hasFocus())
      : liveUnavailable;
  }
  if (envelope.mode !== undefined) {
    return undefined;
  }
  const discover = envelope.discover;
  if (discover !== undefined) {
    if (
      typeof discover !== "string" ||
      !contractName.test(discover) ||
      version === undefined
    ) {
      return undefined;
    }
    const matches: { id: string; api: number }[] = [];
    for (const id of [...installations.keys()].sort()) {
      const installation = installations.get(id);
      if (
        installation?.capabilities?.[discover] === version &&
        (installation.live || loadChild(id, installation).service)
      ) {
        if (matches.length === DISCOVERY_LIMIT) {
          return undefined;
        }
        matches.push({ id, api: installation.api });
      }
    }
    return JSON.stringify(matches);
  }
  const id = envelope.id,
    inner = envelope.request,
    api = positiveInteger(envelope.api);
  if (
    typeof id !== "string" ||
    id.length > 63 ||
    typeof inner !== "string" ||
    api === undefined
  ) {
    return undefined;
  }
  if (!validName(id)) {
    return undefined;
  }
  const installation = installations.get(id);
  if (!installation || installation.live) {
    return undefined;
  }
  if (installation.id !== id || installation.api !== api) {
    note(id, "installation metadata does not match the request");
    return undefined;
  }
  const contract = envelope.contract;
  if (
    contract !== undefined &&
    (typeof contract !== "string" ||
      !contractName.test(contract) ||
      version === undefined ||
      installation.capabilities?.[contract] !== version)
  ) {
    return undefined;
  }
  const child = loadChild(id, installation);
  if (!child.service) {
    return undefined;
  }
  depth++;
  let reply: string | undefined;
  try {
    reply = child.service(inner);
  } catch (error) {
    note(id, failure(error, "the installed service failed"));
  } finally {
    depth--;
  }
  return boundedMessage(reply) ? reply : undefined;
}

export function disposeInstalledApps(): void {
  liveApps.dispose();
  for (const id of children.keys()) {
    dropChild(id);
  }
  channel?.close();
  channel = undefined;
}

/** The resolved shared installations sorted by stable id. */
export function installedApps(): {
  id: string;
  api: number;
  sequence: number;
  sha256: string;
}[] {
  const list: {
    id: string;
    api: number;
    sequence: number;
    sha256: string;
  }[] = [];
  const ids = [...installations.keys()].sort();
  for (const id of ids) {
    const installation = installations.get(id);
    if (installation) {
      list.push({
        id,
        api: installation.api,
        sequence: installation.sequence,
        sha256: installation.digest
      });
    }
  }
  return list;
}
