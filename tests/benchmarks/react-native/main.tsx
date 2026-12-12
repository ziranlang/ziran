import { signal } from "ziran";
import { axis, color } from "./grid";

const step = signal(0);

export default (
  <window title="Grid" w={288} h={288}>
    <div
      style="width:288px;height:288px"
      onClick={() => {
        step.value += 1;
      }}
    >
      {axis.map((y) => (
        <div style="display:flex;flex-direction:row;height:24px">
          {axis.map((x) => (
            <div
              style={`width:24px;height:24px;background-color:${color(step.value, x, y)}`}
            />
          ))}
        </div>
      ))}
    </div>
  </window>
);
