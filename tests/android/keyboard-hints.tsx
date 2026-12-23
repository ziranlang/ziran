import {
  AppRegistry,
  renderApplication,
  TextInput,
  View
} from "../../modules/react/native.c";

/* Each field asks for another keyboard. keyboard-hints.py reads what Android gets. */
const fields = [
  {},
  { autoCapitalize: "none", autoCorrect: false, returnKeyType: "go" },
  { autoCapitalize: "words", autoCorrect: true, returnKeyType: "next" },
  { autoCapitalize: "characters", enterKeyHint: "search" },
  { keyboardType: "email-address", autoCapitalize: "none" },
  { inputMode: "tel" },
  { keyboardType: "url", returnKeyType: "send" },
  { keyboardType: "number-pad" },
  { multiline: true },
  { showSoftInputOnFocus: false }
] as any[];

const App = () => (
  <View>
    {fields.map((props, i) => (
      <TextInput
        key={i}
        {...props}
        style={{ height: 30, backgroundColor: i % 2 ? "#ffcc00" : "#00ccff" }}
        onSubmitEditing={() => console.log("submit", i)}
      />
    ))}
  </View>
);

AppRegistry.registerComponent("hints", () => App);
AppRegistry.runApplication("hints", { rootTag: 1 });

export default () => <window title="Keyboard hints">{renderApplication(1)}</window>;
