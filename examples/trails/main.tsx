import { viewport } from "ziran";
import { createRoot, useState, useMemo } from "../../modules/react";
import { Button, Typography } from "../../modules/mui/material";
import { Carousel, carouselState } from "../../modules/mui/carousel";
import { Switch } from "../../modules/mui/switch";
import "../../modules/mui/selection.css";
import "../../modules/mui/platform.css";
import "./trails.css";

const trails = [
  {
    name: "Sunrise Ridge",
    region: "Alpine lake",
    distance: "8.4 km",
    time: "3 h 20",
    gain: "470 m",
    sky: "#f6c598",
    far: "#c36a49",
    mid: "#723c41",
    near: "#352737",
    water: "#f4a269"
  },
  {
    name: "North Shore",
    region: "Glacier basin",
    distance: "5.6 km",
    time: "1 h 40",
    gain: "105 m",
    sky: "#aedce1",
    far: "#528fa3",
    mid: "#285367",
    near: "#142f45",
    water: "#67b3bd"
  },
  {
    name: "Cedar Pass",
    region: "High forest",
    distance: "12.2 km",
    time: "4 h 10",
    gain: "680 m",
    sky: "#f0d8a3",
    far: "#a5a268",
    mid: "#477760",
    near: "#193f38",
    water: "#91bc91"
  }
];

function Landscape(props: { index: number }) {
  const place = trails[props.index];
  const width = Math.max(240, Math.min(viewport().width - 40, 600));
  return (
    <section className="trail">
      <svg
        width={width}
        height={Math.round(width * 0.76)}
        viewBox="0 0 400 304"
        aria-hidden={true}
      >
        <path d="M0 0H400V304H0Z" fill={place.sky} />
        <circle cx={288 - props.index * 74} cy={88} r={42} fill="#fff1c7" />
        <path
          d="M0 92L43 119L105 62L128 79L148 70L204 139L249 118L272 130L345 73L400 117V213H0Z"
          fill={place.far}
        />
        <path
          d="M77 88L105 62L128 79L148 70L172 99L145 86L125 97L105 76Z M322 91L345 73L367 91L349 85L343 96Z"
          fill="#fff1d4"
        />
        <path
          d="M0 91L89 130L140 143L207 178L306 141L400 128V215H0Z"
          fill={place.mid}
        />
        <path d="M0 178H400V304H0Z" fill={place.water} />
        <path
          d="M115 191H290L180 194Z M154 205H330L232 208Z M80 224H251L123 227Z M211 237H285L254 239Z"
          fill="#fff0c7"
        />
        <path
          d="M0 134L73 170L154 185L0 198Z M400 111L329 173L261 198L400 193Z M0 213L90 231L140 258L300 233L400 199V304H0Z"
          fill={place.near}
        />
        {[23, 58, 89, 321, 365, 390].map((x, i) => (
          <path
            key={x}
            d={`M${x} ${i % 2 === 0 ? 104 : 154}l-17 47h9l-18 36h15l-19 46h26v32h8v-32h26l-19-46h15l-18-36h9Z`}
            fill={place.near}
          />
        ))}
        <path d="M153 48l9 3 10-6-10 10Z M181 37l6 2 6-4-6 7Z" fill={place.near} />
      </svg>
      <div className="trail-copy">
        <p className="trail-region">{place.region}</p>
        <Typography component="h2" variant="h4">
          {place.name}
        </Typography>
        <div className="trail-stats">
          <div>
            <strong>{place.distance}</strong>
            <span>Distance</span>
          </div>
          <div>
            <strong>{place.time}</strong>
            <span>Duration</span>
          </div>
          <div>
            <strong>{place.gain}</strong>
            <span>Ascent</span>
          </div>
        </div>
      </div>
    </section>
  );
}

function Guide() {
  const [index, select] = useState(0);
  const [saved, update] = useState([false, false, false]);
  const [settings, showSettings] = useState(false);
  const [dark, setDark] = useState(false);
  const [still, setStill] = useState(false);
  const state = useMemo(carouselState, []);
  return (
    <main className={dark ? "mui mui-dark trails" : "mui mui-light trails"}>
      <div className="trail-shell">
        <header className="trail-header">
          <h1>{settings ? "Preferences" : "Field guide"}</h1>
          <Button
            id="preferences"
            variant="text"
            onClick={() => showSettings(!settings)}
          >
            {settings ? "Done" : "Settings"}
          </Button>
        </header>
        {settings ? (
          <section className="trail-settings">
            <div>
              <span>Dark theme</span>
              <Switch
                id="theme"
                label={() => "Dark theme"}
                checked={() => dark}
                onChange={setDark}
              />
            </div>
            <div>
              <span>Reduce motion</span>
              <Switch
                id="motion"
                label={() => "Reduce motion"}
                checked={() => still}
                onChange={setStill}
              />
            </div>
          </section>
        ) : (
          <div>
            <Carousel
              state={state}
              id="trails"
              label={() => "Trails"}
              previousLabel={() => "Previous trail"}
              nextLabel={() => "Next trail"}
              index={() => index}
              count={() => trails.length}
              onChange={select}
              reducedMotion={() => still}
              render={(i) => <Landscape index={i} />}
            />
            <Button
              id="save"
              variant="contained"
              onClick={() =>
                update(
                  saved.map((kept: boolean, i: number) => (i === index ? !kept : kept))
                )
              }
            >
              {saved[index] ? "Remove from saved" : "Save trail"}
            </Button>
          </div>
        )}
      </div>
    </main>
  );
}

const render = createRoot(Guide);
export default (
  <window title="Field guide" w={393} h={745}>
    {render()}
  </window>
);
