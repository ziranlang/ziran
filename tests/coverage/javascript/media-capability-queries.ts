import type { browserProbes } from "./browser.ts";

const setup = `const m=window.navigator.mediaCapabilities;`;
const video = `{contentType:'video/webm; codecs="vp8"',width:320,height:240,bitrate:125000,framerate:24}`;
const audio = `{contentType:'audio/webm; codecs="opus"',channels:'2',bitrate:64000,samplerate:48000}`;

export function mediaCapabilityQueries({
  run,
  group
}: ReturnType<typeof browserProbes>) {
  group("MediaCapabilities", setup, {
    prototype: `print(Object.getPrototypeOf(m)===window.MediaCapabilities.prototype,m.constructor===window.MediaCapabilities);`
  });
  run(
    "MediaCapabilities",
    setup +
      `print(Object.prototype.toString.call(m));try{Reflect.construct(window.MediaCapabilities,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "Navigator.mediaCapabilities",
    setup +
      `print(m instanceof window.MediaCapabilities,m===window.navigator.mediaCapabilities,Reflect.set(window.navigator,'mediaCapabilities',null));`
  );
  for (const [method, type] of [
    ["decodingInfo", "file"],
    ["encodingInfo", "webrtc"]
  ]) {
    run(
      "MediaCapabilities." + method,
      setup +
        `const r=await m.${method}({type:'${type}',audio:${type === "webrtc" ? "{contentType:'audio/opus'}" : audio}});print(r.supported);try{await m.${method}({type:'${type}'});}catch(e){print((e as Error).name);}`,
      true
    );
    run(
      method === "decodingInfo"
        ? "MediaDecodingConfiguration.type"
        : "MediaEncodingConfiguration.type",
      setup +
        `let read=false;const r=await m.${method}({get type(){read=true;return '${type}' as const;},video:${type === "webrtc" ? video.replace('video/webm; codecs="vp8"', "video/VP8") : video}});print(read,r.supported);`,
      true
    );
  }
  const decode = setup + `const r=await m.decodingInfo({type:'file',audio:${audio}});`;
  for (const key of ["supported", "powerEfficient", "smooth"]) {
    run(
      "MediaCapabilitiesInfo." + key,
      decode + `print(typeof r.${key},r.${key});`,
      true
    );
  }
  run(
    "MediaCapabilitiesDecodingInfo.keySystemAccess",
    decode + `print('keySystemAccess' in r,r.keySystemAccess===null);`,
    true
  );
  for (const [kind, config, extras] of [
    ["audio", audio, ``],
    [
      "video",
      video,
      `colorGamut:'srgb',hdrMetadataType:'smpteSt2086',scalabilityMode:'L1T1',transferFunction:'srgb'`
    ]
  ]) {
    run(
      "MediaConfiguration." + kind,
      setup +
        `let read=false;const r=await m.decodingInfo({type:'file',get ${kind}(){read=true;return ${config};}});print(read,r.supported);`,
      true
    );
    const fields = [config.slice(1, -1), extras].filter(Boolean).join(",");
    for (const entry of fields.split(",")) {
      const [key, value] = entry.split(":");
      const base = config.slice(1, -1);
      const getter = `get ${key}(){read=true;return ${value} as const;}`;
      const members = base.includes(entry)
        ? base.replace(entry, getter)
        : base + "," + getter;
      const hdr =
        key === "hdrMetadataType"
          ? `for(const type of ['media-source','webrtc'] as const){const result=await m.decodingInfo({type,video:{...${video},contentType:type==='webrtc'?'video/VP8':'video/webm; codecs="vp8"',hdrMetadataType:'smpteSt2086'}});print(type,result.supported);}`
          : "";
      run(
        (kind === "audio" ? "Audio" : "Video") + "Configuration." + key,
        setup +
          `let read=false;try{const r=await m.decodingInfo({type:'file',${kind}:{${members}}});print(read,r.supported);}catch(e){print(read,(e as Error).name);}` +
          hdr,
        true
      );
    }
  }
  const keys = `keySystem:'org.w3.clearkey',initDataType:'webm',distinctiveIdentifier:'optional',persistentState:'optional',sessionTypes:['temporary'],audio:{robustness:''},video:{robustness:''}`;
  for (const entry of ["", ...keys.split(",")]) {
    const key = entry.split(":")[0];
    const members = entry
      ? keys.replace(
          entry,
          `get ${key}(){read=true;return ${entry.slice(key.length + 1)};}`
        )
      : keys;
    const selector = entry
      ? `keySystemConfiguration:{${members}}`
      : `get keySystemConfiguration(){read=true;return {${members}};}`;
    run(
      entry
        ? "MediaCapabilitiesKeySystemConfiguration." + key
        : "MediaDecodingConfiguration.keySystemConfiguration",
      setup +
        `let read=false;try{const r=await m.decodingInfo({type:'media-source',audio:${audio},video:${video},${selector}} as MediaDecodingConfiguration);print(read,r.supported);}catch(e){print(read,(e as Error).name);}`,
      true
    );
  }
}
