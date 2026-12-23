import { createRoot, useState } from "ziran/react";

function Counter() {
  const [count, setCount] = useState(0);
  return (
    <div style={{ padding: 16 }}>
      <p>count: {count}</p>
      <button onClick={() => setCount(count + 1)}>+1</button>
    </div>
  );
}

export default (
  <window title="counter" w={220} h={140}>
    {createRoot(Counter)}
  </window>
);
