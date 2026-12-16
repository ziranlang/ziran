import "./layout.css";

export default (
  <window title="Native layout" w={360} h={680} bg="#ffffff">
    <main>
      <div className="flex">
        <div className="first" />
        <div className="middle" />
        <div className="last" />
      </div>
      <div className="grid">
        <div className="fixed" />
        <div className="one" />
        <div className="two" />
        <div className="span" />
      </div>
      <div className="responsive" />
      <div className="mixed-text">
        {"A  \n"}
        <span style="color:#a11848">B</span>
        <div style="color:#194ba1">C</div>
        {"\n  D "}
        <span style="color:#177542">E</span>
      </div>
      <div className="translate" />
      <div className="rotate" />
      <div className="scale" />
      <div className="spin" />
      <div className="zoom" />
      <div className="clip">
        <div />
      </div>
      <div className="rounded">
        <div />
      </div>
      <div className="circle" />
      <div className="front" />
      <div className="back" />
      <div className="vector">
        <svg width={160} height={80} viewBox="0 0 80 40">
          <path d="M4 5h16v30H4Z" fill="#1177cc" />
          <circle cx={40} cy={20} r={12} fill="#8822cc" />
          <path d="M60 8L76 20L60 32Z" fill="#227744" />
        </svg>
      </div>
      <div className="wrap-row">
        <div className="lead" />
        <div className="tail" />
      </div>
      <div className="type center">HHHH</div>
      <div className="type spacing">HHHH</div>
      <div className="type wrap">HHHH HHHH</div>
      <div className="type pre">
        <span>{"HH  "}</span>
        <span style="color:#002244">HHHH</span>
        {"\r\nH"}
      </div>
      <div className="type turn">HHHH</div>
      <div className="grow" />
      <div className="paused" />
    </main>
  </window>
);
