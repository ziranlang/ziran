import { print } from "ziran";
import { appendSample, average100 } from "../../../modules/statistics/samples.ts";

export function main() {
  const samples = [1, 2, 3];
  appendSample(samples, 9, 3);
  print(samples[0]);
  print(average100(samples));
}
