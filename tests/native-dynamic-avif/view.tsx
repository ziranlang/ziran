import { asset } from "ziran/assets/assets";

// The path comes from app data; there is no static image import.
const paths = ["assets/probe.avif"];
const picture = asset(paths[0]);
export default (
  <window title="Dynamic AVIF regression" w={192} h={128} bg="#ffffff">
    <div>
      <img src={picture} w={128} h={128} />
    </div>
  </window>
);
