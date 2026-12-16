import { print } from "ziran";
import { startPaste } from "./paste";
import { exampleHost } from "../../examples/module-libraries/ui-host";

export default exampleHost(() => {
  print(JSON.stringify(startPaste()));
  return 0;
});
