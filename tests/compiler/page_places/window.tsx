import { where } from "./where.mjs";

export default function App() {
  return (
    <window title="Places" width={300} height={100}>
      <p>{where()}</p>
    </window>
  );
}
console.error(where());
