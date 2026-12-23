/* The scroll views of glide/lab.tsx, for the places in glide/stock.txt. */
const columns = {
  plain: {},
  fast: { glideFriction: 0.1 },
  pages: { scrollPaging: true },
  snaps: { scrollPaging: true, snapInterval: 130 },
  center: { scrollPaging: true, snapInterval: 130, snapAlign: "center" },
  one: { scrollPaging: true, snapInterval: 130, snapOne: true }
};

export default () => (
  <window title="Stock" w={400} h={500}>
    <div style="display:flex">
      {Object.entries(columns).map(([name, rules]) => (
        <div
          id={name}
          scrollRules={rules}
          style="width:60px;height:390px;overflow-y:auto"
        >
          <div style="height:24000px">{name}</div>
        </div>
      ))}
    </div>
    <div id="across" style="width:390px;height:80px;overflow-x:auto">
      <div style="width:24000px;height:20px">across</div>
    </div>
  </window>
);
