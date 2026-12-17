import { print } from "ziran";
import { start, poll } from "../../../modules/http/text.ts";
import { sleep } from "../../../modules/process/process.ts";

export function main() {
  const request = start({
    url: "https://ziran-lang.org/core",
    method: "GET",
    headers: [],
    body: "",
    timeout: 10000,
    maxBytes: 524288
  });
  if (request.state !== "started") {
    print(request.state);
    return;
  }
  let response = poll(request.id);
  while (response.state === "pending") {
    sleep(10);
    response = poll(request.id);
  }
  if (response.state === "done") {
    print(response.status);
  } else {
    print(response.state);
  }
}
