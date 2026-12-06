import { signal } from "ziran";

export function Counter({ start }: { start: number }) {
  const count = signal(start);
  return (
    <div padding={16}>
      <p>Count: {count.value}</p>
      <button
        onClick={() => {
          count.value += 1;
        }}
      >
        +1
      </button>
    </div>
  );
}
