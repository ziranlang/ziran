import { component } from "ziran/react";
import { Image, Text, View } from "ziran/react/native";
import { type Box, scenes } from "./layout.ts";

const nodes: any = {};

const Item = component(({ box, path }: { box: Box; path: string }) => {
  const ref = (node: any) => {
    nodes[path] = node;
  };
  const children = (box.children ?? []).map((child, index) => (
    <Item key={String(index)} box={child} path={`${path}.${index}`} />
  ));
  if (box.as === "Text") {
    return <Text ref={ref} style={box.style} />;
  }
  if (box.as === "Image") {
    return <Image ref={ref} style={box.style} />;
  }
  return (
    <View ref={ref} style={box.style}>
      {children}
    </View>
  );
});

/** Every scene, each at the top left corner of the window. */
export const Boxes = component(() => (
  <View>
    {scenes.map((scene) => (
      <View key={scene.id} style={{ position: "absolute", left: 0, top: 0 }}>
        <Item box={scene.root} path={scene.id} />
      </View>
    ))}
  </View>
));

const place = (path: string, origin: number[]): number[] => {
  let found: any = null;
  nodes[path]?.measureInWindow((x: any, y: any, width: any, height: any) => {
    found = [x - origin[0]!, y - origin[1]!, width, height];
  });
  return found;
};

export const measured = () => {
  const boxes: Record<string, any> = {};
  for (const { id, root } of scenes) {
    const start = place(id, [0, 0]);
    boxes[id] = [place(id, start)].concat(
      (root.children ?? []).flatMap((child, index) => [
        place(`${id}.${index}`, start),
        ...(child.children ?? []).map((_, inner) =>
          place(`${id}.${index}.${inner}`, start)
        )
      ])
    );
  }
  return boxes;
};
