import { useState } from "../../modules/react/index.c";
import {
  AppRegistry,
  RefreshControl,
  ScrollView,
  View
} from "../../modules/react/native.c";

// A list that is pulled down to refresh. It is shorter than its window, which a pull
// doesn't need, and the disc stands 20 points lower than usual.
function Page() {
  const [refreshing, setRefreshing] = useState(false);
  function refresh() {
    console.log("refresh");
    setRefreshing(true);
    setTimeout(() => {
      console.log("done");
      setRefreshing(false);
    }, 1500);
  }
  return (
    <ScrollView
      style={{ flex: 1, backgroundColor: "#ffffff" }}
      refreshControl={
        <RefreshControl
          refreshing={refreshing}
          onRefresh={refresh}
          progressViewOffset={20}
          progressBackgroundColor="#00ff00"
          colors={["#ff0000"]}
        />
      }
    >
      <View style={{ height: 20, backgroundColor: "#0000ff" }} />
    </ScrollView>
  );
}

AppRegistry.registerComponent("Refresh", () => Page);
console.log("ready");
