import { monitorBounds, print, signal } from "ziran";

const text = signal("Typed");
const clicks = signal(0);
const click = (name: string) => (event: { clientX: number; clientY: number }) =>
  print(`click ${++clicks.value} ${name} ${event.clientX} ${event.clientY}`);

const typed = (value: string) => {
  text.value = value;
  print(`typed ${value}`);
};

print(`screen ${JSON.stringify(monitorBounds())}`);

/* Boxes at odd places, so that their edges fall between display pixels at 125 and 150 %. */
export default () => (
  <window title="Display scale" w={401} h={301}>
    <main style="position:relative;width:401px;height:301px;overflow:hidden;background:#f0f0f0;font:15px sans-serif;color:#000">
      <div
        id="a"
        onClick={click("a")}
        style="position:absolute;left:11px;top:13px;width:33px;height:27px;background:#c01c28"
      />
      <div
        id="b"
        onClick={click("b")}
        style="position:absolute;left:45px;top:13px;width:33px;height:27px;background:#26a269"
      />
      <div
        id="c"
        onClick={click("c")}
        style="position:absolute;left:79px;top:13px;width:33px;height:27px;background:#1a5fb4"
      />
      <div style="position:absolute;left:11px;top:47px;width:101px;height:1px;background:#000" />
      <div style="position:absolute;left:11px;top:51px;width:101px;height:3px;background:#000" />
      <div style="position:absolute;left:123px;top:13px;width:1px;height:41px;background:#000" />
      <div style="position:absolute;left:131px;top:13px;width:83px;height:41px;box-sizing:border-box;border:1px solid #000;background:#fff" />
      <div style="position:absolute;left:223px;top:13px;width:83px;height:41px;box-sizing:border-box;border:2px solid #1a5fb4;border-radius:9px;background:#fff" />
      <div style="position:absolute;left:317px;top:13px;width:73px;height:41px;overflow:hidden;background:#fff">
        <div style="position:absolute;left:21px;top:11px;width:99px;height:99px;background:#e5a50a" />
      </div>
      <div style="position:absolute;left:11px;top:67px;width:379px;height:23px;line-height:23px">
        A line of text, as sharp as the display
      </div>
      <div style="position:absolute;left:11px;top:97px;width:181px;height:43px;line-height:21px">
        Text that wraps in the same place at every scale
      </div>
      <svg
        style="position:absolute;left:203px;top:97px"
        width="41"
        height="41"
        viewBox="0 0 41 41"
      >
        <rect x="0" y="0" width="41" height="41" fill="#813d9c" />
      </svg>
      <input
        id="field"
        onInput={typed}
        value={text.value}
        style="position:absolute;left:11px;top:151px;width:181px;height:33px;box-sizing:border-box;border:1px solid #000;border-radius:0;background:#fff;padding:0 7px;font:15px sans-serif"
      />
      <div style="position:absolute;left:11px;top:197px;width:379px;height:61px;background:linear-gradient(90deg,#000,#fff)" />
    </main>
  </window>
);
