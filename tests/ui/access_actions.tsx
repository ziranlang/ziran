import { useState } from "../../modules/react/index.c";
import {
  AppRegistry,
  Pressable,
  renderApplication,
  Text,
  TextInput,
  View
} from "../../modules/react/native.c";

function App() {
  const [shared, setShared] = useState(false);
  return (
    <View>
      <View
        accessible
        testID="actions"
        style={{ height: 60 }}
        accessibilityActions={
          shared
            ? [{ name: "pin" }]
            : [
                { name: "activate" },
                { name: "longpress" },
                { name: "increment" },
                { name: "decrement" },
                { name: "expand" },
                { name: "collapse" },
                { name: "pin", label: "Épingler" },
                { name: "share", label: "Share" }
              ]
        }
        onAccessibilityAction={(event) => {
          console.log(event.nativeEvent.actionName);
          if (event.nativeEvent.actionName === "share") {
            setShared(true);
          }
        }}
      />
      <View
        accessible
        testID="disabled"
        style={{ height: 60 }}
        accessibilityState={{ disabled: true }}
        accessibilityActions={[{ name: "activate" }]}
        onAccessibilityAction={() => console.log("unexpected")}
      />
      <View
        accessible
        testID="plain"
        style={{ height: 60 }}
        onAccessibilityAction={() => console.log("unexpected")}
      />
      <View
        accessible
        testID="silent"
        style={{ height: 40 }}
        accessibilityActions={[{ name: "activate" }]}
      />
      <View
        accessible
        testID="adjustable"
        accessibilityRole="adjustable"
        style={{ height: 40 }}
        accessibilityActions={[{ name: "increment" }]}
        onAccessibilityAction={(event) => console.log(event.nativeEvent.actionName)}
      />
      <Pressable testID="card">
        <Text>A card</Text>
        <View>
          <Text>with words</Text>
          <Pressable testID="inside">
            <Text>Open</Text>
          </Pressable>
        </View>
      </Pressable>
      <Pressable testID="apart" accessible={false}>
        <Text testID="own">Own words</Text>
      </Pressable>
      <button id="bold" aria-pressed="true">
        Bold
      </button>
      <button id="italic" aria-pressed="false">
        Italic
      </button>
      <button id="day" role="tab" aria-selected="true">
        Day
      </button>
      <button id="week" role="tab" aria-selected="false">
        Week
      </button>
      <input id="timer" type="range" min="10" max="120" step="5" value="30" />
      <input id="mix" type="range" min="0" max="1" step="0.05" value="0.35" />
      <TextInput testID="ordinary" value="Visible" />
      <TextInput
        testID="secret"
        accessibilityLabel="Hidden password"
        secureTextEntry
        value="Private"
      />
    </View>
  );
}

AppRegistry.registerComponent("Actions", () => App);
AppRegistry.runApplication("Actions", { rootTag: 1 });
export default () => <window title="Actions">{renderApplication(1)}</window>;
