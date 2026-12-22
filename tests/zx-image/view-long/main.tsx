// More children, clickable rows and pictures than the 512 there once were.
import { signal } from "ziran";
import still from "../view-three/quarters.png";

const version = signal(0);
const items: number[] = [];
for (let i = 0; i < 2000; i++) {
  items.push(i);
}

export default (
  <window title="Long lists" w={300} h={200} bg="#808080">
    <main style="margin:0;padding:0">
      <div
        style="height:20px"
        onClick={() => {
          items.splice(1000, 1);
          items.splice(500, 0, 9001, 9002);
          version.value++;
          console.log("rows " + items.length);
        }}
      >
        {"edit " + version.value}
      </div>
      <div id="rows" style="height:60px;overflow:auto">
        <ul style="margin:0;padding:0">
          {items.slice(0, items.length + version.value * 0).map((item) => (
            <li style="height:20px" onClick={() => console.log("row " + item)}>
              {"row " + item}
            </li>
          ))}
        </ul>
      </div>
      <div style="display:flex;flex-wrap:wrap;height:60px;overflow:hidden">
        {items.slice(0, 600).map(() => (
          <img src={still} style="width:10px;height:10px" />
        ))}
      </div>
    </main>
  </window>
);
