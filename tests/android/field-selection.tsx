// tests/ui/react_field_selection.py: what a TextInput selects by itself or is asked to.
import { useRef, useState } from "../../modules/react/index.c";
import { AppRegistry, TextInput, View } from "../../modules/react/native.c";

const say = (name: string) => (event: any) => {
  const { start, end } = event.nativeEvent.selection;
  console.log(name + " " + start + " " + end);
};
const look = { height: 40, padding: 0, fontSize: 16 };

function App() {
  const field = useRef<any>(null);
  const [held, setHeld] = useState<any>({ start: 1, end: 3 });
  const ask = (text: string) => {
    if (text === "s") {
      field.current.focus();
      field.current.setSelection(2, 4);
    } else if (text === "c") {
      field.current.clear();
      console.log("focused " + field.current.isFocused());
    } else if (text === "h") {
      setHeld({ start: 4 });
    }
  };
  return (
    <View>
      <TextInput
        selectTextOnFocus
        defaultValue="hello"
        onSelectionChange={say("all")}
        style={look}
      />
      <TextInput
        ref={field}
        defaultValue="abcdef"
        onSelectionChange={say("asked")}
        onChangeText={(text: string) => console.log("text " + text)}
        style={look}
      />
      <TextInput
        selection={held}
        defaultValue="holding"
        onSelectionChange={say("held")}
        style={look}
      />
      <TextInput value="" onChangeText={ask} style={look} />
    </View>
  );
}

AppRegistry.registerComponent("Selection", () => App);
setTimeout(() => console.log("ready"), 500);
