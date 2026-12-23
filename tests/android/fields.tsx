import { useState } from "../../modules/react/index.c";
import {
  AppRegistry,
  renderApplication,
  ScrollView,
  Text,
  TextInput,
  View
} from "../../modules/react/native.c";

/* The sizes of fields that say little or nothing about their own. Build it once with
 * `ziran build` and once with React Native itself; both should name the same sizes. */
const gray = { backgroundColor: "#dddddd" };
const lines = "one\ntwo\nthree";
const fields: Record<string, any> = {
  plain: { defaultValue: "Some words" },
  empty: {},
  hint: { placeholder: "Some words" },
  big: { defaultValue: "Some words", style: { fontSize: 20 } },
  bare: { defaultValue: "Some words", style: { padding: 0 } },
  sides: { defaultValue: "Some words", style: { paddingHorizontal: 20 } },
  top: { defaultValue: "Some words", style: { paddingTop: 0 } },
  edge: { defaultValue: "Some words", style: { borderWidth: 3 } },
  high: { defaultValue: "Some words", style: { lineHeight: 30 } },
  many: { defaultValue: lines, multiline: true },
  four: { defaultValue: lines, multiline: true, numberOfLines: 4 },
  one: { defaultValue: "one", multiline: true },
  narrow: {
    defaultValue: "Some words that wrap",
    multiline: true,
    style: { width: 90 }
  }
};
const sizes: Record<string, string> = {};

const App = () => {
  const [told, tell] = useState("");
  return (
    <View style={{ flex: 1 }}>
      <Text style={{ height: 90, fontSize: 9 }}>{"sizes: " + told}</Text>
      <ScrollView>
        <View style={{ alignItems: "flex-start" }}>
          {Object.entries(fields).map(([name, props]) => (
            <TextInput
              key={name}
              {...props}
              style={[gray, { marginBottom: 2 }, props.style]}
              onLayout={(event: any) => {
                const { width, height } = event.nativeEvent.layout;
                sizes[name] = `${name} ${width.toFixed(1)}x${height.toFixed(1)}`;
                tell(Object.values(sizes).join(", "));
              }}
            />
          ))}
        </View>
      </ScrollView>
    </View>
  );
};

AppRegistry.registerComponent("fields", () => App);
AppRegistry.runApplication("fields", { rootTag: 1 });

export default () => (
  <window title="Fields" w={411} h={800}>
    {renderApplication(1)}
  </window>
);
