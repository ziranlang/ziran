import { createRoot } from "ziran/react";
import { App } from "./main.tsx";

const render = createRoot(App);

export default (
  <window title="Coffee or tea?" w={420} h={570}>
    <main className="mui brew">{render()}</main>
  </window>
);
