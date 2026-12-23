/* Every text of React Native in react_text_direction.py stands above a paragraph of HTML
 * that must look the same. */
import {
  AppRegistry,
  Text,
  TextInput,
  View,
  renderApplication
} from "ziran/react/native";

const font = { fontFamily: "Liberation Sans", fontSize: 18, lineHeight: 24 } as const;
const page = "font: 18px/24px 'Liberation Sans'; margin: 0; color: #000";
const row = { width: 300, height: 24 } as const;

function Screen() {
  return (
    <View style={{ width: 300, height: 144 }}>
      <View style={row}>
        <Text style={font}>שלום (abc)!</Text>
      </View>
      <View style={{ ...row, direction: "rtl" }}>
        <Text style={font}>Hello (שלום)!</Text>
      </View>
      <View style={{ ...row, direction: "rtl" }}>
        <Text style={font}>
          123 <Text style={{ color: "#ff0000" }}>שלום</Text>.
        </Text>
      </View>
      <View style={{ ...row, height: 48 }}>
        <Text style={font}>{"abc!\nשלום!"}</Text>
      </View>
      <TextInput
        style={{ ...font, width: 300, height: 24, padding: 0, color: "#000000" }}
        defaultValue="שלום, abc!"
      />
    </View>
  );
}

AppRegistry.registerComponent("Direction", () => Screen);
AppRegistry.runApplication("Direction", { rootTag: 1 });

export default (
  <window title="Text direction" w={300} h={288}>
    <div style="height: 144px">{renderApplication(1)}</div>
    <div style="height: 144px; white-space: pre">
      <p dir="rtl" style={`${page}; text-align: left`}>
        שלום (abc)!
      </p>
      <p dir="ltr" style={`${page}; text-align: right`}>
        Hello (שלום)!
      </p>
      <p dir="rtl" style={`${page}; text-align: right`}>
        123 <span style="color: #ff0000">שלום</span>.
      </p>
      <p style={page}>abc!</p>
      <p dir="rtl" style={`${page}; text-align: left`}>
        שלום!
      </p>
      <p dir="rtl" style={page}>
        שלום, abc!
      </p>
    </div>
  </window>
);
