import { useState } from "react";
import { StatusBar } from "react-native";
import { SafeAreaProvider, SafeAreaView } from "react-native-safe-area-context";
import { Clock } from "./Clock";
import { initial } from "./model";
import { clockFace } from "./time";

function face(now: number) {
  const t = new Date(now);
  return {
    ...clockFace(
      {
        year: t.getFullYear(),
        month: t.getMonth() + 1,
        day: t.getDate(),
        hour: t.getHours(),
        minute: t.getMinutes(),
        second: t.getSeconds()
      },
      t.getDay()
    ),
    millis: now % 1000
  };
}

function subscribe(callback: () => boolean) {
  const timer = setInterval(callback, 50);
  return () => clearInterval(timer);
}

export default function App() {
  const [state, save] = useState(initial);
  if (__DEV__ || !("HermesInternal" in globalThis)) {
    throw new Error("Expected release Hermes");
  }
  return (
    <SafeAreaProvider>
      <StatusBar barStyle="light-content" />
      <SafeAreaView style={{ flex: 1, backgroundColor: "#211b18" }}>
        <Clock
          state={state}
          save={save}
          busy={false}
          status=""
          face={face}
          subscribe={subscribe}
        />
      </SafeAreaView>
    </SafeAreaProvider>
  );
}
