import tone from "./fixtures/runtime-tone.wav";
import { bounds as elementBounds } from "ziran";

// Imported encoded audio is a real SDK Resource, shared by every frontend.
export function toneResource(): any {
  return tone;
}

export { isPlaying as voicePlaying } from "../../modules/audio/audio";

export function bounds(id: string): any {
  return elementBounds(id);
}
