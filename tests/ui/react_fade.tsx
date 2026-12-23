import { service } from "ziran";
import { useState } from "ziran/react";
import {
  AppRegistry,
  Image,
  Pressable,
  Text,
  View,
  renderApplication
} from "ziran/react/native";

/* tests/ui/react_fade.py writes two photos that take a while to decode. */
const folder = service("image-folders");
const send = (request: Record<string, unknown>) =>
  JSON.parse(folder(JSON.stringify(request)) ?? "{}") as {
    state: string;
    image: number;
  };

send({ op: "restore", location: "PICTURES" });
const photos = [0, 1].map((index) => send({ op: "image", index }).image);

let renders = 0;

const Photo = ({ image, fade }: { image: number; fade: number }) => {
  renders += 1;
  return (
    <Image
      source={{ __ziranImage: image } as any}
      fadeDuration={fade}
      style={{ width: 200, height: 100, marginTop: 10, backgroundColor: "#0000ff" }}
    />
  );
};

const App = () => {
  const [shown, show] = useState(false);
  return (
    <View>
      <Pressable
        style={{ height: 40, backgroundColor: "#cccccc" }}
        onPress={() => {
          if (shown) {
            console.log("renders", renders);
          } else if (
            photos.every((image) => send({ op: "poll", image }).state !== "pending")
          ) {
            show(true);
          }
        }}
      >
        <Text>{shown ? "count" : "show"}</Text>
      </Pressable>
      {shown && <Photo image={photos[0]} fade={3000} />}
      {shown && <Photo image={photos[1]} fade={0} />}
    </View>
  );
};

AppRegistry.registerComponent("fade", () => App);
AppRegistry.runApplication("fade", { rootTag: 1 });

export default () => (
  <window title="Fade" w={400} h={300}>
    {renderApplication(1)}
  </window>
);
