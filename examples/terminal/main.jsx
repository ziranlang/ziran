import { createRoot } from "ziran/react";
import { Shell } from "./main.tsx";

const render = createRoot(Shell);

export default (
  <window title="Shell" w={760} h={480}>
    {render()}
  </window>
);
