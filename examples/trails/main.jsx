import { createRoot } from "ziran/react";
import { Guide } from "./main.tsx";

const render = createRoot(Guide);

export default (
  <window title="Field guide" w={393} h={745}>
    {render()}
  </window>
);
