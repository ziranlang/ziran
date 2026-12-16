// Unguarded self aliases are invalid even when reached by a public function.
type Hidden = string | Hidden;

export function invalid(value: Hidden): Hidden {
  return value;
}
