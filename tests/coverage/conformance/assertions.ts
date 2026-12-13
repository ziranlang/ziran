// Every reference engine counts completed Test262 assertions the same way.

// Run after sta.js and assert.js so the upstream comparison stays in charge.
export const counter = `let __checks = 0; const __compare = assert.sameValue;
  assert.sameValue = function(...args) { __compare(...args); __checks++; };`;

// The strict function body matches the wrapper each Ziran backend compiles.
export function counted(source: string) {
  return `'use strict'; (function(){\n${source}\n})(); __checks;`;
}
