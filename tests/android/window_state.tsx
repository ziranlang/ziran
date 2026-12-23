import { useEffect, useState } from "../../modules/react/index.c";
import AsyncStorage from "../../modules/react/async-storage.c";
import { AppRegistry, AppState, Text, View } from "../../modules/react/native.c";

// Writes down each change of the window's state, saves it in the handler and once more
// after waiting for the first write. window_state.py ends the app right after Home.
// The text "slow" or "error" left by an earlier start makes the next pause go wrong.
function Page() {
  const [states, setStates] = useState("");
  const [saved, setSaved] = useState("...");
  useEffect(() => {
    let list = "";
    const told = async (state: string) => {
      list += state + " ";
      console.log("window-state " + state + " " + AppState.currentState);
      setStates(list);
      await AsyncStorage.setItem("handler", list);
      await AsyncStorage.setItem("waited", list);
    };
    Promise.all([AsyncStorage.getItem("handler"), AsyncStorage.getItem("waited")]).then(
      (texts: any[]) => {
        console.log("window-saved " + texts.join("| "));
        setSaved(texts.join("| "));
      }
    );
    const all = [
      AppState.addEventListener("change", told),
      AppState.addEventListener("focus", () => told("focus")),
      AppState.addEventListener("blur", () => told("blur"))
    ];
    return () => all.forEach((one: any) => one.remove());
  }, []);
  return (
    <View style={{ padding: 40 }}>
      <Text>{"states " + states}</Text>
      <Text>{"saved " + saved}</Text>
      <Text
        onPress={() => {
          console.log("window-slow");
          AppState.addEventListener("change", () => {
            const end = Date.now() + 8000;
            while (Date.now() < end) {}
            console.log("window-slow-done");
          });
        }}
      >
        slow
      </Text>
    </View>
  );
}

AppRegistry.registerComponent("window-state", () => Page);
