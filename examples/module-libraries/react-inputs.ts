import { createRoot } from "../../modules/react/index.c";

// Bind arguments without introducing SDK-specific scenarios in the fixture.
export function bind(component: (props: any) => any, props: any): () => any {
  return () => component(props);
}

// Commit the real SDK hook tree. Removing its children also cleans up effects.
export function mount(component: (props: any) => any, props: any) {
  let active = true;
  const render = createRoot((): any => (active ? component(props) : null));
  return {
    render,
    unmount() {
      active = false;
      render();
    }
  };
}
