import React, { useState } from "react";
import { View } from "react-native";
import { axis, color } from "./grid";

export default function App() {
  const [step, setStep] = useState(0);
  if (__DEV__ || !global.HermesInternal) {
    throw new Error("Run the release build with Hermes");
  }
  return (
    <View style={{ width: 288, height: 288 }} onTouchEnd={() => setStep(step + 1)}>
      {axis.map((y) => (
        <View key={y} style={{ flexDirection: "row" }}>
          {axis.map((x) => (
            <View
              key={x}
              style={{ width: 24, height: 24, backgroundColor: color(step, x, y) }}
            />
          ))}
        </View>
      ))}
    </View>
  );
}
