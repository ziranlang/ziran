import {
  StatusBar,
  TurboModuleRegistry,
  useWindowDimensions,
  type TurboModule
} from "react-native";
import { SafeAreaProvider, SafeAreaView } from "react-native-safe-area-context";
import { TaskManager } from "./TaskManager";
import { createMonitor } from "./mobile";

interface TaskService extends TurboModule {
  request: (command: string) => string | null;
}

const service = TurboModuleRegistry.getEnforcing<TaskService>("TaskManager");

const monitor = createMonitor(
  (command) => service.request(command) ?? undefined,
  JSON.parse
);

function subscribe(callback: () => boolean) {
  const timer = setInterval(callback, 100);
  return () => clearInterval(timer);
}

export default function App() {
  const { width } = useWindowDimensions();
  if (__DEV__ || !("HermesInternal" in globalThis)) {
    throw new Error("Expected release Hermes");
  }
  return (
    <SafeAreaProvider>
      <StatusBar barStyle="dark-content" />
      <SafeAreaView style={{ flex: 1, backgroundColor: "#fafafa" }}>
        <TaskManager standalone width={width} monitor={monitor} subscribe={subscribe} />
      </SafeAreaView>
    </SafeAreaProvider>
  );
}
