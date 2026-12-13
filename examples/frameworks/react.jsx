import { createRoot, useState } from "../../modules/react";

function Poll() {
  const [tea, setTea] = useState(0);
  const [coffee, setCoffee] = useState(0);
  const total = tea + coffee;
  const percent = total ? Math.round((100 * tea) / total) : 50;
  return (
    <section style="padding:32px 18px;text-align:center;background:#fff;color:#142f29;font:18px system-ui">
      <h2>Tea or coffee?</h2>
      <div style="display:flex;height:14px;border-radius:7px;overflow:hidden;background:#c66a37;margin:24px auto;max-width:360px">
        <div style={"background:#148268;width:" + percent + "%"} />
      </div>
      <button
        style="padding:12px;margin:4px;background:#106b55;color:white;border:0;border-radius:9px;font:inherit"
        onClick={() => setTea(tea + 1)}
      >
        Tea · {tea}
      </button>
      <button
        style="padding:12px;margin:4px;background:#974219;color:white;border:0;border-radius:9px;font:inherit"
        onClick={() => setCoffee(coffee + 1)}
      >
        Coffee · {coffee}
      </button>
    </section>
  );
}

const render = createRoot(Poll);
export default (
  <window title="Morning poll" w={520} h={260}>
    {render()}
  </window>
);
