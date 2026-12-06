import { useState } from "ziran";
import "./css.css";

export function Counter() {
  const [n, setN] = useState(0);
  const inc = () => setN(n + 1);
  return (
    <div className="card">
      <p className="title">counter</p>
      <p>count: {n}</p>
      <button onClick={inc}>+1</button>
    </div>
  );
}

export default (
  <window title="css" w={260} h={180} bg="#101010">
    <Counter />
  </window>
);
