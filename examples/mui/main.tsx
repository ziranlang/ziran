import { signal } from "ziran";
import "../../modules/mui";
import "./showcase.css";

const dark = signal(false);
const compact = signal(false);
const name = signal("");

export default <window title="Material UI" w={960} h={800} bg="#fafafa">
  <main id="mui-showcase" className={`mui showcase ${dark.value ? "mui-dark" : "mui-light"} ${compact.value ? "mui-compact" : ""}`}>
    <header className="mui-toolbar">
      <h1 className="mui-h5">Material UI</h1>
      <div className="mui-grow"/>
      <button id="theme-toggle" className="mui-outlined" onClick={()=>{dark.value=!dark.value;}}>{dark.value ? "Light" : "Dark"}</button>
      <button id="density-toggle" className="mui-text" onClick={()=>{compact.value=!compact.value;}}>Density</button>
    </header>
    <section className="mui-stack demo-section">
      <h2 className="mui-h6">Actions</h2>
      <div className="mui-responsive">
        <button id="mui-primary" className="mui-filled">Primary</button>
        <button className="mui-filled mui-secondary">Secondary</button>
        <button className="mui-outlined">Outlined</button>
        <button className="mui-text">Text</button>
        <button className="mui-tonal">Tonal</button>
        <button id="mui-disabled" className="mui-filled" disabled>Disabled</button>
      </div>
      <div className="mui-responsive">
        <button className="mui-filled mui-success">Success</button>
        <button className="mui-filled mui-info">Info</button>
        <button className="mui-filled mui-warning">Warning</button>
        <button className="mui-filled mui-error">Error</button>
      </div>
    </section>
    <section className="mui-responsive demo-section">
      <div className="mui-card mui-grow">
        <h2 className="mui-h6">Text fields</h2>
        <label for="mui-name">Name</label>
        <input id="mui-name" value={name.value} onInput={(value:string)=>{name.value=value;}} placeholder="Your name"/>
        <p className="mui-helper">Controlled input with keyboard focus</p>
        <label for="mui-invalid">Error state</label>
        <input id="mui-invalid" className="mui-field-error" value="Invalid value"/>
        <p className="mui-helper mui-helper-error">Check this value</p>
        <label for="mui-disabled-input">Disabled</label>
        <input id="mui-disabled-input" value="Unavailable" disabled/>
      </div>
      <div id="mui-elevated" className="mui-card mui-elevation-8 mui-grow">
        <h2 className="mui-h6">Surfaces</h2>
        <p className="mui-body1">Rounded cards, layered shadows and semantic color.</p>
        <div className="mui-divider"/>
        <p className="mui-chip mui-success">Saved</p>
        <p className="mui-alert mui-info">Information follows the current palette.</p>
        <p className="mui-alert mui-warning">Warning with readable contrast.</p>
        <p className="mui-alert mui-error">Error with readable contrast.</p>
      </div>
    </section>
    <section className="mui-card demo-section">
      <h2 className="mui-h6">Typography</h2>
      <p id="mui-type" className="mui-h4">A clear type hierarchy</p>
      <p className="mui-subtitle1">Subtitle · 16px</p>
      <p className="mui-body1">Body · 16px with 1.5 line height</p>
      <p className="mui-body2 mui-text-secondary">Secondary body · 14px</p>
      <p className="mui-caption">Caption · 12px</p>
    </section>
    <section className="mui mui-dark mui-card demo-section">
      <h2 className="mui-h6">An independent theme scope</h2>
      <p className="mui-body2">Nested dark theme with its own colors and controls.</p>
      <button id="mui-nested" className="mui-filled">Dark action</button>
    </section>
  </main>
</window>;
