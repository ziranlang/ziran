import { icon } from "./catalog";

/** ID zero is IconNone in the persisted Kryon catalog. Unknown nonzero IDs
 * fail resource validation instead of displaying a different icon. */
export function Icon(props: {
  id: () => number;
  size?: number;
  label?: () => string;
  color?: () => string;
}) {
  return (
    <img
      when={props.id() !== 0}
      src={icon(props.id())!.image}
      srcX={icon(props.id())!.x}
      srcY={icon(props.id())!.y}
      srcWidth={icon(props.id())!.width}
      srcHeight={icon(props.id())!.height}
      width={props.size ?? 24}
      height={props.size ?? 24}
      imageColor={props.color ? props.color() : undefined}
      alt={props.label ? props.label() : icon(props.id())!.name}
    />
  );
}
