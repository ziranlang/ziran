import { NotANumber, Infinity as PositiveInfinity, ScaleByPowerOfTwo } from "std/math";
import { Vec } from "std/vec";

export function NaNConstant(): number { return NotANumber(); }

export function JSDoubleInfinity(): number { return PositiveInfinity(); }

export function NotANumberValue(): number { return NotANumber(); }

export function InfinityValue(): number { return PositiveInfinity(); }

export function MathPI(): number { return 3.141592653589793; }

export function NumberIsFiniteGlobal(value: number): boolean {
    if (value !== value) { return false; }
    if (value === InfinityValue() || value === -InfinityValue()) { return false; }
    return true;
}

export function NumberIsNaNGlobal(value: number): boolean {
    return value !== value;
}
function MathAbsolute(value: number): number {
    if (value < 0.0) { return -value; }
    if (value === 0.0) { return 0.0; }
    return value;
}

function SignBit(value: number): boolean {
    if (value < 0.0) { return true; }
    if (value > 0.0) { return false; }
    if (value === 0.0) { return 1.0 / value < 0.0; }
    return false;
}
function MagParts(a: number): Vec<float64> {
    const out = nativeInit<Vec<float64>>({});
    VecPush(out, 0.0);
    VecPush(out, 0.0);
    let f: number = a;
    let e: number = 0.0;
    if (f >= 1.3407807929942597e+154) { f = f * 7.458340731200207e-155; e = e + 512.0; } else { if (f < 7.458340731200207e-155) { f = f * 1.3407807929942597e+154; e = e - 512.0; } }
    if (f >= 1.157920892373162e+77) { f = f * 8.636168555094445e-78; e = e + 256.0; } else { if (f < 8.636168555094445e-78) { f = f * 1.157920892373162e+77; e = e - 256.0; } }
    if (f >= 3.402823669209385e+38) { f = f * 2.938735877055719e-39; e = e + 128.0; } else { if (f < 2.938735877055719e-39) { f = f * 3.402823669209385e+38; e = e - 128.0; } }
    if (f >= 1.8446744073709552e+19) { f = f * 5.421010862427522e-20; e = e + 64.0; } else { if (f < 5.421010862427522e-20) { f = f * 1.8446744073709552e+19; e = e - 64.0; } }
    if (f >= 4294967296.0) { f = f * 2.3283064365386963e-10; e = e + 32.0; } else { if (f < 2.3283064365386963e-10) { f = f * 4294967296.0; e = e - 32.0; } }
    if (f >= 65536.0) { f = f * 1.52587890625e-05; e = e + 16.0; } else { if (f < 1.52587890625e-05) { f = f * 65536.0; e = e - 16.0; } }
    if (f >= 256.0) { f = f * 0.00390625; e = e + 8.0; } else { if (f < 0.00390625) { f = f * 256.0; e = e - 8.0; } }
    if (f >= 16.0) { f = f * 0.0625; e = e + 4.0; } else { if (f < 0.0625) { f = f * 16.0; e = e - 4.0; } }
    if (f >= 4.0) { f = f * 0.25; e = e + 2.0; } else { if (f < 0.25) { f = f * 4.0; e = e - 2.0; } }
    if (f >= 2.0) { f = f * 0.5; e = e + 1.0; } else { if (f < 0.5) { f = f * 2.0; e = e - 1.0; } }
    while (f >= 2.0) { f = f * 0.5; e = e + 1.0; }
    while (f < 1.0) { f = f * 2.0; e = e - 1.0; }
    nativeSet(out, s64(0), f);
    nativeSet(out, s64(1), e);
    return out;
}
function HighWord(value: number): s64 {
    const a: number = MathAbsolute(value);
    if (a !== a) { return s64(2147516416); }
    if (a === 0.0) { return s64(0); }
    if (a === InfinityValue()) { return s64(2146435072); }
    const mp = MagParts(a);
    const f0: number = nativeAt(mp, s64(0));
    const e: number = nativeAt(mp, s64(1));
    if (e >= -1022.0) {
        return s64((e + 1023.0) * 1048576.0) + s64((f0 - 1.0) * 1048576.0);
    }
    const m: s64 = s64(f0 * HighPower(s64(1074) + s64(e)));
    return m / s64(4294967296);
}

function LowWord(value: number): s64 {
    const a: number = MathAbsolute(value);
    if (a !== a) { return s64(0); }
    if (a === 0.0) { return s64(0); }
    if (a === InfinityValue()) { return s64(0); }
    const mp = MagParts(a);
    const f0: number = nativeAt(mp, s64(0));
    const e: number = nativeAt(mp, s64(1));
    if (e >= -1022.0) {
        return s64(f0 * 4503599627370496.0) % s64(4294967296);
    }
    const m: s64 = s64(f0 * HighPower(s64(1074) + s64(e)));
    return m % s64(4294967296);
}
function FromWords(sign: boolean, highMag: s64, low: s64): number {
    const expField: s64 = highMag / s64(1048576);
    const frac20: s64 = highMag % s64(1048576);
    let mag: number = 0.0;
    if (expField === s64(2047)) {
        if (low === s64(0) && frac20 === s64(0)) { mag = InfinityValue(); } else { mag = NotANumberValue(); }
    } else {
        if (expField === s64(0)) {
            const m: s64 = frac20 * s64(4294967296) + low;
            mag = Number(m) / 4503599627370496.0 * 2.2250738585072014e-308;
        } else {
            const m: s64 = s64(4503599627370496) + frac20 * s64(4294967296) + low;
            mag = Number(m) * HighPower(expField - s64(1075));
        }
    }
    if (sign) { return -mag; }
    return mag;
}

function HighPower(e: s64): number {
    let r: number = 1.0;
    let n: s64 = e;
    if (n >= s64(512)) { r = r * 1.3407807929942597e+154; n = n - s64(512); } else { if (n <= s64(-512)) { r = r * 7.458340731200207e-155; n = n + s64(512); } }
    if (n >= s64(256)) { r = r * 1.157920892373162e+77; n = n - s64(256); } else { if (n <= s64(-256)) { r = r * 8.636168555094445e-78; n = n + s64(256); } }
    if (n >= s64(128)) { r = r * 3.402823669209385e+38; n = n - s64(128); } else { if (n <= s64(-128)) { r = r * 2.938735877055719e-39; n = n + s64(128); } }
    if (n >= s64(64)) { r = r * 1.8446744073709552e+19; n = n - s64(64); } else { if (n <= s64(-64)) { r = r * 5.421010862427522e-20; n = n + s64(64); } }
    if (n >= s64(32)) { r = r * 4294967296.0; n = n - s64(32); } else { if (n <= s64(-32)) { r = r * 2.3283064365386963e-10; n = n + s64(32); } }
    if (n >= s64(16)) { r = r * 65536.0; n = n - s64(16); } else { if (n <= s64(-16)) { r = r * 1.52587890625e-05; n = n + s64(16); } }
    if (n >= s64(8)) { r = r * 256.0; n = n - s64(8); } else { if (n <= s64(-8)) { r = r * 0.00390625; n = n + s64(8); } }
    if (n >= s64(4)) { r = r * 16.0; n = n - s64(4); } else { if (n <= s64(-4)) { r = r * 0.0625; n = n + s64(4); } }
    if (n >= s64(2)) { r = r * 4.0; n = n - s64(2); } else { if (n <= s64(-2)) { r = r * 0.25; n = n + s64(2); } }
    if (n >= s64(1)) { r = r * 2.0; n = n - s64(1); } else { if (n <= s64(-1)) { r = r * 0.5; n = n + s64(1); } }
    while (n > s64(0)) { r = r * 2.0; n = n - s64(1); }
    while (n < s64(0)) { r = r * 0.5; n = n + s64(1); }
    return r;
}
function MathTrunc(value: number): number {
    if (value !== value || value === InfinityValue() || value === -InfinityValue() || value === 0.0) { return value; }
    if (value > 0.0) {
        if (value < 1.0) { return 0.0; }
    } else {
        if (value > -1.0) { return -0.0; }
    }
    if (value >= 9007199254740992.0 || value <= -9007199254740992.0) { return value; }
    const whole: s64 = s64(value);
    return Number(whole);
}

function MathFloor(value: number): number {
    if (value !== value || value === InfinityValue() || value === -InfinityValue() || value === 0.0) { return value; }
    if (value >= 9007199254740992.0 || value <= -9007199254740992.0) { return value; }
    const truncated: number = MathTrunc(value);
    if (truncated > value) { return truncated - 1.0; }
    return truncated;
}

function F64Exponent(f: number): s64 {
    const a: number = MathAbsolute(f);
    const h: s64 = HighWord(a);
    if (h < s64(1048576)) { return s64(-1074); }
    return h / s64(1048576) - s64(1075);
}

function NextFloat(f: number): number {
    const neg: boolean = SignBit(f);
    const a: number = MathAbsolute(f);
    const h: s64 = HighWord(a);
    const l: s64 = LowWord(a);
    if (!neg && h === s64(2146435072) && l === s64(0)) { return f; }
    let m: s64 = h * s64(4294967296) + l;
    if (neg && m === s64(0)) { return 0.0; }
    if (neg) { m = m - s64(1); } else { m = m + s64(1); }
    return FromWords(neg, m / s64(4294967296), m % s64(4294967296));
}
// Fixed-size little-endian big naturals: every buffer holds exactly 400
// u32 words (zeros above the value); helpers take and return the buffer
// so call sites rebind ownership instead of sharing it.
function BigZero(): Vec<u32> {
    const out = nativeInit<Vec<u32>>({});
    let z: s64 = s64(0);
    while (z < s64(400)) { VecPush(out, u32(0)); z += s64(1); }
    return out;
}
function BigOneV(): Vec<u32> {
    const out = BigZero();
    nativeSet(out, s64(0), u32(1));
    return out;
}
function BigCpy(dst: Vec<u32>, src: Vec<u32>): Vec<u32> {
    let i: s64 = s64(0);
    while (i < s64(400)) { nativeSet(dst, i, nativeAt(src, i)); i += s64(1); }
    return dst;
}
function BigMulR(a: Vec<u32>, mul: u32, add: u32): Vec<u32> {
    let carry: u64 = u64(add);
    let i: s64 = s64(0);
    while (i < s64(400)) {
        const product: u64 = u64(nativeAt(a, i)) * u64(mul) + carry;
        nativeSet(a, i, u32(product % u64(4294967296)));
        carry = product >> u64(32);
        i += s64(1);
    }
    return a;
}
function BigSubR(a: Vec<u32>, b: Vec<u32>): Vec<u32> {
    let borrow: s64 = s64(0);
    let i: s64 = s64(0);
    while (i < s64(400)) {
        const right: s64 = borrow + s64(nativeAt(b, i));
        const left: s64 = s64(nativeAt(a, i));
        let diff: s64 = left - right;
        if (diff < s64(0)) { diff = diff + s64(4294967296); borrow = s64(1); } else { borrow = s64(0); }
        nativeSet(a, i, u32(diff));
        i += s64(1);
    }
    return a;
}
function BigShiftUpR(a: Vec<u32>, bits: s64): Vec<u32> {
    if (bits > s64(0)) {
        const whole: s64 = bits / s64(32);
        const part: s64 = bits % s64(32);
        if (whole >= s64(400)) {
            let z: s64 = s64(0);
            while (z < s64(400)) { nativeSet(a, z, u32(0)); z += s64(1); }
        } else {
            let i: s64 = s64(399);
            while (i >= s64(0)) {
                let word: u64 = u64(0);
                if (i >= whole) {
                    word = u64(nativeAt(a, i - whole)) << u64(Number(part));
                    if (part !== s64(0) && i - whole - s64(1) >= s64(0)) {
                        word = word | (u64(nativeAt(a, i - whole - s64(1))) >> u64(Number(32 - Number(part))));
                    }
                }
                nativeSet(a, i, u32(word % u64(4294967296)));
                i -= s64(1);
            }
        }
    }
    return a;
}
function BigShiftDownR(a: Vec<u32>, bits: s64): Vec<u32> {
    if (bits > s64(0)) {
        const whole: s64 = bits / s64(32);
        const part: s64 = bits % s64(32);
        if (whole >= s64(400)) {
            let z: s64 = s64(0);
            while (z < s64(400)) { nativeSet(a, z, u32(0)); z += s64(1); }
        } else {
            let i: s64 = s64(0);
            while (i < s64(400)) {
                let word: u64 = u64(0);
                if (i + whole < s64(400)) {
                    word = u64(nativeAt(a, i + whole)) >> u64(Number(part));
                    if (part !== s64(0) && i + whole + s64(1) < s64(400)) {
                        word = word | (u64(nativeAt(a, i + whole + s64(1))) << u64(Number(32 - Number(part))));
                    }
                }
                nativeSet(a, i, u32(word % u64(4294967296)));
                i += s64(1);
            }
        }
    }
    return a;
}
// Round the exact positive ratio to binary64, nearest with ties to even.
// Consumes numerator and denominator.
function RatioOf(numerator: Vec<u32>, denominator: Vec<u32>, sticky: boolean): number {
    let a = BigZero();
    let b = BigZero();
    let ci: s64 = s64(0);
    while (ci < numerator.count && ci < s64(400)) { nativeSet(a, ci, nativeAt(numerator, ci)); ci += s64(1); }
    ci = s64(0);
    while (ci < denominator.count && ci < s64(400)) { nativeSet(b, ci, nativeAt(denominator, ci)); ci += s64(1); }
    let nbits: s64 = s64(0);
    let t: s64 = s64(399);
    while (t >= s64(0) && Number(nativeAt(a, t)) === 0) { t -= s64(1); }
    if (t >= s64(0)) {
        nbits = (t + s64(1)) * s64(32);
        let w: u32 = nativeAt(a, t);
        while (Number(w) !== 0) { nbits += s64(1); w = u32(Number(w) / 2); }
    }
    let dbits: s64 = s64(0);
    t = s64(399);
    while (t >= s64(0) && Number(nativeAt(b, t)) === 0) { t -= s64(1); }
    if (t >= s64(0)) {
        dbits = (t + s64(1)) * s64(32);
        let w2: u32 = nativeAt(b, t);
        while (Number(w2) !== 0) { dbits += s64(1); w2 = u32(Number(w2) / 2); }
    }
    let exponent: s64 = nbits - dbits;
    let sa = BigZero();
    let sb = BigZero();
    ci = s64(0);
    while (ci < s64(400)) { nativeSet(sa, ci, nativeAt(a, ci)); ci += s64(1); }
    ci = s64(0);
    while (ci < s64(400)) { nativeSet(sb, ci, nativeAt(b, ci)); ci += s64(1); }
    if (exponent >= s64(0)) { sb = BigShiftUpR(sb, exponent); } else { sa = BigShiftUpR(sa, -exponent); }
    let sc: s64 = s64(0);
    let j: s64 = s64(399);
    while (j >= s64(0)) {
        const wa: u32 = nativeAt(sa, j);
        const wb: u32 = nativeAt(sb, j);
        if (wa !== wb) { sc = wa < wb ? s64(-1) : s64(1); break; }
        j -= s64(1);
    }
    if (sc < s64(0)) { exponent -= s64(1); }
    if (exponent > s64(1023)) { return PositiveInfinity(); }
    if (exponent < s64(-1075)) { return 0.0; }
    let unit: s64 = exponent - s64(52);
    if (unit < s64(-1074)) { unit = s64(-1074); }
    const K: s64 = exponent - unit;
    let sa2 = BigZero();
    let sb2 = BigZero();
    ci = s64(0);
    while (ci < s64(400)) { nativeSet(sa2, ci, nativeAt(a, ci)); ci += s64(1); }
    ci = s64(0);
    while (ci < s64(400)) { nativeSet(sb2, ci, nativeAt(b, ci)); ci += s64(1); }
    if (unit < s64(0)) { sa2 = BigShiftUpR(sa2, -unit); } else { sb2 = BigShiftUpR(sb2, unit); }
    let quotient: u64 = u64(0);
    let bit: s64 = K;
    while (bit >= s64(0)) {
        let tb = BigZero();
        let cw: s64 = s64(0);
        while (cw < s64(400)) { nativeSet(tb, cw, nativeAt(sb2, cw)); cw += s64(1); }
        tb = BigShiftUpR(tb, bit);
        let cc: s64 = s64(0);
        let j2: s64 = s64(399);
        while (j2 >= s64(0)) {
            const va: u32 = nativeAt(sa2, j2);
            const vb: u32 = nativeAt(tb, j2);
            if (va !== vb) { cc = va < vb ? s64(-1) : s64(1); break; }
            j2 -= s64(1);
        }
        if (cc >= s64(0)) {
            sa2 = BigSubR(sa2, tb);
            quotient = quotient | (u64(1) << u64(Number(bit)));
        }
        bit -= s64(1);
    }
    sa2 = BigMulR(sa2, u32(2), u32(0));
    let half: s64 = s64(0);
    let j3: s64 = s64(399);
    while (j3 >= s64(0)) {
        const xa: u32 = nativeAt(sa2, j3);
        const xb: u32 = nativeAt(sb2, j3);
        if (xa !== xb) { half = xa < xb ? s64(-1) : s64(1); break; }
        j3 -= s64(1);
    }
    if (half > s64(0) || (half === s64(0) && (sticky || (quotient % u64(2)) !== u64(0)))) { quotient += u64(1); }
    return ScaleByPowerOfTwo(Number(quotient), s32(Number(unit)));
}
// Shortest round-trip decimal digits (Gay), then ECMA-262 radix-10 format.
function FormatShortest(value: number): string {
    const sign: boolean = value < 0.0;
    let v: number = MathAbsolute(value);
    let exponent: s64 = s64(0);
    while (v >= 4294967296.0) { v /= 4294967296.0; exponent += s64(32); }
    while (v < 1.0) { v *= 4294967296.0; exponent -= s64(32); }
    while (v >= 2.0) { v *= 0.5; exponent += s64(1); }
    let mantissa: s64 = s64(v * 4503599627370496.0);
    exponent -= s64(52);
    while (exponent < s64(-1074)) { mantissa = mantissa >> s64(1); exponent += s64(1); }
    const even: boolean = (mantissa & s64(1)) === s64(0);
    const mag4: u64 = u64(mantissa * s64(4));
    let lower = BigZero();
    lower = BigMulR(lower, u32(1), mantissa === s64(4503599627370496) && exponent > s64(-1074) ? u32(1) : u32(2));
    let upper = BigZero();
    upper = BigMulR(upper, u32(1), u32(2));
    let remainder = BigZero();
    remainder = BigMulR(remainder, u32(1), u32(mag4 >> u64(32)));
    remainder = BigShiftUpR(remainder, s64(32));
    remainder = BigMulR(remainder, u32(1), u32(mag4 % u64(4294967296)));
    let divisor = BigZero();
    divisor = BigMulR(divisor, u32(1), u32(1));
    if (exponent >= s64(2)) {
        remainder = BigShiftUpR(remainder, exponent - s64(2));
        lower = BigShiftUpR(lower, exponent - s64(2));
        upper = BigShiftUpR(upper, exponent - s64(2));
    } else {
        divisor = BigShiftUpR(divisor, s64(2) - exponent);
    }
    let order: s64 = s64(0);
    let scaled: boolean = false;
    while (!scaled) {
        let cc: s64 = s64(0);
        let j: s64 = s64(399);
        while (j >= s64(0)) {
            const va: u32 = nativeAt(remainder, j);
            const vb: u32 = nativeAt(divisor, j);
            if (va !== vb) { cc = va < vb ? s64(-1) : s64(1); break; }
            j -= s64(1);
        }
        if (cc >= s64(0)) { scaled = true; } else {
            remainder = BigMulR(remainder, u32(10), u32(0));
            lower = BigMulR(lower, u32(10), u32(0));
            upper = BigMulR(upper, u32(10), u32(0));
            order -= s64(1);
        }
    }
    let probe = BigZero();
    let pw: s64 = s64(0);
    while (pw < s64(400)) { nativeSet(probe, pw, nativeAt(divisor, pw)); pw += s64(1); }
    probe = BigMulR(probe, u32(10), u32(0));
    let probed: boolean = false;
    while (!probed) {
        let cc: s64 = s64(0);
        let j: s64 = s64(399);
        while (j >= s64(0)) {
            const va: u32 = nativeAt(remainder, j);
            const vb: u32 = nativeAt(probe, j);
            if (va !== vb) { cc = va < vb ? s64(-1) : s64(1); break; }
            j -= s64(1);
        }
        if (cc < s64(0)) { probed = true; } else {
            order += s64(1);
            divisor = BigMulR(divisor, u32(10), u32(0));
            probe = BigMulR(probe, u32(10), u32(0));
        }
    }
    const digits = nativeInit<Vec<u8>>({});
    let count: s64 = s64(0);
    let finished: boolean = false;
    while (!finished) {
        let digit: s64 = s64(0);
        let subtracting: boolean = true;
        while (subtracting) {
            let cc: s64 = s64(0);
            let j: s64 = s64(399);
            while (j >= s64(0)) {
                const va: u32 = nativeAt(remainder, j);
                const vb: u32 = nativeAt(divisor, j);
                if (va !== vb) { cc = va < vb ? s64(-1) : s64(1); break; }
                j -= s64(1);
            }
            if (cc < s64(0)) { subtracting = false; } else {
                let dv = BigZero();
                let dw: s64 = s64(0);
                while (dw < s64(400)) { nativeSet(dv, dw, nativeAt(divisor, dw)); dw += s64(1); }
                remainder = BigSubR(remainder, dv);
                digit += s64(1);
            }
        }
        VecPush(digits, u8(Number(digit)));
        count += s64(1);
        let lowCmp: s64 = s64(0);
        let j: s64 = s64(399);
        while (j >= s64(0)) {
            const va: u32 = nativeAt(remainder, j);
            const vb: u32 = nativeAt(lower, j);
            if (va !== vb) { lowCmp = va < vb ? s64(-1) : s64(1); break; }
            j -= s64(1);
        }
        const low: boolean = lowCmp < s64(0) || (even && lowCmp === s64(0));
        let gap = BigZero();
        let gv: s64 = s64(0);
        while (gv < s64(400)) { nativeSet(gap, gv, nativeAt(divisor, gv)); gv += s64(1); }
        let rv = BigZero();
        let rw: s64 = s64(0);
        while (rw < s64(400)) { nativeSet(rv, rw, nativeAt(remainder, rw)); rw += s64(1); }
        gap = BigSubR(gap, rv);
        let highCmp: s64 = s64(0);
        let j2: s64 = s64(399);
        while (j2 >= s64(0)) {
            const va: u32 = nativeAt(upper, j2);
            const vb: u32 = nativeAt(gap, j2);
            if (va !== vb) { highCmp = va < vb ? s64(-1) : s64(1); break; }
            j2 -= s64(1);
        }
        const high: boolean = highCmp > s64(0) || (even && highCmp === s64(0));
        if (low || high) {
            let twice = BigZero();
            let tw: s64 = s64(0);
            while (tw < s64(400)) { nativeSet(twice, tw, nativeAt(remainder, tw)); tw += s64(1); }
            twice = BigMulR(twice, u32(2), u32(0));
            let middle: s64 = s64(0);
            let j3: s64 = s64(399);
            while (j3 >= s64(0)) {
                const va: u32 = nativeAt(twice, j3);
                const vb: u32 = nativeAt(divisor, j3);
                if (va !== vb) { middle = va < vb ? s64(-1) : s64(1); break; }
                j3 -= s64(1);
            }
            if (high && (!low || middle > s64(0) || (middle === s64(0) && (digit % s64(2)) !== s64(0)))) {
                let ri: s64 = count - s64(1);
                while (ri >= s64(0) && Number(nativeAt(digits, ri)) === 9) { nativeSet(digits, ri, u8(0)); ri -= s64(1); }
                if (ri < s64(0)) {
                    nativeSet(digits, s64(0), u8(1));
                    count = s64(1);
                    order += s64(1);
                } else {
                    nativeSet(digits, ri, u8(Number(nativeAt(digits, ri)) + 1));
                }
            }
            while (count > s64(1) && Number(nativeAt(digits, count - s64(1))) === 0) { count -= s64(1); }
            finished = true;
        } else {
            remainder = BigMulR(remainder, u32(10), u32(0));
            lower = BigMulR(lower, u32(10), u32(0));
            upper = BigMulR(upper, u32(10), u32(0));
        }
    }

const n: s64 = order + s64(1);
    const k: s64 = count;
    const out = nativeInit<Vec<u8>>({});
    if (sign) { VecPush(out, u8(45)); }
    if (k <= n && n <= s64(21)) {
        let i: s64 = s64(0);
        while (i < k) { VecPush(out, u8(48 + Number(nativeAt(digits, i)))); i += s64(1); }
        i = s64(0);
        while (i < n - k) { VecPush(out, u8(48)); i += s64(1); }
    } else if (s64(0) < n && n <= s64(21)) {
        let i: s64 = s64(0);
        while (i < n) { VecPush(out, u8(48 + Number(nativeAt(digits, i)))); i += s64(1); }
        VecPush(out, u8(46));
        while (i < k) { VecPush(out, u8(48 + Number(nativeAt(digits, i)))); i += s64(1); }
    } else if (n > s64(-6) && n <= s64(0)) {
        VecPush(out, u8(48));
        VecPush(out, u8(46));
        let i: s64 = s64(0);
        while (i < -n) { VecPush(out, u8(48)); i += s64(1); }
        let d3: s64 = s64(0);
        while (d3 < k) { VecPush(out, u8(48 + Number(nativeAt(digits, d3)))); d3 += s64(1); }
    } else {
        VecPush(out, u8(48 + Number(nativeAt(digits, s64(0)))));
        if (k > s64(1)) {
            VecPush(out, u8(46));
            let i: s64 = s64(1);
            while (i < k) { VecPush(out, u8(48 + Number(nativeAt(digits, i)))); i += s64(1); }
        }
        VecPush(out, u8(101));
        let expval: s64 = n - s64(1);
        if (expval < s64(0)) { VecPush(out, u8(45)); expval = -expval; } else { VecPush(out, u8(43)); }
        const expdigits = nativeInit<Vec<u8>>({});
        if (expval === s64(0)) { VecPush(expdigits, u8(0)); }
        while (expval > s64(0)) { VecPush(expdigits, u8(Number(expval % s64(10)))); expval = expval / s64(10); }
        let ei: s64 = expdigits.count - s64(1);
        while (ei >= s64(0)) { VecPush(out, u8(48 + Number(nativeAt(expdigits, ei)))); ei -= s64(1); }
    }
    return BuilderFinish(out);
}
// V8 DoubleToRadixCString: exact fractional digits with half-even rounding
// against the value's rounding delta, zero-filled integer digits.
function DigitChar(d: number): u8 {
    if (d < 10) { return u8(48 + d); }
    return u8(87 + d);
}

// Exact std::fmod(x, yI) for x >= 0 and integer yI in [2, 36]. V8's radix
// integer-digit loop uses Modulo() == std::fmod; a trunc(x/y)-based remainder
// diverges whenever x/y rounds across an integer boundary.
function FModRadix(x: number, yI: s64): number {
    if (x <= 0.0) { return 0.0; }
    const y: number = Number(yI);
    if (x < y) { return x; }
    if (x < 9007199254740992.0) {
        const k: number = MathFloor(x);
        const f: number = x - k;
        return Number(s64(k) % yI) + f;
    }
    const mp = MagParts(x);
    const f0: number = nativeAt(mp, s64(0));
    const e0: number = nativeAt(mp, s64(1));
    let r: s64 = s64(f0 * 4503599627370496.0) % yI;
    let steps: s64 = s64(e0) - s64(52);
    while (steps > s64(0)) { r = (r * s64(2)) % yI; steps -= s64(1); }
    return Number(r);
}

function FormatRadix(value: number, radix: s64): string {
    const sign: boolean = value < 0.0;
    const magnitude: number = MathAbsolute(value);
    const baseF: number = Number(radix);
    const intdigits = nativeInit<Vec<u8>>({});
    const frdigits = nativeInit<Vec<u8>>({});
    let integer: number = MathFloor(magnitude);
    let fraction: number = magnitude - integer;
    let delta: number = 0.5 * (NextFloat(magnitude) - magnitude);
    const smallest: number = NextFloat(0.0);
    if (delta < smallest) { delta = smallest; }
    let dotWritten: boolean = false;
    let frlen: s64 = s64(0);
    if (fraction >= delta) {
        dotWritten = true;
        while (true) {
            fraction *= baseF;
            delta *= baseF;
            const digit: s64 = s64(fraction);
            VecPush(frdigits, u8(Number(digit)));
            frlen += s64(1);
            fraction -= Number(digit);
            if ((fraction > 0.5 || (fraction === 0.5 && (digit % s64(2)) === s64(1))) && fraction + delta > 1.0) {
                let carried: boolean = false;
                while (!carried) {
                    frlen -= s64(1);
                    if (frlen === s64(0)) { integer += 1.0; carried = true; break; }
                    const c: s64 = s64(Number(nativeAt(frdigits, frlen)));
                    if (c + s64(1) < radix) {
                        nativeSet(frdigits, frlen, u8(Number(c) + 1));
                        frlen += s64(1);
                        carried = true; break;
                    }
                }
                break;
            }
            if (fraction < delta) { break; }
        }
    }    while (F64Exponent(integer / baseF) > s64(0)) {
        integer /= baseF;
        VecPush(intdigits, u8(0));
    }
    while (true) {
        const rem: number = FModRadix(integer, radix);
        VecPush(intdigits, u8(Number(rem)));
        integer = (integer - rem) / baseF;
        if (integer <= 0.0) { break; }
    }
    const out = nativeInit<Vec<u8>>({});
    if (sign) { VecPush(out, u8(45)); }
    let i: s64 = intdigits.count - s64(1);
    while (i >= s64(0)) { VecPush(out, DigitChar(Number(nativeAt(intdigits, i)))); i -= s64(1); }
    if (dotWritten) {
        VecPush(out, u8(46));
        i = s64(0);
        while (i < frlen) { VecPush(out, DigitChar(Number(nativeAt(frdigits, i)))); i += s64(1); }
    }
    return BuilderFinish(out);
}

export function NumberToString(value: number, radix: number): string {
    if (value !== value) { return "NaN"; }
    if (value === 0.0) { return "0"; }
    if (value === InfinityValue()) { return "Infinity"; }
    if (value === -InfinityValue()) { return "-Infinity"; }
    // Node truncates the radix toward zero first; every double in [2, 37) truncates into [2, 36] and nothing outside does.
    if (!(radix >= 2.0 && radix < 37.0)) { throw "toString() radix argument must be between 2 and 36"; }
    const radixI: s64 = s64(radix);
    if (radixI === s64(10)) { return FormatShortest(value); }
    return FormatRadix(value, radixI);
}
export function NumberToFixed(value: number, fractionDigits: number): string {
    if (value !== value) { return "NaN"; }
    if (value === InfinityValue()) { return "Infinity"; }
    if (value === -InfinityValue()) { return "-Infinity"; }
    let f: s64 = s64(0);
    if (fractionDigits !== fractionDigits) { f = s64(0); }
    else if (fractionDigits >= 100.0) { f = s64(100); }
    else if (fractionDigits <= 0.0) { f = s64(0); }
    else { f = s64(fractionDigits); }
    if (value === 0.0) {
        const zeroOut = nativeInit<Vec<u8>>({});
        VecPush(zeroOut, u8(48));
        if (f > s64(0)) {
            VecPush(zeroOut, u8(46));
            let zi: s64 = s64(0);
            while (zi < f) { VecPush(zeroOut, u8(48)); zi += s64(1); }
        }
        return BuilderFinish(zeroOut);
    }
    if (MathAbsolute(value) >= 1e21) { return NumberToString(value, 10); }
    const sign: boolean = value < 0.0;
    const mp = MagParts(MathAbsolute(value));
    const f0: number = nativeAt(mp, s64(0));
    const e0: number = nativeAt(mp, s64(1));
    const m52: s64 = s64(f0 * 4503599627370496.0);
    const E: s64 = s64(e0);
    const sshift: s64 = E - s64(52);
    let N = BigZero();
    const m52v: u64 = u64(m52);
    N = BigMulR(N, u32(1), u32(m52v >> u64(32)));
    N = BigShiftUpR(N, s64(32));
    N = BigMulR(N, u32(1), u32(m52v % u64(4294967296)));
    let fi: s64 = s64(0);
    while (fi < f) { N = BigMulR(N, u32(10), u32(0)); fi += s64(1); }
    let nbits: s64 = s64(0);
    let t0: s64 = s64(399);
    while (t0 >= s64(0) && Number(nativeAt(N, t0)) === 0) { t0 -= s64(1); }
    if (t0 >= s64(0)) {
        nbits = (t0 + s64(1)) * s64(32);
        let w0: u32 = nativeAt(N, t0);
        while (Number(w0) !== 0) { nbits += s64(1); w0 = u32(Number(w0) / 2); }
    }
    let q = BigZero();
    let roundup: boolean = false;
    if (sshift >= s64(0)) {
        let ci: s64 = s64(0);
        while (ci < s64(400)) { nativeSet(q, ci, nativeAt(N, ci)); ci += s64(1); }
        q = BigShiftUpR(q, sshift);
    } else {
        const k: s64 = -sshift;
        if (nbits > k) {
            let cj: s64 = s64(0);
            while (cj < s64(400)) { nativeSet(q, cj, nativeAt(N, cj)); cj += s64(1); }
            q = BigShiftDownR(q, k);
            let rsh = BigZero();
            let ck: s64 = s64(0);
            while (ck < s64(400)) { nativeSet(rsh, ck, nativeAt(q, ck)); ck += s64(1); }
            rsh = BigShiftUpR(rsh, k);
            let rn = BigZero();
            let cm: s64 = s64(0);
            while (cm < s64(400)) { nativeSet(rn, cm, nativeAt(N, cm)); cm += s64(1); }
            rn = BigSubR(rn, rsh);
            let rbits: s64 = s64(0);
            let rt: s64 = s64(399);
            while (rt >= s64(0) && Number(nativeAt(rn, rt)) === 0) { rt -= s64(1); }
            if (rt >= s64(0)) {
                rbits = (rt + s64(1)) * s64(32);
                let rw: u32 = nativeAt(rn, rt);
                while (Number(rw) !== 0) { rbits += s64(1); rw = u32(Number(rw) / 2); }
            }
            roundup = rbits >= k + s64(32);
        }
    }
    if (roundup) { q = BigMulR(q, u32(1), u32(1)); }
    const decdigits = nativeInit<Vec<u8>>({});
    let live: boolean = false;
    let dz0: s64 = s64(0);
    while (dz0 < s64(400)) {
        if (nativeAt(q, dz0) !== u32(0)) { live = true; dz0 = s64(400); } else { dz0 += s64(1); }
    }
    let done: boolean = false;
    while (!done) {
        let rem: s64 = s64(0);
        let di: s64 = s64(399);
        while (di >= s64(0)) {
            const cur: s64 = rem * s64(4294967296) + s64(nativeAt(q, di));
            nativeSet(q, di, u32(cur / s64(10)));
            rem = cur % s64(10);
            di -= s64(1);
        }
        VecPush(decdigits, u8(Number(rem)));
        if (live) {
            live = false;
            let dz: s64 = s64(0);
            while (dz < s64(400)) {
                if (nativeAt(q, dz) !== u32(0)) { live = true; dz = s64(400); } else { dz += s64(1); }
            }
            if (!live) { done = true; }
        } else { done = true; }
    }
    const out = nativeInit<Vec<u8>>({});
    if (sign) { VecPush(out, u8(45)); }
    const total: s64 = decdigits.count;
    if (total > f) {
        let oi: s64 = total - s64(1);
        while (oi >= f) { VecPush(out, u8(48 + Number(nativeAt(decdigits, oi)))); oi -= s64(1); }
        if (f > s64(0)) {
            VecPush(out, u8(46));
            oi = f - s64(1);
            while (oi >= s64(0)) { VecPush(out, u8(48 + Number(nativeAt(decdigits, oi)))); oi -= s64(1); }
        }
    } else {
        VecPush(out, u8(48));
        if (f > s64(0)) {
            VecPush(out, u8(46));
            let zeros: s64 = f - total;
            let oi2: s64 = s64(0);
            while (oi2 < zeros) { VecPush(out, u8(48)); oi2 += s64(1); }
            let oi3: s64 = total - s64(1);
            while (oi3 >= s64(0)) { VecPush(out, u8(48 + Number(nativeAt(decdigits, oi3)))); oi3 -= s64(1); }
        }
    }
    return BuilderFinish(out);
}
// JS StringTrim whitespace (single bytes, by leading byte).
function IsTrimByteAt(s: string, i: s64): boolean {
    const b: number = s.charCodeAt(Number(i));
    if (b === 9 || b === 10 || b === 11 || b === 12 || b === 13 || b === 32) { return true; }
    if (b === 194 && i + s64(1) < s64(s.length) && s.charCodeAt(Number(i + s64(1))) === 160) { return true; }
    if (b === 225 && i + s64(2) < s64(s.length)) {
        if (s.charCodeAt(Number(i + s64(1))) === 154 && s.charCodeAt(Number(i + s64(2))) === 128) { return true; }
    }
    if (b === 226 && i + s64(2) < s64(s.length)) {
        const b1: number = s.charCodeAt(Number(i + s64(1)));
        const b2: number = s.charCodeAt(Number(i + s64(2)));
        if (b1 === 128 && b2 >= 128 && b2 <= 138) { return true; }
        if (b1 === 128 && (b2 === 168 || b2 === 169)) { return true; }
        if (b1 === 128 && b2 === 175) { return true; }
        if (b1 === 129 && b2 === 159) { return true; }
    }
    if (b === 227 && i + s64(2) < s64(s.length)) {
        if (s.charCodeAt(Number(i + s64(1))) === 128 && s.charCodeAt(Number(i + s64(2))) === 128) { return true; }
    }
    if (b === 239 && i + s64(2) < s64(s.length)) {
        if (s.charCodeAt(Number(i + s64(1))) === 187 && s.charCodeAt(Number(i + s64(2))) === 191) { return true; }
    }
    return false;
}

// Whether a JS trim sequence ends exactly at the exclusive end index.
function IsTrimEndAt(s: string, end: s64): boolean {
    if (end >= s64(1)) {
        const b: number = s.charCodeAt(Number(end - s64(1)));
        if (b === 9 || b === 10 || b === 11 || b === 12 || b === 13 || b === 32) { return true; }
    }
    if (end >= s64(2)) {
        if (s.charCodeAt(Number(end - s64(2))) === 194 && s.charCodeAt(Number(end - s64(1))) === 160) { return true; }
    }
    if (end >= s64(3)) {
        const b0: number = s.charCodeAt(Number(end - s64(3)));
        const b1: number = s.charCodeAt(Number(end - s64(2)));
        const b2: number = s.charCodeAt(Number(end - s64(1)));
        if (b0 === 225 && b1 === 154 && b2 === 128) { return true; }
        if (b0 === 226 && b1 === 128 && b2 >= 128 && b2 <= 138) { return true; }
        if (b0 === 226 && b1 === 128 && (b2 === 168 || b2 === 169)) { return true; }
        if (b0 === 226 && b1 === 128 && b2 === 175) { return true; }
        if (b0 === 226 && b1 === 129 && b2 === 159) { return true; }
        if (b0 === 227 && b1 === 128 && b2 === 128) { return true; }
        if (b0 === 239 && b1 === 187 && b2 === 191) { return true; }
    }
    return false;
}
export function ParseInt(text: string, radix: number): number {
    let start: s64 = s64(0);
    let end: s64 = s64(text.length);
    while (start < end && IsTrimByteAt(text, start)) { start += s64(1); }
    while (end > start && IsTrimEndAt(text, end)) { end -= s64(1); }
    let negative: boolean = false;
    if (start < end) {
        const b: number = text.charCodeAt(Number(start));
        if (b === 45) { negative = true; start += s64(1); }
        else if (b === 43) { start += s64(1); }
    }
    let rt: number = 0.0;
    if (radix !== radix) { rt = 0.0; }
    else if (radix >= 9007199254740992.0 || radix <= -9007199254740992.0) { rt = radix; }
    else { rt = MathTrunc(radix); }
    let r: s64 = s64(0);
    if (rt >= -2147483648.0 && rt <= 2147483647.0) { r = s64(rt); }
    else {
        let w: number = rt - MathFloor(rt / 4294967296.0) * 4294967296.0;
        if (w >= 2147483648.0) { w -= 4294967296.0; }
        r = s64(w);
    }
    const hasPrefix: boolean = start + s64(1) < end && text.charCodeAt(Number(start)) === 48 && (text.charCodeAt(Number(start + s64(1))) === 120 || text.charCodeAt(Number(start + s64(1))) === 88);
    if (r === s64(0)) {
        if (hasPrefix) { r = s64(16); start += s64(2); } else { r = s64(10); }
    } else if (r === s64(16) && hasPrefix) {
        start += s64(2);
    }
    if (r < s64(2) || r > s64(36)) { return NotANumberValue(); }
    let any: boolean = false;
    let accum = BigZero();
    const rf: u32 = u32(Number(r));
    let i: s64 = start;
    while (i < end) {
        const b: number = text.charCodeAt(Number(i));
        let d: number = -1;
        if (b >= 48 && b <= 57) { d = b - 48; }
        else if (b >= 97 && b <= 122) { d = b - 87; }
        else if (b >= 65 && b <= 90) { d = b - 55; }
        if (d < 0 || d >= Number(r)) { break; }
        accum = BigMulR(accum, rf, u32(d));
        any = true;
        i += s64(1);
    }
    if (!any) { return NotANumberValue(); }
    const magnitude: number = RatioOf(accum, BigOneV(), false);
    if (negative) { return -magnitude; }
    return magnitude;
}
export function ParseFloat(text: string): number {
    let start: s64 = s64(0);
    let end: s64 = s64(text.length);
    while (start < end && IsTrimByteAt(text, start)) { start += s64(1); }
    while (end > start && IsTrimEndAt(text, end)) { end -= s64(1); }
    let negative: boolean = false;
    if (start < end) {
        const b: number = text.charCodeAt(Number(start));
        if (b === 45) { negative = true; start += s64(1); }
        else if (b === 43) { start += s64(1); }
    }
    if (start + s64(8) <= end) {
        if (text.charCodeAt(Number(start)) === 73 && text.charCodeAt(Number(start + s64(1))) === 110 && text.charCodeAt(Number(start + s64(2))) === 102 && text.charCodeAt(Number(start + s64(3))) === 105 && text.charCodeAt(Number(start + s64(4))) === 110 && text.charCodeAt(Number(start + s64(5))) === 105 && text.charCodeAt(Number(start + s64(6))) === 116 && text.charCodeAt(Number(start + s64(7))) === 121) {
            if (negative) { return -PositiveInfinity(); }
            return PositiveInfinity();
        }
    }
    let number = BigZero();
    let digits: s64 = s64(0);
    let significant: s64 = s64(0);
    let fraction: s64 = s64(0);
    let kept: s64 = s64(0);
    let point: boolean = false;
    let sticky: boolean = false;
    let at: s64 = start;
    while (at < end) {
        const b: number = text.charCodeAt(Number(at));
        if (b === 46 && !point) { point = true; at += s64(1); continue; }
        if (b < 48 || b > 57) { break; }
        const digit: u32 = u32(b - 48);
        digits += s64(1);
        if (point) { fraction += s64(1); }
        if (digit !== u32(0) || significant > s64(0)) {
            significant += s64(1);
            if (kept < s64(1100)) { number = BigMulR(number, u32(10), digit); kept += s64(1); }
            else if (digit !== u32(0)) { sticky = true; }
        }
        at += s64(1);
    }
    let decimal: s64 = s64(0);
    if (at < end && (text.charCodeAt(Number(at)) === 101 || text.charCodeAt(Number(at)) === 69)) {
        let eat: s64 = at + s64(1);
        let minus: boolean = false;
        if (eat < end) {
            const sb: number = text.charCodeAt(Number(eat));
            if (sb === 45) { minus = true; eat += s64(1); }
            else if (sb === 43) { eat += s64(1); }
        }
        const estart: s64 = eat;
        const limit: s64 = s64(text.length) + s64(10000);
        while (eat < end) {
            const eb: number = text.charCodeAt(Number(eat));
            if (eb < 48 || eb > 57) { break; }
            if (decimal < limit) { decimal = decimal * s64(10) + s64(eb - 48); }
            eat += s64(1);
        }
        if (eat !== estart) {
            at = eat;
            if (minus) { decimal = -decimal; }
        }
    }
    if (digits === s64(0)) { return NotANumberValue(); }
    let result: number = 0.0;
    if (significant > s64(0)) {
        const order: s64 = decimal - fraction + significant - s64(1);
        if (order > s64(308)) { result = PositiveInfinity(); }
        else if (order >= s64(-324)) {
            let power: s64 = order - kept + s64(1);
            let den = BigOneV();
            while (power > s64(0)) { number = BigMulR(number, u32(10), u32(0)); power -= s64(1); }
            while (power < s64(0)) { den = BigMulR(den, u32(10), u32(0)); power += s64(1); }
            result = RatioOf(number, den, sticky);
        }
    }
    if (negative) { return -result; }
    return result;
}
