import { documents } from "../../../modules/storage/documents";
import { env, exit } from "../../../modules/process/process";
import { print } from "ziran";

const store = documents("stuck-driver");
let done = false;

/* Stores a text and exits at once, or prints the stored text with READ set. */
export default (
  <window title="Stuck driver" w={320} h={240}>
    <div
      style="width:320px;height:240px"
      onFrame={() => {
        if (!done && store.ready()) {
          done = true;

          if (env("READ")) {
            print(store.read("note").text);
          } else {
            store.write("note", "kept");
          }

          exit(3);
        }

        return true;
      }}
    >
      Text
    </div>
  </window>
);
