import { print, service } from "ziran";

export function main() {
  const echo = service("echo");
  print(echo("héllo"));
  print(echo("again"));
}
