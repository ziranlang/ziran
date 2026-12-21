import { createRoot } from "ziran/react";
import { Showcase } from "./showcase";

const render = createRoot(Showcase);

export default (
  <window title="Material UI" w={800} h={840}>
    {render()}
  </window>
);
