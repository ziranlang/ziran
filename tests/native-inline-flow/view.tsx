import { print } from "ziran";
import marker from "./marker.png";
import "./view.css";

function firstLink() {
  print("PASS native first inline link click");
  return true;
}

function wrappedLink() {
  print("PASS native wrapped inline link click");
  return true;
}

export default (
  <window title="Native inline flow regression" w={640} h={480} bg="#111111">
    <main>
      <p id="mixed">
        A <span className="inline-box" /> B <input type="checkbox" checked />{" "}
        <img src={marker} alt="Inline marker" />{" "}
        <a href="#first" onClick={firstLink}>
          LINK
        </a>{" "}
        C
      </p>
      <p id="wrapping">
        Start <span className="wrap-box" /> <img src={marker} alt="Wrap marker" />{" "}
        <a href="#wrapped" onClick={wrappedLink}>
          wrapped inline target spans several words and ends here
        </a>
      </p>
      <p id="line-height">AA BB CC DD EE FF GG HH II JJ KK LL MM NN OO PP QQ RR</p>
    </main>
  </window>
);
