import type { secureBrowser } from "./secure-browser.ts";

// Compare the browser's support decision and the configuration it accepts.
export function codecConfig({ run }: ReturnType<typeof secureBrowser>) {
  const audio = `codec:'opus',numberOfChannels:1,sampleRate:48000`;
  const video = `codec:'vp8',width:32,height:16`;
  const decode = `codec:'vp8',codedWidth:32,codedHeight:16`;
  function fields(codec: string, base: string, values: Record<string, string>) {
    for (const [name, value] of Object.entries(values)) {
      const read =
        name === "description"
          ? `new Uint8Array(c.description as ArrayBuffer).join(',')`
          : name === "colorSpace"
            ? `c.colorSpace!.primaries`
            : `c.${name}`;
      run(
        codec + "Config." + name,
        `const base:${codec}Config={${base}};const config:${codec}Config={...base,${name}:${value}};const result=await window.${codec}.isConfigSupported(config);const c=result.config!;print(result.supported,${read});`
      );
    }
  }
  const sound = { codec: `'opus'`, sampleRate: `24000`, numberOfChannels: `2` };
  fields("AudioEncoder", audio, {
    ...sound,
    bitrate: `64000`,
    bitrateMode: `'variable'`
  });
  fields("AudioDecoder", audio, {
    ...sound,
    description: `new Uint8Array([79,112,117,115,72,101,97,100,1,1,0,0,128,187,0,0,0,0,0])`
  });
  fields("VideoEncoder", video, {
    codec: `'vp09.00.10.08'`,
    width: `64`,
    height: `32`,
    bitrate: `200000`,
    bitrateMode: `'constant'`,
    framerate: `24`,
    alpha: `'discard'`,
    contentHint: `'detail'`,
    hardwareAcceleration: `'prefer-software'`,
    latencyMode: `'realtime'`,
    scalabilityMode: `'L1T2'`
  });
  fields("VideoEncoder", video + `,displayWidth:64,displayHeight:32`, {
    displayWidth: "48",
    displayHeight: "24"
  });
  fields("VideoDecoder", decode, {
    codec: `'vp09.00.10.08'`,
    codedWidth: "64",
    codedHeight: "32",
    colorSpace: `{primaries:'bt709'}`,
    hardwareAcceleration: `'prefer-software'`,
    optimizeForLatency: `true`,
    description: `new Uint8Array([1,2,3])`
  });
  fields("VideoDecoder", decode + `,displayAspectWidth:4,displayAspectHeight:3`, {
    displayAspectWidth: "16",
    displayAspectHeight: "9"
  });
  for (const [field, value] of Object.entries({
    format: `'opus'`,
    complexity: "7",
    frameDuration: "10000",
    packetlossperc: "15",
    usedtx: "true",
    useinbandfec: "true"
  })) {
    run(
      "OpusEncoderConfig." + field,
      `const config:AudioEncoderConfig={${audio},opus:{${field}:${value}}};const r=await window.AudioEncoder.isConfigSupported(config);print(r.supported,r.config!.opus!.${field});`
    );
  }
  for (const [codec, field, base, format] of [
    ["AudioEncoder", "opus", audio, "opus"],
    [
      "AudioEncoder",
      "aac",
      `codec:'mp4a.40.2',sampleRate:44100,numberOfChannels:2`,
      "adts"
    ],
    ["VideoEncoder", "avc", `codec:'avc1.42001E',width:64,height:32`, "annexb"]
  ]) {
    const support = `const config:${codec}Config={${base},${field}:{format:'${format}'}};const r=await window.${codec}.isConfigSupported(config);`;
    run(
      codec + "Config." + field,
      support + `print(r.supported,r.config!.codec,r.config!.${field}!.format);`
    );
    if (field !== "opus") {
      run(
        (field === "aac" ? "Aac" : "Avc") + "EncoderConfig.format",
        support +
          `const other=await window.${codec}.isConfigSupported({...config,${field}:{format:'${field}'}});print(r.config!.${field}!.format,other.config!.${field}!.format);`
      );
    }
  }
}
