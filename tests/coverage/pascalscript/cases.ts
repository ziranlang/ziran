// Explicit oracles. Map only the behavior under test, not incidental syntax.
export const fixtures = [
  [
    "block",
    "begin end period openround closeround semicolon",
    `begin WriteLn(7); end.`,
    "7"
  ],
  [
    "names",
    "identifier var colon assignment",
    `var Count: Integer;
begin count := 42; WriteLn(COUNT); end.`,
    "42"
  ],
  [
    "spacing",
    "comment whitespace",
    `begin {ignore WriteLn(0)}
    WriteLn( (* skip *) 19 ); // trailing comment
end.`,
    "19"
  ],
  ["quotes", "string", `begin WriteLn('can''t' + ' stop'); end.`, "can't stop"],
  ["hex", "hexint", `begin WriteLn($2A); end.`, "42"],
  ["code", "char", `begin WriteLn(#65); end.`, "A"],
  [
    "numbers",
    "integer plus minus multiply",
    `begin WriteLn(11 - 2 * 4 + 9); end.`,
    "12"
  ],
  ["fraction", "real divide", `begin WriteLn(7.5 / 3); end.`, "2.5"],
  ["quotient", "div mod", `begin WriteLn((23 div 5) * 10 + (23 mod 5)); end.`, "43"],
  ["bits", "shl shr xor", `begin WriteLn(((3 shl 4) shr 1) xor 5); end.`, "29"],
  [
    "branch",
    "if then else equal",
    `begin if 1 = 2 then WriteLn(0) else WriteLn(8); end.`,
    "8"
  ],
  [
    "logic",
    "and or not notequal less greater",
    `begin
  if (2 <> 3) and not ((4 < 3) or (1 > 2)) then WriteLn(6);
end.`,
    "6"
  ],
  [
    "bounds",
    "lessequal greaterequal",
    `begin if (2 <= 2) and (3 >= 3) then WriteLn(9); end.`,
    "9"
  ],
  [
    "constant",
    "const program",
    `program Demo; const Answer = 42; begin WriteLn(Answer); end.`,
    "42"
  ],
  [
    "count",
    "for to do comma",
    `var i, total: Integer;
begin total := 0; for i := 1 to 4 do total := total + i; WriteLn(total); end.`,
    "10"
  ],
  [
    "reverse",
    "downto",
    `var i: Integer; begin for i := 3 downto 1 do WriteLn(i); end.`,
    "3\n2\n1"
  ],
  [
    "pretest",
    "while",
    `var n: Integer;
begin n := 1; while n < 10 do n := n * 2; WriteLn(n); end.`,
    "16"
  ],
  [
    "posttest",
    "repeat until",
    `var n: Integer;
begin n := 0; repeat n := n + 3; until n >= 5; WriteLn(n); end.`,
    "6"
  ],
  [
    "select",
    "case of",
    `begin case 2 of 1: WriteLn(1); 2: WriteLn(22); end; end.`,
    "22"
  ],
  [
    "function",
    "function",
    `function Square(x: Integer): Integer;
begin Result := x * x; end;
begin WriteLn(Square(6)); end.`,
    "36"
  ],
  [
    "reference",
    "procedure",
    `var n: Integer;
procedure Bump(var x: Integer); begin x := x + 1; end;
begin n := 9; Bump(n); WriteLn(n); end.`,
    "10"
  ],
  [
    "fields",
    "type record",
    `type Pair = record x, y: Integer; end;
var p: Pair; begin p.x := 4; p.y := 9; WriteLn(p.y - p.x); end.`,
    "5"
  ],
  [
    "index",
    "array openblock closeblock twodots",
    `var a: array[1..2] of Integer;
begin a[1] := 3; a[2] := 7; WriteLn(a[1] + a[2]); end.`,
    "10"
  ],
  [
    "cleanup",
    "try finally",
    `begin try WriteLn(1); finally WriteLn(2); end; end.`,
    "1\n2"
  ]
];
