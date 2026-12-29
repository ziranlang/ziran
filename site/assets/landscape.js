// Draw a contour print with a fixed horizon and adjustable relief.
(() => {
  const terrain = document.querySelector("#terrain");
  const ridges = document.querySelector("#ridges");
  const colors = ["#e97947", "#b95239", "#277c70", "#105958", "#07383e", "#072f31"];
  function draw() {
    const relief = Number(terrain.value) / 100;
    const paths = [];
    colors.forEach((fill, i) => {
      let d = "";
      for (let x = 0; x <= 640; x += 4) {
        const t = x / 640;
        const wave =
          Math.sin(6 * t + i * 3.5) +
          0.32 * Math.cos(14 * t + i) +
          0.16 * Math.sin(22 * t + i * 4);
        const y = 236 + 46 * i + (26 + 56 * relief) * wave - Math.abs(t - 0.5) * 78;
        d += `${x ? "L" : "M"}${x} ${y.toFixed(1)}`;
      }
      paths.push(`<path fill="${fill}" d="${d}V500H0Z"/>`);
      for (let j = 1; j < 13; j++) {
        paths.push(`<use href="#ridge-${i}" y="${j * 5}"/>`);
      }
      paths.push(
        `<defs><path id="ridge-${i}" d="${d}" fill="none" stroke="#fffac5" stroke-opacity=".38"/></defs>`
      );
    });
    ridges.innerHTML = paths.join("");
  }
  draw();
  terrain.oninput = draw;
  const play = document.querySelector("#play");
  const demo = document.querySelector(".demo");
  const stage = demo.querySelector("div");
  function start() {
    mount(stage, (doc) => {
      doc.querySelector("canvas").style.cssText +=
        ";display:block;margin:auto;max-width:100%;height:auto";
    });
  }
  document.querySelector("#restart").onclick = start;
  play.onclick = () => {
    demo.hidden = !demo.hidden;
    play.textContent = demo.hidden ? "Run LÖVE ▶" : "Stop LÖVE ×";
    if (demo.hidden) {
      stage.querySelector("iframe")?.remove();
    } else {
      start();
    }
  };
})();
