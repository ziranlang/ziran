import { createRoot } from "ziran/react";
import { App } from "./main.tsx";

const render = createRoot(App);

export default (
  <window title="Folder" w={480} h={440}>
    {render()}
  </window>
);
