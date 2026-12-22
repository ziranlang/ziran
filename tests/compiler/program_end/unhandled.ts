import { print } from "ziran";

export function main(): void {
  void Promise.reject(Error("nobody listens"));
  print("start");
}
