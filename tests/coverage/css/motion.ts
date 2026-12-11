type Case = {
  id: string;
  feature: string;
  args: string[];
  expected: Record<string, number | boolean>;
};
const ease = (
  id: string,
  feature: string,
  text: string,
  value: number,
  progress = 0.5,
  before = 0
): Case => ({
  id,
  feature,
  args: ["ease", text, String(progress), String(before)],
  expected: { valid: true, value }
});
const invalid = (id: string, text: string): Case => ({
  id,
  feature: "types/easing-function",
  args: ["ease", text],
  expected: { valid: false }
});
const spec = (
  id: string,
  feature: string,
  text: string,
  expected: Case["expected"]
): Case => ({
  id,
  feature,
  args: ["spec", text],
  expected
});

export const cases: Case[] = [
  {
    id: "time-seconds",
    feature: "types/time",
    args: ["time", ".25s"],
    expected: { valid: true, value: 250 }
  },
  {
    id: "time-nested-math",
    feature: "properties/animation-duration",
    args: ["time", "calc(1s + max(50ms, 250ms))"],
    expected: { valid: true, value: 1250 }
  },
  {
    id: "time-reject-unitless",
    feature: "types/time",
    args: ["time", "0"],
    expected: { valid: false }
  },
  {
    id: "time-negative-delay",
    feature: "properties/animation-delay",
    args: ["time", "-250MS"],
    expected: { valid: true, value: -250 }
  },
  ease("easing-keyword", "types/easing-function", " LINEAR ", 0.5),
  ease("easing-bezier", "functions/cubic-bezier()", "CUBIC-BEZIER(0, 0, 1, 1) ", 0.5),
  ease(
    "easing-bezier-type",
    "types/cubic-bezier-easing-function",
    "cubic-bezier(.42, 0, .58, 1)",
    0.5
  ),
  ease("easing-step-start", "types/step-easing-function", "step-start", 1, 0),
  ease("easing-step-end", "functions/steps()", "steps(4) ", 0.25, 0.49),
  ease("easing-step-before", "types/step-position", "steps(4, jump-end)", 0.25, 0.5, 1),
  ease("easing-step-none", "types/step-position", "steps(4, JUMP-NONE)", 2 / 3),
  ease("easing-step-both", "types/step-position", "steps(4, jump-both)", 0.6),
  ease("easing-linear-function", "functions/linear()", "linear(0, .25, 1)", 0.25),
  ease(
    "easing-linear-type",
    "types/linear-easing-function",
    "linear(0, .25 25% 75%, 1)",
    0.25
  ),
  ease(
    "easing-linear-position-first",
    "functions/linear()",
    "linear(0% 0, 75% .25, 1)",
    1 / 6
  ),
  ease("easing-linear-spread", "functions/linear()", "linear(0, .2, .8, 1)", 0.5),
  ease(
    "easing-linear-clamped-position",
    "functions/linear()",
    "linear(0, .2 70%, .8 30%, 1)",
    0.8,
    0.7,
    1
  ),
  ease("easing-linear-jump", "functions/linear()", "linear(0 0%, 1 0%, 1)", 1, 0),
  ease(
    "easing-linear-jump-before",
    "functions/linear()",
    "linear(0 0%, 1 0%, 1)",
    0,
    0,
    1
  ),
  ease(
    "easing-linear-extrapolate-before",
    "functions/linear()",
    "linear(0, .25, 1)",
    -0.25,
    -0.5
  ),
  ease(
    "easing-linear-extrapolate-after",
    "functions/linear()",
    "linear(0, .25, 1)",
    1.75,
    1.5
  ),
  ease(
    "easing-linear-final-flat",
    "functions/linear()",
    "linear(0, 1 100% 100%)",
    1,
    2
  ),
  ease("easing-linear-constant", "functions/linear()", "linear(.7)", 0.7, 2),
  invalid("easing-reject-hex", "cubic-bezier(0x0, 0, 1, 1)"),
  invalid("easing-reject-bezier-x", "cubic-bezier(-.1, 0, 1, 1)"),
  invalid("easing-reject-one-jump-none", "steps(1, jump-none)"),
  invalid("easing-reject-fraction-step", "steps(2.5)"),
  invalid("easing-reject-integral-decimal-step", "steps(2.0)"),
  invalid("easing-reject-exponent-step", "steps(2e0)"),
  invalid("easing-reject-step-zero", "steps(0)"),
  invalid("easing-reject-linear-empty", "linear()"),
  invalid("easing-reject-linear-no-output", "linear(0%, 1)"),
  invalid("easing-reject-linear-trailing-comma", "linear(0, 1,)"),
  invalid("easing-reject-linear-extra-percentage", "linear(0, 1 20% 30% 40%)"),
  invalid("easing-reject-linear-extra-number", "linear(0, .5 1)"),
  spec(
    "animation-shorthand",
    "properties/animation",
    "animation:fade 2s linear -250ms 3 alternate both paused",
    {
      animations: 1,
      duration: 2000,
      delay: -250,
      iterations: 3,
      direction: 2,
      fill: 3,
      paused: 1,
      eased: 0.5
    }
  ),
  spec(
    "animation-name-list",
    "properties/animation-name",
    "animation-name:fade, slide",
    { animations: 2 }
  ),
  spec(
    "animation-duration-longhand",
    "properties/animation-duration",
    "animation-name:fade;animation-duration:1.25s",
    { duration: 1250 }
  ),
  spec(
    "animation-delay-longhand",
    "properties/animation-delay",
    "animation-name:fade;animation-delay:-.5s",
    { delay: -500 }
  ),
  spec(
    "animation-easing-longhand",
    "properties/animation-timing-function",
    "animation-name:fade;animation-timing-function:linear(0, .25, 1)",
    { eased: 0.25 }
  ),
  spec(
    "animation-iterations-longhand",
    "properties/animation-iteration-count",
    "animation-name:fade;animation-iteration-count:2.5",
    { iterations: 2.5 }
  ),
  spec(
    "animation-direction-longhand",
    "properties/animation-direction",
    "animation-name:fade;animation-direction:alternate-reverse",
    { direction: 3 }
  ),
  spec(
    "animation-fill-longhand",
    "properties/animation-fill-mode",
    "animation-name:fade;animation-fill-mode:backwards",
    { fill: 1 }
  ),
  spec(
    "animation-play-state-longhand",
    "properties/animation-play-state",
    "animation-name:fade;animation-play-state:paused",
    { paused: 1 }
  ),
  spec("animation-type", "types/single-animation", "animation:fade 1s linear", {
    animations: 1,
    duration: 1000,
    eased: 0.5
  }),
  spec(
    "animation-direction-type",
    "types/single-animation-direction",
    "animation:fade 1s reverse",
    { direction: 1 }
  ),
  spec(
    "animation-fill-type",
    "types/single-animation-fill-mode",
    "animation:fade 1s forwards",
    { fill: 2 }
  ),
  spec(
    "animation-iterations-type",
    "types/single-animation-iteration-count",
    "animation:fade 1s 4",
    { iterations: 4 }
  ),
  spec(
    "animation-play-state-type",
    "types/single-animation-play-state",
    "animation:fade 1s paused",
    { paused: 1 }
  ),
  spec(
    "transition-shorthand",
    "properties/transition",
    "transition:width 2s linear -250ms",
    {
      transition: true,
      transition_duration: 2000,
      transition_delay: -250,
      transition_eased: 0.5
    }
  ),
  spec(
    "transition-property-longhand",
    "properties/transition-property",
    "transition-property:height;transition-duration:1s",
    { transition: false }
  ),
  spec(
    "transition-duration-longhand",
    "properties/transition-duration",
    "transition-property:width;transition-duration:250ms",
    { transition: true, transition_duration: 250 }
  ),
  spec(
    "transition-delay-longhand",
    "properties/transition-delay",
    "transition:width 1s;transition-delay:-250ms",
    { transition_delay: -250 }
  ),
  spec(
    "transition-easing-longhand",
    "properties/transition-timing-function",
    "transition:width 1s;transition-timing-function:linear(0, .25, 1)",
    { transition_eased: 0.25 }
  ),
  spec("transition-type", "types/single-transition", "transition:width 100ms linear", {
    transition_duration: 100,
    transition_eased: 0.5
  }),
  spec(
    "transition-property-type",
    "types/single-transition-property",
    "transition:all 1s",
    { transition: true }
  ),
  spec("animation-name-type", "types/keyframes-name", "animation-name:fade_in", {
    animations: 1
  }),
  spec(
    "animation-negative-duration-rejected",
    "properties/animation-duration",
    "animation:fade 1s;animation-duration:-1s",
    { duration: 1000 }
  ),
  spec(
    "transition-negative-duration-rejected",
    "properties/transition-duration",
    "transition:width 1s;transition-duration:-1s",
    { transition_duration: 1000 }
  )
];
