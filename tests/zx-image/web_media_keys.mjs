// Clear Key: requests, licences and the states of keys.
const say = (...v) => print(...v);
const err = async (n, f) => {
  try {
    say(n, String(await f()));
  } catch (e) {
    say(n, e.name + ": " + e.message);
  }
};
const K = "org.w3.clearkey";
const conf = {
  initDataTypes: ["keyids"],
  videoCapabilities: [{ contentType: 'video/webm; codecs="vp8"' }]
};
const ask = (k, c) => navigator.requestMediaKeySystemAccess(k, c);
await err("none", () => navigator.requestMediaKeySystemAccess());
await err("empty", () => ask("", [conf]));
await err("no conf", () => ask(K, []));
await err("other", () => ask("com.widevine.alpha", [conf]));
await err("bare", () => ask(K, [{}]));
for (const [n, c] of Object.entries({
  plain: conf,
  only: { audioCapabilities: [{ contentType: "audio/webm" }] },
  opus: { audioCapabilities: [{ contentType: "audio/webm;codecs=opus" }] },
  wrong: { videoCapabilities: [{ contentType: "video/foo" }] },
  mixed: {
    initDataTypes: ["foo", "webm", "cenc", "keyids"],
    videoCapabilities: [
      { contentType: "video/foo" },
      { contentType: 'video/webm;codecs="vp9"', robustness: "" }
    ]
  },
  robust: {
    videoCapabilities: [{ contentType: 'video/webm;codecs="vp9"', robustness: "HW" }]
  },
  foo: { initDataTypes: ["foo"], videoCapabilities: conf.videoCapabilities },
  persist: { ...conf, persistentState: "required" },
  id: { ...conf, distinctiveIdentifier: "required" },
  lic: { ...conf, sessionTypes: ["persistent-license"] },
  opt: { ...conf, distinctiveIdentifier: "optional", persistentState: "optional" },
  scheme: {
    videoCapabilities: [
      { contentType: 'video/webm;codecs="vp9"', encryptionScheme: "cbcs" },
      { contentType: 'video/webm;codecs="vp9"', encryptionScheme: "zzz" }
    ]
  },
  badtype: { ...conf, sessionTypes: ["x"] },
  emptyct: { videoCapabilities: [{ contentType: "" }] }
}))
  await err(n, async () => JSON.stringify((await ask(K, [c])).getConfiguration()));
const keys = await (await ask(K, [conf])).createMediaKeys();
await err("new", () => new MediaKeys());
await err("new", () => new MediaKeySession());
await err("new", () => new MediaKeyStatusMap());
await err("cert", () => keys.setServerCertificate(new Uint8Array(0)));
await err("cert", () => keys.setServerCertificate());
await err("policy", () => keys.getStatusForPolicy({ minHdcpVersion: "9" }));
await err("policy", () => keys.getStatusForPolicy({}));
await err("policy", () => keys.getStatusForPolicy());
await err("type", () => keys.createSession("x"));
await err("plic", () => keys.createSession("persistent-license"));
const s = keys.createSession();
const enc = (v) => new TextEncoder().encode(JSON.stringify(v));
const log = [];
for (const t of ["message", "keystatuseschange"])
  s.addEventListener(t, (e) =>
    log.push(
      t +
        ":" +
        e.constructor.name +
        ":" +
        (e.messageType ?? "") +
        ":" +
        (e.message ? new TextDecoder().decode(e.message) : "") +
        ":" +
        s.keyStatuses.size
    )
  );
say(s.sessionId + "|", s.expiration, s.keyStatuses.size);
await err("early update", () => s.update(enc({})));
await err("early remove", () => s.remove());
await err("early close", () => s.close());
await err("no type", () => keys.createSession().generateRequest("", enc({})));
await err("no data", () =>
  keys.createSession().generateRequest("keyids", new Uint8Array(0))
);
const s1 = keys.createSession();
await err("bad type", () => s1.generateRequest("foo", enc({})));
await err("again", () =>
  s1.generateRequest("keyids", enc({ kids: ["AAECAwQFBgcICQoLDA0ODw"] }))
);
const tryit = async (n, t, d) => {
  const x = keys.createSession();
  await err(n, () => x.generateRequest(t, d));
  return x;
};
await tryit("not json", "keyids", new Uint8Array([1, 2]));
await tryit("no kids", "keyids", enc({}));
await tryit("empty kids", "keyids", enc({ kids: [] }));
await tryit("bad kid", "keyids", enc({ kids: ["*"] }));
await tryit("long kid", "keyids", enc({ kids: ["A".repeat(800)] }));
await tryit("webm", "webm", new Uint8Array([1, 2, 3]));
await tryit("webm long", "webm", new Uint8Array(600));
await tryit("cenc", "cenc", new Uint8Array(40));
const kid = "AAECAwQFBgcICQoLDA0ODw",
  kid2 = "EBESExQVFhcYGRobHB0eHw";
await err("request", () => s.generateRequest("keyids", enc({ kids: [kid] })));
say(typeof s.sessionId, /^\w+$/.test(s.sessionId));
await err("twice", () => s.generateRequest("keyids", enc({ kids: [kid] })));
await new Promise((ok) => setTimeout(ok, 30));
say(log.join());
log.length = 0;
const jwk = (k, v = "AAAAAAAAAAAAAAAAAAAAAA", o = {}) => ({
  kty: "oct",
  kid: k,
  k: v,
  ...o
});
for (const [n, d] of Object.entries({
  empty: {},
  "no keys": { keys: [] },
  "bad key": { keys: [{ kty: "oct" }] },
  rsa: { keys: [jwk(kid, undefined, { kty: "RSA" })] },
  short: { keys: [jwk(kid, "AAAA")] },
  badtype: { keys: [jwk(kid)], type: "zz" },
  one: { keys: [jwk(kid)] },
  same: { keys: [jwk(kid)], type: "temporary" },
  two: { keys: [jwk(kid2), jwk(kid)] },
  change: { keys: [jwk(kid, "AQAAAAAAAAAAAAAAAAAAAA")] }
})) {
  await err(n, () => s.update(enc(d)));
  await new Promise((ok) => setTimeout(ok, 20));
  say(log.join() + "|" + s.keyStatuses.size);
  log.length = 0;
}
await err("empty upd", () => s.update(new Uint8Array(0)));
say([...s.keyStatuses].map(([k, v]) => [new Uint8Array(k).join(".") + "=" + v]).join());
const m = s.keyStatuses;
say(
  m === s.keyStatuses,
  m.get(new Uint8Array(1)),
  m.has(new Uint8Array(16)),
  Object.prototype.toString.call(m),
  Object.prototype.toString.call(m.entries()),
  Object.prototype.toString.call(s),
  s.expiration
);
await err("load", () => s.load("a"));
await err("load none", () => keys.createSession().load(""));
const closed = s.closed;
await err("remove", () => s.remove());
await new Promise((ok) => setTimeout(ok, 30));
say(log.join() + "|" + s.keyStatuses.size + [...s.keyStatuses.values()].join());
log.length = 0;
await err("upd after", () => s.update(enc({ keys: [jwk(kid)] })));
await err("close", () => s.close());
await new Promise((ok) => setTimeout(ok, 30));
say(log.join(), await closed, s.keyStatuses.size);
await err("closed upd", () => s.update(enc({ keys: [jwk(kid)] })));
await err("closed rm", () => s.remove());
await err("closed close", () => s.close());
const v = document.createElement("video"),
  w = document.createElement("video");
say(v.mediaKeys, v.onencrypted, v.onwaitingforkey);
await err("set", () => v.setMediaKeys(keys));
await err("set two", () => w.setMediaKeys(keys));
await err("set same", () => v.setMediaKeys(keys));
await err("set odd", () => v.setMediaKeys({}));
await err("set none", () => v.setMediaKeys());
await err("ev", () => {
  const e = new MediaKeyMessageEvent("message");
});
await err("ev", () => {
  const e = new MediaKeyMessageEvent("message", {
    message: new ArrayBuffer(1),
    messageType: "x"
  });
});
await err("enc", () => {
  const e = new MediaEncryptedEvent("encrypted");
  return e.initDataType + "|" + e.initData;
});
await err("enc", () => {
  const e = new MediaEncryptedEvent("encrypted", {
    initDataType: "webm",
    initData: new ArrayBuffer(3)
  });
  return e.initDataType + "|" + e.initData.byteLength;
});
say(
  Object.getOwnPropertyNames(MediaKeys.prototype).join(),
  Object.getOwnPropertyNames(MediaKeySession.prototype).join(),
  Object.getOwnPropertyNames(MediaKeyStatusMap.prototype).join(),
  Object.getOwnPropertyNames(MediaKeySystemAccess.prototype).join()
);
const mc = navigator.mediaCapabilities;
const A = { contentType: 'audio/webm; codecs="opus"' },
  V = {
    contentType: 'video/webm; codecs="vp8"',
    width: 320,
    height: 240,
    bitrate: 1,
    framerate: 24
  };
const cap = async (n, f) =>
  err(n, async () => {
    const r = await f();
    return JSON.stringify([
      r.supported,
      r.smooth,
      r.powerEfficient,
      r.keySystemAccess?.keySystem,
      "keySystemAccess" in r,
      Object.keys(r).join()
    ]);
  });
await cap("file", () => mc.decodingInfo({ type: "file", audio: A, video: V }));
await cap("nocodec", () =>
  mc.decodingInfo({ type: "file", audio: { contentType: "audio/webm" } })
);
await cap("mse", () => mc.decodingInfo({ type: "media-source", audio: A, video: V }));
await cap("wav", () =>
  mc.decodingInfo({ type: "file", audio: { contentType: "audio/wav" } })
);
await cap("webrtc", () =>
  mc.decodingInfo({
    type: "webrtc",
    audio: { contentType: "audio/opus" },
    video: { ...V, contentType: "video/VP8" }
  })
);
await cap("webrtc file", () => mc.decodingInfo({ type: "webrtc", audio: A }));
await cap("two", () =>
  mc.decodingInfo({
    type: "file",
    audio: { contentType: 'audio/webm; codecs="opus, vorbis"' }
  })
);
await cap("enc webrtc", () =>
  mc.encodingInfo({
    type: "webrtc",
    audio: { contentType: "audio/opus" },
    video: { ...V, contentType: "video/VP9" }
  })
);
await cap("enc webrtc", () =>
  mc.encodingInfo({ type: "webrtc", video: { ...V, contentType: "video/foo" } })
);
await cap("record", () => mc.encodingInfo({ type: "record", audio: A, video: V }));
await cap("record", () =>
  mc.encodingInfo({ type: "record", video: { ...V, contentType: "video/webm" } })
);
await cap("ks", () =>
  mc.decodingInfo({
    type: "media-source",
    video: V,
    keySystemConfiguration: { keySystem: K }
  })
);
await cap("ks", () =>
  mc.decodingInfo({
    type: "file",
    audio: A,
    video: V,
    keySystemConfiguration: { keySystem: K, initDataType: "webm", audio: {}, video: {} }
  })
);
await cap("ks bad", () =>
  mc.decodingInfo({
    type: "file",
    audio: A,
    keySystemConfiguration: { keySystem: "x.y" }
  })
);
await cap("ks audio only", () =>
  mc.decodingInfo({
    type: "file",
    audio: A,
    keySystemConfiguration: { keySystem: K, video: {} }
  })
);
