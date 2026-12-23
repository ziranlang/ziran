import {
  AppRegistry,
  renderApplication,
  Text,
  TextInput,
  View
} from "../../modules/react/native.c";

/* What a screen reader finds. accessible.py reads it with uiautomator. */
const App = () => (
  <View>
    <View accessible style={{ height: 60 }}>
      <Text>Monday</Text>
      <View>
        <Text>12 degrees</Text>
        <Text aria-hidden>hidden</Text>
      </View>
    </View>
    <View accessible accessibilityLabel="Own name" accessibilityHint="Opens the day">
      <Text>Not read</Text>
    </View>
    <View
      accessible
      accessibilityRole="progressbar"
      accessibilityValue={{ text: "Half" }}
    >
      <Text>50 %</Text>
    </View>
    <View accessible accessibilityState={{ busy: true }}>
      <Text>Loading</Text>
    </View>
    <View>
      <Text>Alone</Text>
    </View>
    <TextInput accessibilityLabel="Name" accessibilityHint="As on your card" />
  </View>
);

AppRegistry.registerComponent("accessible", () => App);
AppRegistry.runApplication("accessible", { rootTag: 1 });

export default () => <window title="Accessible">{renderApplication(1)}</window>;
