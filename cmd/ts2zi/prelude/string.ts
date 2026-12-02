import { TextDetach, Vec } from "std/vec";
import { NotANumber } from "std/math";
import { Upper, Lower } from "std/unicode";
import { InfinityValue } from "ts_prelude_number";

function DecodeWidth(text: string, at: number): number {
    const b: number = text.charCodeAt(at);
    if (b >= 240) { return 4.0 }
    if (b >= 224) { return 3.0 }
    if (b >= 192) { return 2.0 }
    return 1.0
}

function DecodePoint(text: string, at: number): number {
    const b: number = text.charCodeAt(at);
    if (b < 128) { return b }
    if (b < 192) { return 65533.0 }
    if (b < 224) {
        if (at + 1.0 >= text.length) { return 65533.0 }
        return (b - 192.0) * 64.0 + (text.charCodeAt(at + 1.0) - 128.0)
    }
    if (b < 240) {
        if (at + 2.0 >= text.length) { return 65533.0 }
        return (b - 224.0) * 4096.0 + (text.charCodeAt(at + 1.0) - 128.0) * 64.0 + (text.charCodeAt(at + 2.0) - 128.0)
    }
    if (at + 3.0 >= text.length) { return 65533.0 }
    return (b - 240.0) * 262144.0 + (text.charCodeAt(at + 1.0) - 128.0) * 4096.0 + (text.charCodeAt(at + 2.0) - 128.0) * 64.0 + (text.charCodeAt(at + 3.0) - 128.0)
}

function ToInteger(value: number): number {
    if (value !== value) { return 0.0 }
    if (value === InfinityValue()) { return 9007199254740991.0 }
    if (value === -InfinityValue()) { return -9007199254740991.0 }
    if (value >= 9007199254740992.0) { return 9007199254740991.0 }
    if (value <= -9007199254740992.0) { return -9007199254740991.0 }
    if (value > 0.0) {
        if (value < 1.0) { return 0.0 }
    } else {
        if (value > -1.0) { return -0.0 }
    }
    return Number(s64(value))
}

function Div(value: number, scale: number): number {
    return Number(s64(value / scale))
}

function Rem(value: number, scale: number): number {
    return value - Div(value, scale) * scale
}

function PushUnit(out: Vec<u8>, unit: number): Vec<u8> {
    if (unit < 128.0) { VecPush(out, u8(unit)); return out }
    if (unit < 2048.0) {
        VecPush(out, u8(192.0 + Div(unit, 64.0)));
        VecPush(out, u8(128.0 + Rem(unit, 64.0)));
        return out
    }
    VecPush(out, u8(224.0 + Div(unit, 4096.0)));
    VecPush(out, u8(128.0 + Div(Rem(unit, 4096.0), 64.0)));
    VecPush(out, u8(128.0 + Rem(unit, 64.0)));
    return out
}

function PushPoint(out: Vec<u8>, point: number): Vec<u8> {
    if (point < 128.0) { VecPush(out, u8(point)); return out }
    if (point < 2048.0) {
        VecPush(out, u8(192.0 + Div(point, 64.0)));
        VecPush(out, u8(128.0 + Rem(point, 64.0)));
        return out
    }
    if (point < 65536.0) {
        VecPush(out, u8(224.0 + Div(point, 4096.0)));
        VecPush(out, u8(128.0 + Div(Rem(point, 4096.0), 64.0)));
        VecPush(out, u8(128.0 + Rem(point, 64.0)));
        return out
    }
    VecPush(out, u8(240.0 + Div(point, 262144.0)));
    VecPush(out, u8(128.0 + Div(Rem(point, 262144.0), 4096.0)));
    VecPush(out, u8(128.0 + Div(Rem(point, 4096.0), 64.0)));
    VecPush(out, u8(128.0 + Rem(point, 64.0)));
    return out
}

function AppendRange(out: Vec<u8>, text: string, from: number, to: number): Vec<u8> {
    let i: number = from;
    while (i < to) { VecPush(out, u8(text.charCodeAt(i))); i += 1.0 }
    return out
}

function RangeText(text: string, from: number, to: number): string {
    let out = nativeInit<Vec<u8>>({});
    out = AppendRange(out, text, from, to);
    return BuilderFinish(out)
}

function UnitString(unit: number): string {
    let out = nativeInit<Vec<u8>>({});
    out = PushUnit(out, unit);
    return BuilderFinish(out)
}

function UnitAt(text: string, at: number): number {
    let u: number = 0.0;
    let i: number = 0.0;
    while (i < text.length) {
        const point: number = DecodePoint(text, i);
        if (point > 65535.0) {
            const rest: number = point - 65536.0;
            if (u === at) { return 55296.0 + Div(rest, 1024.0) }
            if (u + 1.0 === at) { return 56320.0 + Rem(rest, 1024.0) }
            u += 2.0
        } else {
            if (u === at) { return point }
            u += 1.0
        }
        i += DecodeWidth(text, i)
    }
    return NotANumber()
}

function UnitCount(text: string): number { return StringLength(text) }

function UnitByteStart(text: string, units: number): number {
    let u: number = 0.0;
    let i: number = 0.0;
    while (i < text.length) {
        if (u >= units) { return i }
        const point: number = DecodePoint(text, i);
        if (point > 65535.0) {
            if (u + 1.0 === units) { return -1.0 }
            u += 2.0
        } else {
            u += 1.0
        }
        i += DecodeWidth(text, i)
    }
    if (units < 0.0) { return -1.0 }
    return i
}

function AppendUnits(out: Vec<u8>, text: string, from: number, to: number): Vec<u8> {
    let u: number = from;
    while (u < to) {
        const unit: number = UnitAt(text, u);
        u += 1.0
        if (unit >= 55296.0 && unit < 56320.0 && u < to) {
            const tail: number = UnitAt(text, u);
            if (tail >= 56320.0 && tail < 57344.0) {
                out = PushPoint(out, 65536.0 + (unit - 55296.0) * 1024.0 + (tail - 56320.0));
                u += 1.0;
                continue
            }
        }
        out = PushUnit(out, unit)
    }
    return out
}

function UnitsText(text: string, from: number, to: number): string {
    let out = nativeInit<Vec<u8>>({});
    out = AppendUnits(out, text, from, to);
    return BuilderFinish(out)
}

function UnitMatches(text: string, search: string, at: number): boolean {
    let k: number = 0.0;
    while (k < UnitCount(search)) {
        if (UnitAt(text, at + k) !== UnitAt(search, k)) { return false }
        k += 1.0
    }
    return true
}

export function StringLength(text: string): number {
    let total = 0.0;
    let i = 0.0;
    while (i < text.length) {
        const b: number = text.charCodeAt(i);
        if (b < 128) { total += 1.0; i += 1.0; continue }
        if (b >= 240) { total += 2.0; i += 4.0; continue }
        if (b >= 224) { total += 1.0; i += 3.0; continue }
        total += 1.0; i += 2.0
    }
    return total
}

export function StringCharAt(text: string, index: number): string {
    const unit: number = UnitAt(text, ToInteger(index));
    if (unit !== unit) { return "" }
    return UnitString(unit)
}

export function StringCharCodeAt(text: string, index: number): number {
    return UnitAt(text, ToInteger(index))
}

function CodePointAt(text: string, at: number): number {
    const unit: number = UnitAt(text, at);
    if (unit !== unit) { return NotANumber() }
    if (unit >= 55296.0 && unit < 56320.0) {
        const next: number = UnitAt(text, at + 1.0);
        if (next >= 56320.0 && next < 57344.0) {
            return 65536.0 + (unit - 55296.0) * 1024.0 + (next - 56320.0)
        }
    }
    return unit
}

export function StringCodePointAt(text: string, index: number): number {
    return CodePointAt(text, ToInteger(index))
}

export function StringCodePointBounds(text: string, index: number): boolean {
    const point: number = CodePointAt(text, ToInteger(index));
    return point === point
}

export function StringAtBounds(text: string, index: number): boolean {
    let at: number = ToInteger(index);
    if (at < 0.0) { at += UnitCount(text) }
    return at >= 0.0 && at < UnitCount(text)
}

export function StringUnit(text: string, index: number): string {
    let at: number = ToInteger(index);
    if (at < 0.0) { at += UnitCount(text) }
    const unit: number = UnitAt(text, at);
    if (unit !== unit) { return "" }
    return UnitString(unit)
}

export function StringConcat2(left: string, right: string): string {
    let out = nativeInit<Vec<u8>>({});
    out = AppendRange(out, left, 0.0, left.length);
    out = AppendRange(out, right, 0.0, right.length);
    return BuilderFinish(out)
}

export function StringIndexOf(text: string, search: string, position: number): number {
    const len: number = UnitCount(text);
    const want: number = UnitCount(search);
    let start: number = ToInteger(position);
    if (start < 0.0) { start = 0.0 }
    if (start > len) { start = len }
    if (want === 0.0) { return start }
    let u: number = start;
    while (u + want <= len) {
        if (UnitMatches(text, search, u)) { return u }
        u += 1.0
    }
    return -1.0
}

export function StringIncludes(text: string, search: string, position: number): boolean {
    return StringIndexOf(text, search, position) >= 0.0
}

export function StringStartsWith(text: string, search: string, position: number): boolean {
    const len: number = UnitCount(text);
    let start: number = ToInteger(position);
    if (start < 0.0) { start = 0.0 }
    if (start > len) { start = len }
    if (start + UnitCount(search) > len) { return false }
    return UnitMatches(text, search, start)
}

export function StringEndsWith(text: string, search: string, end: number, hasEnd: boolean): boolean {
    const len: number = UnitCount(text);
    const want: number = UnitCount(search);
    let stop: number = len;
    if (hasEnd) {
        stop = ToInteger(end);
        if (stop < 0.0) { stop = 0.0 }
        if (stop > len) { stop = len }
    }
    if (stop < want) { return false }
    return UnitMatches(text, search, stop - want)
}

export function StringLastIndexOf(text: string, search: string, position: number, hasPosition: boolean): number {
    const len: number = UnitCount(text);
    const want: number = UnitCount(search);
    let start: number = len;
    if (hasPosition) {
        start = ToInteger(position);
        if (start < 0.0) { start = 0.0 }
        if (start > len) { start = len }
    }
    if (want === 0.0) { return start }
    if (start + want > len) { start = len - want }
    let u: number = start;
    while (u >= 0.0) {
        if (UnitMatches(text, search, u)) { return u }
        u -= 1.0
    }
    return -1.0
}

export function StringSlice(text: string, start: number, end: number, hasEnd: boolean): string {
    const len: number = UnitCount(text);
    let first: number = ToInteger(start);
    if (first < 0.0) { first += len }
    if (first < 0.0) { first = 0.0 }
    if (first > len) { first = len }
    let last: number = len;
    if (hasEnd) {
        last = ToInteger(end);
        if (last < 0.0) { last += len }
        if (last < 0.0) { last = 0.0 }
        if (last > len) { last = len }
    }
    if (last <= first) { return "" }
    return UnitsText(text, first, last)
}

export function StringSubstring(text: string, start: number, end: number, hasEnd: boolean): string {
    const len: number = UnitCount(text);
    let first: number = ToInteger(start);
    if (first < 0.0) { first = 0.0 }
    if (first > len) { first = len }
    let last: number = len;
    if (hasEnd) {
        last = ToInteger(end);
        if (last < 0.0) { last = 0.0 }
        if (last > len) { last = len }
    }
    if (first > last) { const swap: number = first; first = last; last = swap }
    if (last <= first) { return "" }
    return UnitsText(text, first, last)
}

export function StringRepeat(text: string, count: number): string {
    const times: number = ToInteger(count);
    const units: number = UnitCount(text);
    if (times < 0.0) { throw "Invalid count value" }
    if (times * units > 9007199254740991.0) { throw "Invalid string length" }
    let out = nativeInit<Vec<u8>>({});
    let done: number = 0.0;
    while (done < times) { out = AppendRange(out, text, 0.0, text.length); done += 1.0 }
    return BuilderFinish(out)
}

export function StringPadStart(text: string, maxLength: number, fill: string): string {
    const units: number = UnitCount(text);
    if (maxLength === InfinityValue() || maxLength + units > 9007199254740991.0) { throw "Invalid string length" }
    let target: number = ToInteger(maxLength);
    if (target <= units) { return text }
    const fillUnits: number = UnitCount(fill);
    if (fillUnits === 0.0) { return text }
    let out = nativeInit<Vec<u8>>({});
    const padding: number = target - units;
    let done: number = 0.0;
    while (done + fillUnits <= padding) { out = AppendRange(out, fill, 0.0, fill.length); done += fillUnits }
    if (padding > done) { out = AppendUnits(out, fill, 0.0, padding - done) }
    out = AppendRange(out, text, 0.0, text.length);
    return BuilderFinish(out)
}

export function StringPadEnd(text: string, maxLength: number, fill: string): string {
    const units: number = UnitCount(text);
    if (maxLength === InfinityValue() || maxLength + units > 9007199254740991.0) { throw "Invalid string length" }
    let target: number = ToInteger(maxLength);
    if (target <= units) { return text }
    const fillUnits: number = UnitCount(fill);
    if (fillUnits === 0.0) { return text }
    let out = nativeInit<Vec<u8>>({});
    out = AppendRange(out, text, 0.0, text.length);
    const padding: number = target - units;
    let done: number = 0.0;
    while (done + fillUnits <= padding) { out = AppendRange(out, fill, 0.0, fill.length); done += fillUnits }
    if (padding > done) { out = AppendUnits(out, fill, 0.0, padding - done) }
    return BuilderFinish(out)
}

export function StringReplace(text: string, search: string, replacement: string): string {
    const found: number = StringIndexOf(text, search, 0.0);
    if (found < 0.0) { return text }
    const want: number = UnitCount(search);
    const matchFrom: number = UnitByteStart(text, found);
    const matchTo: number = UnitByteStart(text, found + want);
    let out = nativeInit<Vec<u8>>({});
    out = AppendRange(out, text, 0.0, matchFrom);
    const fill: number = UnitCount(replacement);
    let k: number = 0.0;
    while (k < fill) {
        const unit: number = UnitAt(replacement, k);
        if (unit === 36.0 && k + 1.0 < fill) {
            const next: number = UnitAt(replacement, k + 1.0);
            if (next === 36.0) { out = PushUnit(out, 36.0); k += 2.0; continue }
            if (next === 38.0) { out = AppendRange(out, text, matchFrom, matchTo); k += 2.0; continue }
            if (next === 96.0) { out = AppendRange(out, text, 0.0, matchFrom); k += 2.0; continue }
            if (next === 39.0) { out = AppendRange(out, text, matchTo, text.length); k += 2.0; continue }
        }
        if (unit >= 55296.0 && unit < 56320.0 && k + 1.0 < fill) {
            const tail: number = UnitAt(replacement, k + 1.0);
            if (tail >= 56320.0 && tail < 57344.0) {
                out = PushPoint(out, 65536.0 + (unit - 55296.0) * 1024.0 + (tail - 56320.0));
                k += 2.0;
                continue
            }
        }
        out = PushUnit(out, unit);
        k += 1.0
    }
    out = AppendRange(out, text, matchTo, text.length);
    return BuilderFinish(out)
}

function TrimWhitespace(unit: number): boolean {
    if (unit === 9.0 || unit === 10.0 || unit === 11.0 || unit === 12.0 || unit === 13.0) { return true }
    if (unit === 32.0 || unit === 160.0 || unit === 65279.0) { return true }
    if (unit === 5760.0 || unit === 8232.0 || unit === 8233.0 || unit === 8239.0 || unit === 8287.0 || unit === 12288.0) { return true }
    return unit >= 8192.0 && unit <= 8202.0
}

export function StringTrimStart(text: string): string {
    const len: number = UnitCount(text);
    let u: number = 0.0;
    while (u < len && TrimWhitespace(UnitAt(text, u))) { u += 1.0 }
    if (u === 0.0) { return text }
    return RangeText(text, UnitByteStart(text, u), text.length)
}

export function StringTrimEnd(text: string): string {
    const len: number = UnitCount(text);
    let u: number = len;
    while (u > 0.0 && TrimWhitespace(UnitAt(text, u - 1.0))) { u -= 1.0 }
    if (u === len) { return text }
    return RangeText(text, 0.0, UnitByteStart(text, u))
}

export function StringTrim(text: string): string {
    return StringTrimEnd(StringTrimStart(text))
}

export function StringToUpper(text: string): string {
    return TextDetach(Upper(text))
}

export function StringToLower(text: string): string {
    return TextDetach(Lower(text))
}
