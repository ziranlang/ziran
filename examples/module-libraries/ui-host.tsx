// The same real ZX window lifecycle for every hosted frontend example.
import { exit } from "../../modules/process/process";
import type { Element } from "ziran";

export function scrollViewport(): Element {
  return (
    <div id="sdk-scroll-port" style="width:200px;height:100px;overflow-y:auto">
      <div id="sdk-scroll-content" style="width:200px;height:400px">
        Scroll fixture
      </div>
    </div>
  );
}

export function exampleHost(run: any, content?: Element): Element {
  let invoked = false;
  return (
    <window title="SDK library example" w={320} h={240}>
      <div
        id="sdk-example-host"
        style="width:320px;height:240px"
        onFrame={() => {
          if (!invoked) {
            invoked = true;
            if (run() === 1) {
              exit(1);
            }
            exit(0);
          }
          return false;
        }}
      >
        {content}
      </div>
    </window>
  );
}
