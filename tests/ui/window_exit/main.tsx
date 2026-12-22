import { exit } from "../../../modules/process/process";
import { print } from "ziran";

let done = false;
export default (
  <window title="Exit" w={320} h={240}>
    <div
      style="width:320px;height:240px"
      onFrame={() => {
        if (!done) {
          done = true;
          print("out");
          exit(3);
        }
        return true;
      }}
    >
      Text
    </div>
  </window>
);
