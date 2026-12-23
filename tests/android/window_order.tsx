import { useEffect } from "../../modules/react/index.c";
import { AppRegistry, AppState, Text, View } from "../../modules/react/native.c";

// The order of the window's states, to compare with stock React Native.
function Page() {
  useEffect(() => {
    const told = (state: string) =>
      console.log("window-state " + state + " " + AppState.currentState);
    console.log("window-start " + AppState.currentState);
    AppState.addEventListener("change", told);
    AppState.addEventListener("focus", () => told("focus"));
    AppState.addEventListener("blur", () => told("blur"));
  }, []);
  return (
    <View style={{ padding: 40 }}>
      <Text>order</Text>
    </View>
  );
}

AppRegistry.registerComponent("order", () => Page);
