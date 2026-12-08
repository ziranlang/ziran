import { signal, readData, writeData } from "ziran";
import { twice } from "../math/math";

export interface CounterProps {
  id: string;
  label: string;
  start?: number;
}

// The caller owns the label and storage scope. Each component instance keeps
// its own signal and uses the same portable data API as other Tao components.
export function Counter(props: CounterProps) {
  const count = signal(readData(props.id, "count", props.start ?? 2));

  function double(): void {
    count.value = twice(count.value);
    writeData(props.id, "count", count.value);
  }

  return (
    <button id={props.id} onClick={double}>
      {props.label}: {count.value}
    </button>
  );
}
