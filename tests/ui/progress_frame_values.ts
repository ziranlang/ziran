import { print } from "ziran";
import { LinearProgress } from "../../modules/mui/linear-progress";

function check(value: boolean, message: string): void {
  if (!value) throw new Error(message);
}

const retained = { bindings: true as const };
let calls = 0;
const props = {
  id: "determinate",
  label: () => "Determinate",
  value: () => 25,
  onFrame: (time: number) => {
    calls++;
    check(time === 125, "determinate timestamp changed");
    return retained;
  }
};
const determinate = LinearProgress(props) as any;
check(
  typeof determinate.props.onFrame === "function",
  "determinate frame handler missing"
);
check(determinate.props.onFrame(125) === retained, "determinate frame result changed");
check(calls === 1, "determinate frame callback count changed");
check(determinate.props["aria-valuenow"]() === 25, "determinate value changed");

for (const result of [false, true, undefined]) {
  const props = {
    id: "result",
    label: () => "Result",
    value: () => 50,
    onFrame: () => result
  };
  const view = LinearProgress(props) as any;
  check(view.props.onFrame(0) === result, "determinate boolean/void result changed");
}

function bar(view: any): string {
  return view.children[0][1].props.style();
}

const original = LinearProgress({ id: "original", label: () => "Original" }) as any;
let current: any;
let observed = "";
let ticks = 0;
let expectedTime = 100;
let callbackResult: any = false;
const animatedProps = {
  id: "animated",
  label: () => "Animated",
  onFrame: (time: number) => {
    ticks++;
    check(time === expectedTime, "animated timestamp changed");
    observed = bar(current);
    return callbackResult;
  }
};
current = LinearProgress(animatedProps) as any;
for (const result of [false, true, undefined, retained]) {
  callbackResult = result;
  const time = expectedTime;
  check(original.props.onFrame(time) === undefined, "built-in clock contract changed");
  check(
    current.props.onFrame(time) === undefined,
    "caller suppressed indeterminate refresh"
  );
  check(bar(current) === bar(original), "indeterminate animation changed");
  check(observed === bar(original), "caller ran before the built-in clock");
  check(
    bar(current) ===
      ["flex-grow:0;", "flex-grow:30;", "flex-grow:30;", "flex-grow:0;"][ticks - 1],
    "indeterminate bar did not follow the real 1800ms cycle"
  );
  expectedTime += 600;
}
check(ticks === 4, "indeterminate caller was not invoked exactly once per tick");
print("PASS Material progress host callbacks and real animation clock");
