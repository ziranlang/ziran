import { Icon } from "../../modules/icons/icon";
import { icons } from "../../modules/icons/catalog";

export function Screen() {
  return (
    <main padding={16}>
      <h1>Icons</h1>
      {icons.map((item) => (
        <div id={`icon-${item.id}`} display="flex" flex-direction="row" gap={12}>
          <Icon id={() => item.id} size={32} />
          <p>
            {item.id}: {item.name}
          </p>
        </div>
      ))}
    </main>
  );
}

export default (
  <window title="Ziran icons" w={640} h={720}>
    <Screen />
  </window>
);
