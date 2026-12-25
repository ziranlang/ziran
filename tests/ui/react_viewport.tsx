import { viewport } from "ziran";
import { AppRegistry, renderApplication, View } from "../../modules/react/native.c";

function App() {
  const size = viewport();
  console.log(`render ${size.width}x${size.height}`);
  return View({ style: { width: size.width, height: size.height } });
}

AppRegistry.registerComponent("Surface", () => App, false);
AppRegistry.runApplication("Surface", { rootTag: 1 }, 1);
export default (
  <window title="Surface" w={640} h={360}>
    {renderApplication(1)}
  </window>
);
