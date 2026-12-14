import { StatusBar } from "react-native";
import { useState } from "react";
import { SafeAreaProvider, SafeAreaView } from "react-native-safe-area-context";
import { Calculator, createCalculator } from "./Calculator";

export default function App() {
  const [model] = useState(() =>
    createCalculator(
      () => {},
      () => {}
    )
  );
  if (__DEV__ || !("HermesInternal" in globalThis)) {
    throw new Error("Expected release Hermes");
  }
  return (
    <SafeAreaProvider>
      <StatusBar barStyle="dark-content" />
      <SafeAreaView
        style={{
          flex: 1,
          paddingHorizontal: 16,
          paddingTop: 12,
          paddingBottom: 16,
          backgroundColor: "#fafafa"
        }}
      >
        <Calculator model={model} />
      </SafeAreaView>
    </SafeAreaProvider>
  );
}
