import { signal } from "ziran";
import { createComposition, composeView } from "ziran/ui/composition";
import { brushes } from "./Brushes.kt";

export default function Brushes() {
  const version = signal(0);
  const root = createComposition(
    (scope) => brushes(scope),
    () => version.value++
  );
  const view = composeView(root);
  return (
    <window title="Compose brushes" w={200} h={500}>
      <div style="width:200px;height:500px">
        {() => {
          version.value;
          return view();
        }}
      </div>
    </window>
  );
}
