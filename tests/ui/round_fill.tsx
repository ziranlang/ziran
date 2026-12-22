const disc = (x: number, y: number, size: number, fill: string) =>
  "position:absolute;left:" +
  String(x) +
  "px;top:" +
  String(y) +
  "px;width:" +
  String(size) +
  "px;height:" +
  String(size) +
  "px;border-radius:50%;background:" +
  fill;

// Borderless, single-colour boxes with four equal round corners, on a light and
// a dark ground: three circle sizes, a translucent circle, a pill and a card.
export default (
  <window title="Round fills" w={640} h={520}>
    <main style="position:relative;width:640px;height:520px;background:#fafafa;">
      <div style="position:absolute;left:0px;top:260px;width:640px;height:260px;background:#121212;" />
      <div style={disc(10, 10, 64, "#00796b")} />
      <div style={disc(90, 10, 182, "#00796b")} />
      <div style={disc(290, 10, 241, "#00796b")} />
      <div style={disc(10, 270, 64, "#80cbc4")} />
      <div style={disc(90, 270, 182, "#80cbc4")} />
      <div style={disc(290, 270, 241, "#80cbc4")} />
      <div style={disc(550, 10, 80, "rgba(0,121,107,0.5)")} />
      <div style="position:absolute;left:545px;top:110px;width:90px;height:30px;border-radius:99px;background:#00796b;" />
      <div style="position:absolute;left:545px;top:160px;width:90px;height:60px;border-radius:12px;background:#00796b;" />
    </main>
  </window>
);
