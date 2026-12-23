// A request that waits brings the larger engine, whose calls take more of the stack.
import "./calls.py";
import { executeBinary } from "ziran/http/text";

if (Date.now() < 5) {
  executeBinary({
    url: "http://127.0.0.1/",
    method: "GET",
    headers: [],
    timeout: 100,
    maxBytes: 100,
    body: []
  });
}
console.log("end");
