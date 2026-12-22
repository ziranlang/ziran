// Runs the element cases in stock React Native, one full-size screen per component.
import React from "react";
import * as native from "react-native";
import { measure } from "../case.ts";
import { elements, tree, types } from "../elements.ts";

const { AppRegistry, Dimensions, PixelRatio, Platform, View } = native;
const components = [...new Set(Object.values(types))];
const trees = Object.fromEntries(components.map((name) => [name, {}]));

function Screen() {
  React.useEffect(() => {
    setTimeout(async () => {
      const { width, height } = Dimensions.get("screen");
      const { major, minor, patch } = Platform.constants.reactNativeVersion;
      const version = `${major}.${minor}.${patch}`;
      const host = { version, api: Platform.Version, density: PixelRatio.get() };
      console.log("host", JSON.stringify({ ...host, width, height }));
      await measure(
        elements(() => trees),
        (line) => console.log(line)
      );
    }, 1000);
  }, []);
  return React.createElement(
    View,
    { style: { flex: 1 } },
    components.map((name) =>
      React.createElement(
        View,
        { key: name, style: { position: "absolute", inset: 0 } },
        tree(React.createElement, native, name, trees[name])
      )
    )
  );
}

AppRegistry.registerComponent("ElementCases", () => Screen);
