// Audio module coverage: a generated WAV decodes on every host, the voice
// controls run, and invalid input fails. The browser opens its context on a
// trusted activation event, so play retries until the driver's activation
// click lands, which is the documented recovery workflow.

import {
  duration,
  isPlaying,
  load,
  play,
  release,
  stop
} from "../../../../modules/audio/audio";
import type { LoadResult } from "../../../../modules/audio/audio";
import { check, settle, until } from "./harness.ts";

/** 8 kHz mono 16-bit PCM WAV with half a second of a 440 Hz sine. */
function wav(seconds: number, frequency: number): number[] {
  const rate = 8000;
  const frames = Math.floor(rate * seconds);
  const bytes: number[] = [];

  const text = (value: string) => {
    for (let i = 0; i < value.length; i += 1) {
      bytes.push(value.charCodeAt(i));
    }
  };

  const u32 = (value: number) => {
    bytes.push(
      value & 255,
      (value >> 8) & 255,
      (value >> 16) & 255,
      (value >> 24) & 255
    );
  };

  const u16 = (value: number) => {
    bytes.push(value & 255, (value >> 8) & 255);
  };

  text("RIFF");
  u32(36 + frames * 2);
  text("WAVEfmt ");
  u32(16);
  u16(1);
  u16(1);
  u32(rate);
  u32(rate * 2);
  u16(2);
  u16(16);
  text("data");
  u32(frames * 2);

  for (let i = 0; i < frames; i += 1) {
    const sample = Math.floor(20000 * Math.sin((2 * Math.PI * frequency * i) / rate));
    u16(sample & 65535);
  }

  return bytes;
}

async function decode(bytes: number[]): Promise<LoadResult> {
  const loading = load(bytes);
  let result = loading.poll();
  let turns = 0;

  while (result.state === "pending" && turns < 200000) {
    await settle(1);
    turns += 1;
    result = loading.poll();
  }

  return result;
}

export async function run(): Promise<void> {
  const decoded = await decode(wav(0.5, 440));

  if (decoded.state !== "ready") {
    check("audio-load-wav", false, "generated WAV decodes to a ready sound");
    return;
  }

  check("audio-load-wav", true, "generated WAV decodes to a ready sound");
  const sound = decoded.sound;
  const known = await until(() => duration(sound) > 0, 20000);
  check(
    "audio-duration-half-second",
    known && Math.abs(duration(sound) - 0.5) < 0.06,
    "duration matches the half-second clip"
  );

  let voice = play(sound, { volume: 0 });
  let attempts = 0;

  while (voice === 0 && attempts < 60000) {
    await settle(1);
    attempts += 1;
    voice = play(sound, { volume: 0 });
  }

  check("audio-play-voice", voice > 0, "play starts a voice after host activation");

  if (voice > 0) {
    const started = await until(() => isPlaying(voice), 4000);
    check("audio-playing-state", started, "the voice reports itself as playing");
    stop(voice);
    const stopped = await until(() => !isPlaying(voice), 4000);
    check("audio-stop-stops", stopped, "stop ends the voice");
  }

  release(sound);
  const invalid = await decode([1, 2, 3, 4]);
  check(
    "audio-invalid-bytes-fail",
    invalid.state === "failed",
    "undecodable bytes report a failed load"
  );
}
