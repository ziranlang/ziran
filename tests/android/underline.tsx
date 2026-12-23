// The line below a TextInput that underlineColorAndroid colors. No test reads this page yet.
import { AppRegistry, TextInput, View } from "../../modules/react/native.c";

const fields: any[] = [
  { underlineColorAndroid: "#ff0000" },
  { underlineColorAndroid: "transparent" },
  {},
  {
    underlineColorAndroid: "#0000ff",
    style: { height: 80, backgroundColor: "#ffff00" }
  },
  { underlineColorAndroid: "#ff0000", style: { padding: 0 } },
  { underlineColorAndroid: "#ff0000", editable: false },
  { underlineColorAndroid: "#ff0000", autoFocus: true, showSoftInputOnFocus: false }
];

function App() {
  return (
    <View style={{ backgroundColor: "#ffffff", flex: 1 }}>
      {fields.map((field, index) => (
        <TextInput key={index} caretHidden {...field} />
      ))}
    </View>
  );
}

AppRegistry.registerComponent("Underline", () => App);
setTimeout(() => console.log("ready"), 1500);
