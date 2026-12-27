import {
  createComposition,
  composeView,
  mutableState,
  readState,
  writeState,
  disposeComposition
} from "ziran/ui/composition";
import { print } from "ziran";
import { permissionAction, multipleAction } from "./Permissions.kt";
export async function main() {
  const id = mutableState(1);
  let log = "";
  const root = createComposition(
    (scope: any) => {
      const n = readState(scope, id);
      return multipleAction(scope, (size: number) => {
        log += n + "/" + size;
      });
    },
    () => {}
  );
  const view = composeView(root);
  const fire: any = view();
  const pending = fire([]);
  writeState(id, 2);
  view();
  await pending;
  if (String(log) !== "2/0") throw new Error("callback " + log);
  const late = fire([]);
  disposeComposition(root);
  await late;
  if (String(log) !== "2/0") throw new Error("late result " + log);
  let rejected = false;
  try {
    fire([]);
  } catch {
    rejected = true;
  }
  if (!rejected) throw new Error("unregistered");
  const single = createComposition(
    (scope: any) =>
      permissionAction(scope, () => {
        throw new Error("unexpected grant");
      }),
    () => {}
  );
  const ask: any = composeView(single)();
  disposeComposition(single);
  rejected = false;
  try {
    ask("android.permission.CAMERA");
  } catch {
    rejected = true;
  }
  if (!rejected) throw new Error("single unregistered");
  print("Permission launchers passed");
}
