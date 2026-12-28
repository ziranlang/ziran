import { print, signal } from "ziran";
import { createComposition, composeView } from "ziran/ui/composition";
import { lists } from "./Lists.kt";

const STEPS: Record<string, number> = { a: 30, b: 60, c: 0, d: 101, e: 100, f: -1, g: 102 };

export default function Lists() {
  const version = signal(0);
  let act: (step: number) => void = () => {};
  const root = createComposition(
    (scope) =>
      lists(
        scope,
        (run: (step: number) => void) => {
          act = run;
        },
        (line: string) => print(line)
      ),
    () => version.value++
  );
  const view = composeView(root);
  return (
    <window title="Compose lists" w={200} h={440}>
      <div
        style="width:200px;height:440px"
        onDocumentKeyDown={(event: any) => {
          const step = STEPS[event.key];
          if (step === undefined) return false;
          act(step);
          return true;
        }}
      >
        {() => {
          version.value;
          return view();
        }}
      </div>
    </window>
  );
}
