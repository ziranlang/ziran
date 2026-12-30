import { wait } from "../case.ts";
import type { Drawn, Launch } from "../surround.ts";
import { nodes, show } from "./lists.ts";

/* An application of React Native's own registry, from the tree that Fabric mounts. */
declare const require: (name: string) => any;
const { AppRegistry } = require("react-native");
const ids = (tag: number) =>
  nodes(tag)
    .map((node) => node.props.nativeID)
    .filter(Boolean);

export const launch: Launch = async (key, parameters) => {
  const { rootTag } = parameters;
  AppRegistry.runApplication(key, parameters);
  for (let i = 0; i < 200 && !(globalThis as any).fabricRoots.get(rootTag)?.node; i++) {
    await wait(5);
  }
  await wait(20);
  return {
    ids: () => ids(rootTag),
    grounds: () => [
      ...new Set(
        nodes(rootTag)
          .map((node) => node.props.backgroundColor)
          .filter((color) => color != null)
          .map((color) => `#${(color >>> 0).toString(16).slice(2)}`)
      )
    ]
  };
};

export const drawn: Drawn = async (element) => ids(await show(element));
