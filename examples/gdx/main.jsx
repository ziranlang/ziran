import { Screen, closeGame } from "./main.tsx";

export default (
  <window title="Petal Catch" w={400} h={600} bg="#102c29" onCloseRequest={closeGame}>
    <Screen />
  </window>
);
