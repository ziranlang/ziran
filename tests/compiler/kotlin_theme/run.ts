import { print } from "ziran";
import {
  createComposition,
  composeView,
  disposeComposition
} from "ziran/ui/composition";
import { inspectDefaults, inspect } from "./Theme.kt";

function check(ok: boolean, message: string) {
  if (!ok) {
    throw new Error(message);
  }
}

function style(s: any, size: number, height: number, weight: number, spacing: number) {
  check(
    s.fontSize === size &&
      s.lineHeight === height &&
      s.fontWeight === weight &&
      s.letterSpacing === Math.fround(spacing),
    "TextStyle"
  );
}

export function main() {
  let calls = 0;
  let reads = 0;
  const defaults = createComposition(
    (scope: any) =>
      inspectDefaults(
        scope,
        () => {
          calls++;
          return true;
        },
        (
          d: any,
          t: any,
          r: any,
          base: any,
          white: any,
          black: any,
          transparent: any
        ) => {
          reads++;
          check(
            white === 0xffffffff && black === 0xff000000 && transparent === 0,
            "Color constants"
          );
          check(
            d.primary === 0xffd0bcff &&
              d.surfaceTint === d.primary &&
              d.background === 0xff141218 &&
              d.error === 0xfff2b8b5 &&
              d.surfaceContainerLowest === 0xff0f0d13 &&
              d.surfaceDim === 0xff141218,
            "dark defaults"
          );
          check(
            t.primary === 0xffabcdef && t.surfaceTint === t.primary && calls === 1,
            "derived tint"
          );

          check(
            r.extraSmall === 4 &&
              r.small === 8 &&
              r.medium === 12 &&
              r.large === 16 &&
              r.extraLarge === 28,
            "shape defaults"
          );
          style(base.displayLarge, 57, 64, 400, -0.2);
          style(base.displayMedium, 45, 52, 400, 0);
          style(base.displaySmall, 36, 44, 400, 0);
          style(base.headlineLarge, 32, 40, 400, 0);
          style(base.headlineMedium, 28, 36, 400, 0);
          style(base.headlineSmall, 24, 32, 400, 0);
          style(base.titleLarge, 22, 28, 400, 0);
          style(base.titleMedium, 16, 24, 500, 0.2);
          style(base.titleSmall, 14, 20, 500, 0.1);
          style(base.bodyLarge, 16, 24, 400, 0.5);
          style(base.bodyMedium, 14, 20, 400, 0.2);
          style(base.bodySmall, 12, 16, 400, 0.4);
          style(base.labelLarge, 14, 20, 500, 0.1);
          style(base.labelMedium, 12, 16, 500, 0.5);
          style(base.labelSmall, 11, 16, 500, 0.5);
        }
      ),
    () => {}
  );
  composeView(defaults)();
  disposeComposition(defaults);
  check(reads === 1, "default theme content");
  let visits = 0;
  const root = createComposition(
    (scope: any) =>
      inspect(scope, (c: any, ty: any, s: any) => {
        visits++;
        check(
          c.primary === 0xffc5baff &&
            c.surfaceTint === 0xff8de5d3 &&
            c.onPrimary === 0xff211846 &&
            c.primaryContainer === 0xff403768 &&
            c.onPrimaryContainer === 0xfff6f4ff &&
            c.secondary === 0xff8de5d3 &&
            c.onSecondary === 0xff0a1023 &&
            c.secondaryContainer === 0xff393558 &&
            c.onSecondaryContainer === 0xfff6f4ff &&
            c.tertiary === 0xffffcd9e &&
            c.onTertiary === 0xff0a1023 &&
            c.background === 0xff0a1023 &&
            c.onBackground === 0xfff6f4ff &&
            c.surface === 0xff171f39 &&
            c.onSurface === 0xfff6f4ff &&
            c.onSurfaceVariant === 0xffb6bed8 &&
            c.surfaceVariant === 0xff303957 &&
            c.outline === 0xff818bab &&
            c.surfaceContainerLow === 0xff11192e &&
            c.surfaceContainer === 0xff171f39 &&
            c.surfaceContainerLowest === 0xff0a1023 &&
            c.surfaceContainerHigh === 0xff202946 &&
            c.surfaceContainerHighest === 0xff303957 &&
            c.outlineVariant === 0xff394462 &&
            c.error === 0xfff2b8b5,
          "scheme overrides"
        );
        check(
          s.extraSmall === 4 &&
            s.small === 14 &&
            s.medium === 18 &&
            s.large === 24 &&
            s.extraLarge === 28,
          "shape overrides"
        );
        style(ty.titleLarge, 22, 28, 600, -0.5);
        style(ty.titleMedium, 18, 24, 600, 0.2);
        style(ty.bodyLarge, 15, 22, 400, 0);
        style(ty.labelLarge, 14, 20, 600, 0);
        style(ty.displayLarge, 57, 64, 400, -0.2);
        style(ty.bodyMedium, 14, 20, 400, 0.2);
      }),
    () => {}
  );
  composeView(root)();
  disposeComposition(root);
  check(visits === 1, "theme content");
  print("Kotlin theme passed");
}
