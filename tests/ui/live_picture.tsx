import { native, type ImageHandle } from "ziran";

const picture = native("test.picture") as (name: string) => ImageHandle;

/* Only the last picture's box depends on what is in it. */
export default (
  <window title="Live pictures" w={400} h={300}>
    <main style="position:relative;width:300px;height:200px">
      <img
        id="placed"
        style="position:absolute;left:10%;top:10%;width:50%;height:75%"
        src={picture("placed")}
        onFrame={() => ({ offsetX: 1, offsetY: 0, source: picture("placed") })}
      />
      <img
        id="pixels"
        style="width:40px;height:30px"
        src={picture("pixels")}
        onFrame={() => ({ offsetX: 0, offsetY: 0, source: picture("pixels") })}
      />
      <img
        id="natural"
        src={picture("natural")}
        onFrame={() => ({ offsetX: 0, offsetY: 0, source: picture("natural") })}
      />
    </main>
  </window>
);
