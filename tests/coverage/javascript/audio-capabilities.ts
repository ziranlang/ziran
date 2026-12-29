import type { secureBrowser } from "./secure-browser.ts";
// The origin grant exposes hardware capabilities to enumeration. Never start an
// audio stream, print an identifier or assume a particular device configuration.
const start = `const host=window.parent as Window & typeof globalThis;if(!(host.navigator.mediaDevices instanceof host.MediaDevices))throw Error('Missing navigator.mediaDevices');const response=await host.fetch('/probe/audio-capabilities',{method:'POST'});if(response.status!==204)throw Error(await response.text());const devices=await host.navigator.mediaDevices.enumerateDevices();const input=devices.find(d=>d.kind==='audioinput') as InputDeviceInfo;const caps=input.getCapabilities();`;

export function audioCapabilities({ group }: ReturnType<typeof secureBrowser>) {
  group("MediaTrackCapabilities", start, {
    channelCount: `const range=caps.channelCount!;print(Number.isInteger(range.min),Number.isInteger(range.max),range.min!>0,range.max!>=range.min!);`,
    sampleRate: `const range=caps.sampleRate!;print(Number.isInteger(range.min),Number.isInteger(range.max),range.min!>0,range.max!>=range.min!);`,
    groupId: `print(typeof caps.groupId,caps.groupId!.length>0,caps.groupId===input.groupId);`
  });
}
