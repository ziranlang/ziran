import { useState } from "ziran";

export interface SemanticProps {
  on?: boolean;
}

export function Semantic({ on = false }: SemanticProps) {
  const [active, setActive] = useState(on);
  const toggle = () => {
    setActive(!active);
  };

  return (
    <div padding={16}>
      <p id="status" aria-live="polite">
        toggle is {active}
      </p>
      <a
        href="#panel"
        id="toggle"
        role="button"
        aria-disabled={active}
        aria-labelledby="status"
        onClick={toggle}
      >
        activate
      </a>
      <p>
        mixed text, <strong>strong text</strong>, and a link keep source order
      </p>
      <label for="name">Full name</label>
      <input
        id="name"
        placeholder="Ada Lovelace"
        aria-required={!active}
        aria-controls="status"
        aria-expanded={active}
      />
    </div>
  );
}

export default (
  <window title="accessibility" w={320} h={220} bg="#101010">
    <Semantic on={false} />
  </window>
);
