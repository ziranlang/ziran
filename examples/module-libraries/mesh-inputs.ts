// Disposable local inputs for Mesh examples. No account is read or registered.
import { generate, publicKey, sign, verify } from "../../modules/mldsa44/keys.ts";
import { createKeys, accountSigner } from "../../modules/mesh/keys.ts";
import { createDevice } from "../../modules/mesh/device.ts";
import { start, poll, cancel } from "../../modules/http/text.ts";
import { documents } from "../../modules/storage/documents.ts";
import { randomId } from "ziran";

export function provider(): any {
  return { generate, publicKey, sign, verify };
}

export function transport(): any {
  return { start, poll, cancel };
}

export function storage(): any {
  return documents("zx-example-mesh-client");
}

export function randomSource(): any {
  return () => randomId();
}

export function newKeys(): any {
  const result = createKeys(provider());
  if (!result.ok) {
    throw new Error("Could not create an ephemeral identity");
  }
  return result.keys;
}

// Deliberately omit the origin. Operations must reject an unconfigured node
// locally, before a transport call. The session starts signed out.
export function options(): any {
  const keys = newKeys();
  const generated = createDevice(provider());
  if (!generated.ok) {
    throw new Error("Could not create an ephemeral device");
  }
  const accountId = keys.accountId;
  const clientId = randomId();
  const origin = "";
  const session = {
    origin,
    accountId,
    clientId,
    value: {
      token: "",
      alias: "",
      aliasKnown: false,
      picture: 0,
      pictureKnown: false,
      expiresIn: 0,
      serverTime: 0,
      loginTime: 0,
      expiresAt: 0
    }
  };
  return {
    origin,
    accountId,
    clientId,
    session,
    keys,
    provider: provider(),
    identity: { accountId, clientId, publicKey: keys.publicKey, restore: false },
    client: () => ({ state: "ready", id: clientId }),
    current: () => true,
    twoFactor: "",
    account: { accountId, clientId },
    appId: "zx-example",
    device: generated.identity.device,
    release: generated.identity.release,
    body: "{}",
    path: "/api/v1/blobs/",
    sign: accountSigner(keys, provider()),
    random: () => randomId(),
    now: () => Date.now()
  };
}
