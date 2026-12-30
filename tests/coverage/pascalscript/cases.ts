// Explicit oracles. Map only the behavior under test, not incidental syntax.
export const fixtures = [
  [
    "pointers",
    "dereference nil",
    `var p: ^Integer; n: Integer;
begin
  if p = nil then WriteLn('empty');
  p := @n; p^ := 41; Inc(p^); WriteLn(n)
end.`,
    "empty\n42"
  ],
  [
    "classes",
    "class constructor destructor inherited private public published protected property virtual override as is",
    `type Counter = class
private n: Integer;
protected procedure Step;
public constructor Create(start: Integer);
  function Score: Integer; virtual;
  destructor Destroy; virtual;
published property Count: Integer read n write n;
end;
Bonus = class(Counter)
  function Score: Integer; override;
end;
constructor Counter.Create(start: Integer); begin n := start end;
procedure Counter.Step; begin Inc(n) end;
function Counter.Score: Integer; begin Result := n end;
function Bonus.Score: Integer; begin Step; Result := inherited Score + 1 end;
destructor Counter.Destroy; begin WriteLn('released') end;
var a: Counter; b: Bonus;
begin
  a := Bonus.Create(20);
  if a is Bonus then begin b := a as Bonus; b.Count := b.Count * 2 end;
  WriteLn(a.Score); a.Free
end.`,
    "42\nreleased"
  ],
  [
    "unit-life",
    "unit interface implementation initialization finalization",
    `unit Probe;
interface function Answer: Integer;
implementation function Answer: Integer; begin Result := 42 end;
initialization WriteLn(Answer)
finalization WriteLn('closed') end.`,
    "42\nclosed"
  ],
  [
    "linked",
    "uses external export",
    `uses Offset;
function Double(n: Integer): Integer; external 'Provider.Twice';
function Answer: Integer; export; begin Result := Double(Start) end;
begin WriteLn(Answer) end.`,
    "42"
  ],
  [
    "jump",
    "label goto",
    `label Again, Done;
var n: Integer;
begin
  Again: Inc(n); if n < 3 then goto Again;
  goto Done; WriteLn(0);
  Done: WriteLn(n)
end.`,
    "3"
  ],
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
    "record-copy",
    "record",
    `type Sample = record values: array[2..3] of Integer; end;
var a, b: Sample;
begin
  a.values[2] := 13; b := a; b.values[2] := 21;
  WriteLn(a.values[2], '/', b.values[2]);
end.`,
    "13/21"
  ],
  [
    "membership",
    "set in",
    `type Flags = set of Byte;
var base, changed: Flags;
begin
  base := [2..4, 255]; changed := base;
  Exclude(changed, 3); Include(changed, 64);
  if (3 in base) and not (3 in changed) then WriteLn('copy');
  if (64 in changed) and (255 in changed) then WriteLn('high');
end.`,
    "copy\nhigh"
  ],
  [
    "set-algebra",
    "set in",
    `type Bits = set of Byte;
var a, b, c: Bits; i: Integer;
begin
  a := [1..3]; b := [3..5]; c := (a + b) - (a * b);
  for i := 0 to 6 do if i in c then WriteLn(i);
end.`,
    "1\n2\n4\n5"
  ],
  [
    "deferred",
    "forward",
    `function Scale(n: Integer): Integer; forward;
function Total(n: Integer): Integer;
begin Result := Scale(n) + Scale(n + 1); end;
function Scale;
begin Result := n * 3; end;
begin WriteLn(Total(4)); end.`,
    "27"
  ],
  [
    "output-parameter",
    "out",
    `var answer: Integer;
procedure Split(n: Integer; out rest: Integer);
begin rest := n mod 7; end;
begin answer := 99; Split(31, answer); WriteLn(answer); end.`,
    "3"
  ],
  [
    "early-return",
    "exit",
    `function Clamp(n: Integer): Integer;
begin Result := 0; if n < 0 then Exit; Result := n; end;
begin WriteLn(Clamp(-3), '/', Clamp(8)); end.`,
    "0/8"
  ],
  [
    "case-ranges",
    "case twodots else",
    `var i: Integer;
begin
  for i := 1 to 5 do
    case i of
      1, 5: WriteLn('edge');
      2..3: WriteLn(i);
    else WriteLn('other'); end;
end.`,
    "edge\n2\n3\nother\nedge"
  ],
  [
    "resize",
    "array",
    `var data: array of Integer;
begin
  SetLength(data, 2); data[0] := 17; data[1] := 23;
  SetLength(data, 1); SetLength(data, 3);
  WriteLn(Length(data), '/', data[0], '/', data[1], '/', High(data));
end.`,
    "3/17/0/2"
  ],
  ["ordinals", "ord", `begin WriteLn(Ord(3 < 5), '/', Ord(5 < 3)); end.`, "1/0"],
  ["character", "chr", `begin WriteLn(Chr(90)); end.`, "Z"],
  [
    "rounding",
    "real",
    `begin WriteLn(Round(4.5), '/', Round(5.5), '/', Trunc(-3.75)); end.`,
    "4/6/-3"
  ],
  [
    "conversion",
    "integer string",
    `begin WriteLn(IntToStr(StrToInt('37') + StrToIntDef('bad', 5))); end.`,
    "42"
  ],
  [
    "substring",
    "string",
    `var s: String;
begin
  s := Trim('  blue sky  ');
  WriteLn(UpperCase(Copy(s, Pos('sky', s), 5)));
  Delete(s, 1, 4); Insert('clear', s, 1); WriteLn(s);
end.`,
    "SKY\nclear sky"
  ],
  [
    "callback-address",
    "addressof",
    `type Convert = function(n: Integer): Integer;
var f: Convert;
function Double(n: Integer): Integer;
begin Result := n * 2; end;
begin f := @Double; WriteLn(f(21)); end.`,
    "42"
  ],
  [
    "record-scope",
    "with",
    `type Pair = record x, y: Integer; end;
var p: Pair; x: Integer;
begin
  x := 10; p.x := 3; p.y := 4;
  with p do begin x := x + y; y := x * 2; end;
  WriteLn(x, '/', p.x, '/', p.y);
end.`,
    "10/7/14"
  ],
  [
    "handle-error",
    "except",
    `var n: Integer;
begin
  for n := 0 to 1 do
    try WriteLn(8 div n); except WriteLn('caught'); end;
  WriteLn('done');
end.`,
    "caught\n8\ndone"
  ],
  [
    "cleanup",
    "try finally",
    `begin try WriteLn(1); finally WriteLn(2); end; end.`,
    "1\n2"
  ]
];
