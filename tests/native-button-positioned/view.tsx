import { print } from "ziran";
import marker from "./marker.png";
import "./view.css";

function rowClick() {
  print("PASS row button click");
  return true;
}

function autoClick() {
  print("PASS auto button click");
  return true;
}

function columnClick() {
  print("PASS column button click");
  return true;
}

export default (
  <window title="Positioned button children regression" w={440} h={330} bg="#ffffff">
    <main>
      <button className="row" onClick={rowClick}>
        <div className="flow" />
        <img src={marker} alt="Positioned marker" />
        <div className="badge" />
      </button>
      <button className="column" onClick={columnClick}>
        <div className="flow" />
        <img src={marker} alt="Positioned marker" />
        <div className="badge" />
      </button>
    </main>
    <aside>
      <button className="auto" onClick={autoClick}>
        <div className="natural" />
        <img src={marker} alt="Auto-width positioned marker" />
        <div className="badge" />
      </button>
    </aside>
  </window>
);
