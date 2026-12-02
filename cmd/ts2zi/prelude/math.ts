import { RoundToInteger, Sqrt } from "std/math";
import { Vec } from "std/vec";
import { InfinityValue, NotANumberValue } from "ts_prelude_number";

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

function CopySign(x: number, y: number): number {
    const xs: boolean = SignBit(x);
    const ys: boolean = SignBit(y);
    if (xs === ys) { return x; }
    return -x;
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

function Scalbn(x: number, n: s64): number {
    let y: number = x;
    let m: s64 = n;
    if (m > s64(1023)) {
        y = y * 8.98846567431158e+307;
        m = m - s64(1023);
        if (m > s64(1023)) {
            y = y * 8.98846567431158e+307;
            m = m - s64(1023);
            if (m > s64(1023)) { m = s64(1023); }
        }
    } else {
        if (m < s64(-1022)) {
            y = y * 2.2250738585072014e-308 * 9007199254740992.0;
            m = m + s64(969);
            if (m < s64(-1022)) {
                y = y * 2.2250738585072014e-308 * 9007199254740992.0;
                m = m + s64(969);
                if (m < s64(-1022)) { m = s64(-1022); }
            }
        }
    }
    return y * FromWords(false, (s64(1023) + m) * s64(1048576), s64(0));
}


function ReduceLog(x: number): Vec<float64> {
    const out = nativeInit<Vec<float64>>({});
    VecPush(out, 0.0);
    VecPush(out, 0.0);

    let x0: number = x;
    let k: s64 = s64(0);
    if (HighWord(x0) < s64(1048576)) {
        k = s64(-54);
        x0 = x0 * 1.80143985094819840000e+16;
    }
    const hx: s64 = HighWord(x0);
    k = k + hx / s64(1048576) - s64(1023);
    const hxf: s64 = hx % s64(1048576);
    const i: s64 = hxf + s64(614244) >= s64(1048576) ? s64(1048576) : s64(0);
    const nx: number = FromWords(false, hxf + (i === s64(1048576) ? s64(1071644672) : s64(1072693248)), LowWord(x0));
    k = k + i / s64(1048576);
    nativeSet(out, s64(0), nx);
    nativeSet(out, s64(1), Number(k));
    return out;
}

function KLog1p(f: number): number {
    const s: number = f / (2.0 + f);
    const z: number = s * s;
    const w: number = z * z;
    const t1: number = w * (3.999999999940941908e-01 + w * (2.222219843214978396e-01 + w * 1.531383769920937332e-01));
    const t2: number = z * (6.666666666666735130e-01 + w * (2.857142874366239149e-01 + w * (1.818357216161805012e-01 + w * 1.479819860511658591e-01)));
    const hfsq: number = 0.5 * f * f;
    return s * (hfsq + t2 + t1);
}

export function MathExp(x: number): number {
    const hx: s64 = HighWord(x);
    const xsb: boolean = SignBit(x);
    if (hx >= s64(1082535490)) {
        if (hx >= s64(2146435072)) {
            if (x !== x) { return x + x; }
            if (xsb) { return 0.0; }
            return x;
        }
        if (x > 7.09782712893383973096e+02) { return 1.0e+300 * 1.0e+300; }
        if (x < -7.45133219101941108420e+02) { return 9.33263618503218878990e-302 * 9.33263618503218878990e-302; }
    }
    let x0: number = x;
    let k: s64 = s64(0);
    let hi: number = 0.0;
    let lo: number = 0.0;
    if (hx > s64(1071001154)) {
        if (hx < s64(1072734898)) {
            if (x0 === 1.0) { return 2.718281828459045; }
            hi = xsb ? x0 + 6.93147180369123816490e-01 : x0 - 6.93147180369123816490e-01;
            lo = xsb ? -1.90821492927058770002e-10 : 1.90821492927058770002e-10;
            k = xsb ? s64(-1) : s64(1);
        } else {
            const half: number = xsb ? -0.5 : 0.5;
            const q: number = 1.44269504088896338700e+00 * x0 + half;
            k = s64(q);
            const t: number = Number(k);
            hi = x0 - t * 6.93147180369123816490e-01;
            lo = t * 1.90821492927058770002e-10;
        }
        x0 = hi - lo;
    } else {
        if (hx < s64(1043333120)) {
            if (1.0e+300 + x0 > 1.0) { return 1.0 + x0; }
        }
        k = s64(0);
    }
    const t2: number = x0 * x0;
    const c: number = x0 - t2 * (1.66666666666666019037e-01 + t2 * (-2.77777777770155933842e-03 + t2 * (6.61375632143793436117e-05 + t2 * (-1.65339022054652515390e-06 + t2 * 4.13813679705723846039e-08))));
    if (k === s64(0)) {
        return 1.0 - ((x0 * c) / (c - 2.0) - x0);
    }
    const y: number = 1.0 - ((lo - (x0 * c) / (2.0 - c)) - hi);
    if (k >= s64(-1021)) {
        if (k === s64(1024)) { return y * 2.0 * 8.988465674311579539e+307; }
        return y * FromWords(false, s64(1072693248) + k * s64(1048576), s64(0));
    }
    return y * FromWords(false, s64(1072693248) + (k + s64(1000)) * s64(1048576), s64(0)) * 9.33263618503218878990e-302;
}

export function MathLog(x: number): number {
    if (x !== x) { return x; }
    if (x < 0.0) { return NotANumberValue(); }
    const hx0: s64 = HighWord(x);
    const lx0: s64 = LowWord(x);
    if (hx0 < s64(1048576)) {
        if (hx0 === s64(0) && lx0 === s64(0)) { return -InfinityValue(); }
    }
    if (hx0 >= s64(2146435072)) { return x + x; }
    const rp = ReduceLog(x);
    const x1: number = nativeAt(rp, s64(0));
    const dk: number = nativeAt(rp, s64(1));
    const k: s64 = s64(dk);
    const hxf: s64 = HighWord(x1) % s64(1048576);
    const f: number = x1 - 1.0;
    if (hxf === s64(0) || hxf === s64(1048574) || hxf === s64(1048575)) {
        if (f === 0.0) {
            if (k === s64(0)) { return 0.0; }
            return dk * 6.93147180369123816490e-01 + dk * 1.90821492927058770002e-10;
        }
        const r: number = f * f * (0.5 - 0.33333333333333333 * f);
        if (k === s64(0)) { return f - r; }
        return dk * 6.93147180369123816490e-01 - ((r - dk * 1.90821492927058770002e-10) - f);
    }
    const s: number = f / (2.0 + f);
    const z: number = s * s;
    const w: number = z * z;
    const t1: number = w * (3.999999999940941908e-01 + w * (2.222219843214978396e-01 + w * 1.531383769920937332e-01));
    const t2: number = z * (6.666666666666735130e-01 + w * (2.857142874366239149e-01 + w * (1.818357216161805012e-01 + w * 1.479819860511658591e-01)));
    const ii: s64 = hxf - s64(398458);
    const j: s64 = s64(440401) - hxf;
    const big: boolean = ii >= s64(0) && j >= s64(0);
    const r2: number = t2 + t1;
    if (big) {
        const hfsq: number = 0.5 * f * f;
        if (k === s64(0)) { return f - (hfsq - s * (hfsq + r2)); }
        return dk * 6.93147180369123816490e-01 - ((hfsq - (s * (hfsq + r2) + dk * 1.90821492927058770002e-10)) - f);
    }
    if (k === s64(0)) { return f - s * (f - r2); }
    return dk * 6.93147180369123816490e-01 - ((s * (f - r2) - dk * 1.90821492927058770002e-10) - f);
}

export function MathLog1p(x: number): number {
    if (x !== x) { return x; }
    const neg: boolean = SignBit(x);
    const ax: s64 = HighWord(x);
    let k: s64 = s64(1);
    let hu: s64 = s64(0);
    let f: number = 0.0;
    let c: number = 0.0;
    if (neg || ax < s64(1071284858)) {
        if (ax >= s64(1072693248)) {
            if (x === -1.0) { return -InfinityValue(); }
            return NotANumberValue();
        }
        if (ax < s64(1042284544)) {
            if (1.80143985094819840000e+16 + x > 0.0 && ax < s64(1016070144)) { return x; }
            return x - x * x * 0.5;
        }
        if (x > 0.0 || (neg && ax <= s64(1070776004))) {
            k = s64(0);
            f = x;
            hu = s64(1);
        }
    }
    if (!neg && ax >= s64(2146435072)) { return x + x; }
    let u: number = 0.0;
    if (k !== s64(0)) {
        if (neg || ax < s64(1128267776)) {
            u = 1.0 + x;
            hu = HighWord(u);
            k = hu / s64(1048576) - s64(1023);
            c = k > s64(0) ? 1.0 - (u - x) : x - (u - 1.0);
            c = c / u;
        } else {
            u = x;
            hu = HighWord(u);
            k = hu / s64(1048576) - s64(1023);
            c = 0.0;
        }
        const huf: s64 = hu % s64(1048576);
        if (huf < s64(434334)) {
            u = FromWords(false, huf + s64(1072693248), LowWord(u));
        } else {
            k = k + s64(1);
            u = FromWords(false, huf + s64(1071644672), LowWord(u));
            hu = (s64(1048576) - huf) / s64(4);
        }
        f = u - 1.0;
    }
    const hfsq: number = 0.5 * f * f;
    if (hu === s64(0)) {
        if (f === 0.0) {
            if (k === s64(0)) { return 0.0; }
            c = c + Number(k) * 1.90821492927058770002e-10;
            return Number(k) * 6.93147180369123816490e-01 + c;
        }
        const r: number = hfsq * (1.0 - 0.66666666666666666 * f);
        if (k === s64(0)) { return f - r; }
        return Number(k) * 6.93147180369123816490e-01 - ((r - (Number(k) * 1.90821492927058770002e-10 + c)) - f);
    }
    const s: number = f / (2.0 + f);
    const z: number = s * s;
    const r2: number = z * (6.666666666666735130e-01 + z * (3.999999999940941908e-01 + z * (2.857142874366239149e-01 + z * (2.222219843214978396e-01 + z * (1.818357216161805012e-01 + z * (1.531383769920937332e-01 + z * 1.479819860511658591e-01))))));
    if (k === s64(0)) { return f - (hfsq - s * (hfsq + r2)); }
    return Number(k) * 6.93147180369123816490e-01 - ((hfsq - (s * (hfsq + r2) + (Number(k) * 1.90821492927058770002e-10 + c))) - f);
}

export function MathLog2(x: number): number {
    if (x !== x) { return x; }
    if (x < 0.0) { return NotANumberValue(); }
    const hx0: s64 = HighWord(x);
    const lx0: s64 = LowWord(x);
    if (hx0 < s64(1048576)) {
        if (hx0 === s64(0) && lx0 === s64(0)) { return -InfinityValue(); }
    }
    if (HighWord(x) >= s64(2146435072)) { return x + x; }
    if (HighWord(x) === s64(1072693248) && LowWord(x) === s64(0)) { return 0.0; }
    const rp = ReduceLog(x);
    const x1: number = nativeAt(rp, s64(0));
    const y: number = nativeAt(rp, s64(1));
    const f: number = x1 - 1.0;
    const hfsq: number = 0.5 * f * f;
    const r: number = KLog1p(f);
    let hi: number = f - hfsq;
    hi = FromWords(SignBit(hi), HighWord(hi), s64(0));
    const lo: number = (f - hi) - hfsq + r;
    let valHi: number = hi * 1.44269504072144627571e+00;
    let valLo: number = (lo + hi) * 1.67517131648865118353e-10 + lo * 1.44269504072144627571e+00;
    const w: number = y + valHi;
    valLo = valLo + ((y - w) + valHi);
    valHi = w;
    return valLo + valHi;
}

export function MathLog10(x: number): number {
    if (x !== x) { return x; }
    if (x < 0.0) { return NotANumberValue(); }
    const hx0: s64 = HighWord(x);
    const lx0: s64 = LowWord(x);
    if (hx0 < s64(1048576)) {
        if (hx0 === s64(0) && lx0 === s64(0)) { return -InfinityValue(); }
    }
    if (HighWord(x) >= s64(2146435072)) { return x + x; }
    if (HighWord(x) === s64(1072693248) && LowWord(x) === s64(0)) { return 0.0; }
    let k: s64 = s64(0);
    let x1: number = x;
    let lx: s64 = LowWord(x1);
    if (HighWord(x1) < s64(1048576)) {
        k = s64(-54);
        x1 = x1 * 1.80143985094819840000e+16;
        lx = LowWord(x1);
    }
    const hx: s64 = HighWord(x1);
    k = k + hx / s64(1048576) - s64(1023);
    const i: s64 = k < s64(0) ? s64(1) : s64(0);
    const hxf: s64 = hx % s64(1048576);
    const x2: number = FromWords(false, hxf + (s64(1072693248) - i * s64(1048576)), lx);
    const y: number = Number(k + i);
    const z: number = y * 3.69423907715893078616e-13 + 4.34294481903251816668e-01 * MathLog(x2);
    return z + y * 3.01029995663611771306e-01;
}

export function MathExpm1(x: number): number {
    const sb: boolean = SignBit(x);
    const hx: s64 = HighWord(x);
    if (hx >= s64(1078159482)) {
        if (hx >= s64(1082535490)) {
            if (hx >= s64(2146435072)) {
                if (x !== x) { return x + x; }
                if (sb) { return -1.0; }
                return x;
            }
            if (x > 7.09782712893383973096e+02) { return 1.0e+300 * 1.0e+300; }
        }
        if (sb) {
            if (x + 1.0e-300 < 0.0) { return 1.0e-300 - 1.0; }
        }
    }
    let x1: number = x;
    let k: s64 = s64(0);
    let hi: number = 0.0;
    let lo: number = 0.0;
    let c: number = 0.0;
    if (hx > s64(1071001154)) {
        if (hx < s64(1072734898)) {
            if (!sb) {
                hi = x1 - 6.93147180369123816490e-01;
                lo = 1.90821492927058770002e-10;
                k = s64(1);
            } else {
                hi = x1 + 6.93147180369123816490e-01;
                lo = -1.90821492927058770002e-10;
                k = s64(-1);
            }
        } else {
            const half2: number = sb ? -0.5 : 0.5;
            const q2: number = 1.44269504088896338700e+00 * x1 + half2;
            k = s64(q2);
            const t: number = Number(k);
            hi = x1 - t * 6.93147180369123816490e-01;
            lo = t * 1.90821492927058770002e-10;
        }
        x1 = hi - lo;
        c = (hi - x1) - lo;
    } else {
        if (hx < s64(1016070144)) {
            const t: number = 1.0e+300 + x1;
            return x1 - (t - (1.0e+300 + x1));
        }
        k = s64(0);
    }
    const hfx: number = 0.5 * x1;
    const hxs: number = x1 * hfx;
    const r1: number = 1.0 + hxs * (-3.33333333333331316428e-02 + hxs * (1.58730158725481460165e-03 + hxs * (-7.93650757867487942473e-05 + hxs * (4.00821782732936239552e-06 + hxs * -2.01099218183624371326e-07))));
    const t2: number = 3.0 - r1 * hfx;
    let e: number = hxs * ((r1 - t2) / (6.0 - x1 * t2));
    if (k === s64(0)) {
        return x1 - (x1 * e - hxs);
    }
    const twopk: number = FromWords(false, s64(1072693248) + k * s64(1048576), s64(0));
    e = x1 * (e - c) - c;
    e = e - hxs;
    if (k === s64(-1)) { return 0.5 * (x1 - e) - 0.5; }
    if (k === s64(1)) {
        if (x1 < -0.25) { return -2.0 * (e - (x1 + 0.5)); }
        return 1.0 + 2.0 * (x1 - e);
    }
    if (k <= s64(-2) || k > s64(56)) {
        let y: number = 1.0 - (e - x1);
        if (k === s64(1024)) { y = y * 2.0 * 8.98846567431158e+307; } else { y = y * twopk; }
        return y - 1.0;
    }
    let t3: number = 1.0;
    let y2: number = 0.0;
    if (k < s64(20)) {
        t3 = FromWords(false, s64(1072693248) - (s64(2097152) >> k), s64(0));
        y2 = t3 - (e - x1);
        y2 = y2 * twopk;
    } else {
        t3 = FromWords(false, (s64(1072693248) - k * s64(1048576)), s64(0));
        y2 = x1 - (e + t3);
        y2 = y2 + 1.0;
        y2 = y2 * twopk;
    }
    return y2;
}

export function MathCbrt(x: number): number {
    const sb: boolean = SignBit(x);
    const hx: s64 = HighWord(x);
    if (hx >= s64(2146435072)) { return x + x; }
    let t: number = 0.0;
    if (hx < s64(1048576)) {
        if (hx === s64(0) && LowWord(x) === s64(0)) { return x; }
        t = FromWords(false, s64(1129316352), s64(0));
        t = t * x;
        const high: s64 = HighWord(t);
        t = FromWords(sb, high / s64(3) + s64(696219795), s64(0));
    } else {
        t = FromWords(sb, hx / s64(3) + s64(715094163), s64(0));
    }
    let r: number = (t * t) * (t / x);
    t = t * ((1.87595182427177009643 + r * (-1.88497979543377169875 + r * 1.621429720105354466140)) + ((r * r) * r) * (-0.758397934778766047437 + r * 0.145996192886612446982));
    let rl: s64 = LowWord(t) + s64(2147483648);
    let rh: s64 = HighWord(t);
    if (SignBit(t)) { rh = rh + s64(2147483648); }
    if (rl >= s64(4294967296)) { rl = rl - s64(4294967296); rh = rh + s64(1); }
    rl = rl % s64(4294967296);
    rh = rh % s64(4294967296);
    rl = rl - rl % s64(1073741824);
    t = FromWords(rh >= s64(2147483648), rh % s64(2147483648), rl);
    const s: number = t * t;
    r = x / s;
    const w: number = t + t;
    r = (r - t) / (w + r);
    t = t + t * r;
    return t;
}


function AsinNum(t: number): number {
    return t * (1.66666666666666657415e-01 + t * (-3.25565818622400915405e-01 + t * (2.01212532134862925881e-01 + t * (-4.00555345006794114027e-02 + t * (7.91534994289814532176e-04 + t * 3.47933107596021167570e-05)))));
}

function AsinDen(t: number): number {
    return 1.0 + t * (-2.40339491173441421878e+00 + t * (2.02094576023350569471e+00 + t * (-6.88283971605453293030e-01 + t * 7.70381505559019352791e-02)));
}

function AtanHiAt(index: s64): number {
    if (index === s64(0)) { return 4.63647609000806093515e-01; }
    if (index === s64(1)) { return 7.85398163397448278999e-01; }
    if (index === s64(2)) { return 9.82793723247329054082e-01; }
    return 1.57079632679489655800e+00;
}

function AtanLoAt(index: s64): number {
    if (index === s64(0)) { return 2.26987774529616870924e-17; }
    if (index === s64(1)) { return 3.06161699786838301793e-17; }
    if (index === s64(2)) { return 1.39033110312309984516e-17; }
    return 6.12323399573676603587e-17;
}

function AtanPolyAt(index: s64): number {
    if (index === s64(0)) { return 3.33333333333329318027e-01; }
    if (index === s64(1)) { return -1.99999999998764832476e-01; }
    if (index === s64(2)) { return 1.42857142725034663711e-01; }
    if (index === s64(3)) { return -1.11111104054623557880e-01; }
    if (index === s64(4)) { return 9.09088713343650656196e-02; }
    if (index === s64(5)) { return -7.69187620504482999495e-02; }
    if (index === s64(6)) { return 6.66107313738753120669e-02; }
    if (index === s64(7)) { return -5.83357013379057348645e-02; }
    if (index === s64(8)) { return 4.97687799461593236017e-02; }
    if (index === s64(9)) { return -3.65315727442169155270e-02; }
    return 1.62858201153657823623e-02;
}

export function MathAtan(x: number): number {
    const neg: boolean = SignBit(x);
    const ix: s64 = HighWord(x);
    if (ix >= s64(1141899264)) {
        if (ix > s64(2146435072) || (ix === s64(2146435072) && LowWord(x) !== s64(0))) { return x + x; }
        if (neg) { return -AtanHiAt(s64(3)) - AtanLoAt(s64(3)); }
        return AtanHiAt(s64(3)) + AtanLoAt(s64(3));
    }
    let id: s64 = s64(-1);
    let xr: number = x;
    if (ix < s64(1071382528)) {
        if (ix < s64(1044381696)) {
            if (1.0e300 + xr > 1.0) { return xr; }
        }
    } else {
        xr = MathAbsolute(xr);
        if (ix < s64(1072889856)) {
            if (ix < s64(1072037888)) {
                id = s64(0);
                xr = (2.0 * xr - 1.0) / (2.0 + xr);
            } else {
                id = s64(1);
                xr = (xr - 1.0) / (xr + 1.0);
            }
        } else {
            if (ix < s64(1073971200)) {
                id = s64(2);
                xr = (xr - 1.5) / (1.0 + 1.5 * xr);
            } else {
                id = s64(3);
                xr = -1.0 / xr;
            }
        }
    }
    const z: number = xr * xr;
    const w: number = z * z;
    const s1: number = z * (AtanPolyAt(s64(0)) + w * (AtanPolyAt(s64(2)) + w * (AtanPolyAt(s64(4)) + w * (AtanPolyAt(s64(6)) + w * (AtanPolyAt(s64(8)) + w * AtanPolyAt(s64(10)))))));
    const s2: number = w * (AtanPolyAt(s64(1)) + w * (AtanPolyAt(s64(3)) + w * (AtanPolyAt(s64(5)) + w * (AtanPolyAt(s64(7)) + w * AtanPolyAt(s64(9))))));
    if (id < s64(0)) { return xr - xr * (s1 + s2); }
    const zz: number = AtanHiAt(id) - ((xr * (s1 + s2) - AtanLoAt(id)) - xr);
    if (neg) { return -zz; }
    return zz;
}

export function MathAsin(x: number): number {
    const neg: boolean = SignBit(x);
    const ix: s64 = HighWord(x);
    if (ix >= s64(1072693248)) {
        const lx: s64 = LowWord(x);
        if (ix === s64(1072693248) && lx === s64(0)) { return x * 1.57079632679489655800e+00 + x * 6.12323399573676603587e-17; }
        return NotANumberValue();
    }
    if (ix < s64(1071644672)) {
        let t: number = 0.0;
        if (ix < s64(1044381696)) {
            if (1.0e300 + x > 1.0) { return x; }
        } else {
            t = x * x;
        }
        const w: number = AsinNum(t) / AsinDen(t);
        return x + x * w;
    }
    const w0: number = 1.0 - MathAbsolute(x);
    const t0: number = w0 * 0.5;
    const s: number = Sqrt(t0);
    if (ix >= s64(1072640819)) {
        const w1: number = AsinNum(t0) / AsinDen(t0);
        const t1: number = 1.57079632679489655800e+00 - (2.0 * (s + s * w1) - 6.12323399573676603587e-17);
        if (neg) { return -t1; }
        return t1;
    }
    const w2: number = FromWords(false, HighWord(s), s64(0));
    const c: number = (t0 - w2 * w2) / (s + w2);
    const r: number = AsinNum(t0) / AsinDen(t0);
    const p2: number = 2.0 * s * r - (6.12323399573676603587e-17 - 2.0 * c);
    const q2: number = 7.85398163397448278999e-01 - 2.0 * w2;
    const t2: number = 7.85398163397448278999e-01 - (p2 - q2);
    if (neg) { return -t2; }
    return t2;
}

export function MathAcos(x: number): number {
    const neg: boolean = SignBit(x);
    const ix: s64 = HighWord(x);
    if (ix >= s64(1072693248)) {
        const lx: s64 = LowWord(x);
        if (ix === s64(1072693248) && lx === s64(0)) {
            if (neg) { return 3.14159265358979311600e+00 + 2.0 * 6.12323399573676603587e-17; }
            return 0.0;
        }
        return NotANumberValue();
    }
    if (ix < s64(1071644672)) {
        if (ix <= s64(1012924416)) { return 1.57079632679489655800e+00 + 6.12323399573676603587e-17; }
        const z: number = x * x;
        const r: number = AsinNum(z) / AsinDen(z);
        return 1.57079632679489655800e+00 - (x - (6.12323399573676603587e-17 - x * r));
    }
    if (neg) {
        const z2: number = (1.0 + x) * 0.5;
        const s2: number = Sqrt(z2);
        const r2: number = AsinNum(z2) / AsinDen(z2);
        const w: number = r2 * s2 - 6.12323399573676603587e-17;
        return 3.14159265358979311600e+00 - 2.0 * (s2 + w);
    }
    const z3: number = (1.0 - x) * 0.5;
    const s3: number = Sqrt(z3);
    const df: number = FromWords(false, HighWord(s3), s64(0));
    const c: number = (z3 - df * df) / (s3 + df);
    const r3: number = AsinNum(z3) / AsinDen(z3);
    const w3: number = r3 * s3 + c;
    return 2.0 * (df + w3);
}

export function MathAsinh(x: number): number {
    const neg: boolean = SignBit(x);
    const ix: s64 = HighWord(x);
    if (ix >= s64(2146435072)) { return x + x; }
    if (ix < s64(1043333120)) {
        if (1.0e300 + x > 1.0) { return x; }
    }
    const a: number = MathAbsolute(x);
    let w: number = 0.0;
    if (ix > s64(1102053376)) {
        w = MathLog(a) + 6.93147180559945286227e-01;
    } else {
        if (ix > s64(1073741824)) {
            w = MathLog(2.0 * a + 1.0 / (Sqrt(x * x + 1.0) + a));
        } else {
            const t: number = x * x;
            w = MathLog1p(a + t / (1.0 + Sqrt(1.0 + t)));
        }
    }
    if (neg) { return -w; }
    return w;
}

export function MathAcosh(x: number): number {
    const neg: boolean = SignBit(x);
    const ix: s64 = HighWord(x);
    if (neg || ix < s64(1072693248)) { return NotANumberValue(); }
    if (ix >= s64(1102053376)) {
        if (ix >= s64(2146435072)) { return x + x; }
        return MathLog(x) + 6.93147180559945286227e-01;
    }
    if (ix === s64(1072693248) && LowWord(x) === s64(0)) { return 0.0; }
    if (ix > s64(1073741824)) {
        const t: number = x * x;
        return MathLog(2.0 * x - 1.0 / (x + Sqrt(t - 1.0)));
    }
    const t2: number = x - 1.0;
    return MathLog1p(t2 + Sqrt(2.0 * t2 + t2 * t2));
}

export function MathAtanh(x: number): number {
    if (x !== x) { return x; }
    const neg: boolean = SignBit(x);
    const ix: s64 = HighWord(x);
    if (ix > s64(1072693248) || (ix === s64(1072693248) && LowWord(x) !== s64(0))) { return NotANumberValue(); }
    if (ix === s64(1072693248)) {
        if (neg) { return -InfinityValue(); }
        return InfinityValue();
    }
    if (ix < s64(1043333120)) {
        if (1.0e300 + x > 0.0) { return x; }
    }
    const a: number = MathAbsolute(x);
    let t: number = 0.0;
    if (ix < s64(1071644672)) {
        const t2: number = a + a;
        t = 0.5 * MathLog1p(t2 + t2 * a / (1.0 - a));
    } else {
        t = 0.5 * MathLog1p((a + a) / (1.0 - a));
    }
    if (neg) { return -t; }
    return t;
}

export function MathSinh(x: number): number {
    const neg: boolean = SignBit(x);
    const h: number = neg ? -0.5 : 0.5;
    const ax: number = MathAbsolute(x);
    if (ax < 22.0) {
        if (ax < 3.725290298461914e-9) { return x; }
        const t: number = MathExpm1(ax);
        if (ax < 1.0) { return h * (2.0 * t - t * t / (t + 1.0)); }
        return h * (t + t / (t + 1.0));
    }
    if (ax < 709.7822265625) { return h * MathExp(ax); }
    if (ax <= 710.4758600739439) {
        const w: number = MathExp(0.5 * ax);
        const t2: number = h * w;
        return t2 * w;
    }
    return x * 1.0e307;
}

export function MathCosh(x: number): number {
    const ix: s64 = HighWord(x);
    if (ix < s64(1071001155)) {
        const t: number = MathExpm1(MathAbsolute(x));
        const w: number = 1.0 + t;
        if (ix < s64(1015021568)) { return w; }
        return 1.0 + (t * t) / (w + w);
    }
    if (ix < s64(1077280768)) {
        const t2: number = MathExp(MathAbsolute(x));
        return 0.5 * t2 + 0.5 / t2;
    }
    if (ix < s64(1082535490)) { return 0.5 * MathExp(MathAbsolute(x)); }
    if (MathAbsolute(x) <= 710.4758600739439) {
        const w2: number = MathExp(0.5 * MathAbsolute(x));
        const t3: number = 0.5 * w2;
        return t3 * w2;
    }
    if (ix >= s64(2146435072)) { return x * x; }
    return 1.0e+300 * 1.0e+300;
}

export function MathTanh(x: number): number {
    const neg: boolean = SignBit(x);
    const ix: s64 = HighWord(x);
    if (ix >= s64(2146435072)) {
        if (neg) { return 1.0 / x - 1.0; }
        return 1.0 / x + 1.0;
    }
    let z: number = 0.0;
    if (ix < s64(1077280768)) {
        if (ix < s64(1043333120)) {
            if (1.0e300 + x > 1.0) { return x; }
        }
        if (ix >= s64(1072693248)) {
            const t: number = MathExpm1(2.0 * MathAbsolute(x));
            z = 1.0 - 2.0 / (t + 2.0);
        } else {
            const t2: number = MathExpm1(-2.0 * MathAbsolute(x));
            z = -t2 / (t2 + 2.0);
        }
    } else {
        z = 1.0 - 1.0e-300;
    }
    if (neg) { return -z; }
    return z;
}

export function MathAtan2(y: number, x: number): number {
    const xs: boolean = SignBit(x);
    const ys: boolean = SignBit(y);
    const ix: s64 = HighWord(x);
    const iy: s64 = HighWord(y);
    const lx: s64 = LowWord(x);
    const ly: s64 = LowWord(y);
    if (ix > s64(2146435072) || iy > s64(2146435072)) { return x + y; }
    if (!xs && ix === s64(1072693248) && lx === s64(0)) { return MathAtan(y); }
    let m: s64 = (ys ? s64(1) : s64(0)) + (xs ? s64(2) : s64(0));
    if (iy === s64(0) && ly === s64(0)) {
        if (m === s64(0) || m === s64(1)) { return y; }
        if (m === s64(2)) { return 3.14159265358979311600e+00 + 1.0e-300; }
        return -3.14159265358979311600e+00 - 1.0e-300;
    }
    if (ix === s64(0) && lx === s64(0)) {
        if (ys) { return -1.57079632679489655800e+00 - 1.0e-300; }
        return 1.57079632679489655800e+00 + 1.0e-300;
    }
    if (ix === s64(2146435072)) {
        if (iy === s64(2146435072)) {
            if (m === s64(0)) { return 7.8539816339744827900e-01 + 1.0e-300; }
            if (m === s64(1)) { return -7.8539816339744827900e-01 - 1.0e-300; }
            if (m === s64(2)) { return 3.0 * 7.8539816339744827900e-01 + 1.0e-300; }
            return -3.0 * 7.8539816339744827900e-01 - 1.0e-300;
        }
        if (m === s64(0)) { return 0.0; }
        if (m === s64(1)) { return -0.0; }
        if (m === s64(2)) { return 3.14159265358979311600e+00 + 1.0e-300; }
        return -3.14159265358979311600e+00 - 1.0e-300;
    }
    if (iy === s64(2146435072)) {
        if (ys) { return -1.57079632679489655800e+00 - 1.0e-300; }
        return 1.57079632679489655800e+00 + 1.0e-300;
    }
    const d: s64 = iy - ix;
    let k: s64 = d / s64(1048576);
    if (d < s64(0) && k * s64(1048576) !== d) { k = k - s64(1); }
    let z: number = 0.0;
    if (k > s64(60)) {
        z = 1.57079632679489655800e+00 + 0.5 * 1.2246467991473531772e-16;
        m = m % s64(2);
    } else {
        if (xs && k < s64(-60)) {
            z = 0.0;
        } else {
            z = MathAtan(MathAbsolute(y / x));
        }
    }
    if (m === s64(0)) { return z; }
    if (m === s64(1)) { return -z; }
    if (m === s64(2)) { return 3.14159265358979311600e+00 - (z - 1.2246467991473531772e-16); }
    return (z - 1.2246467991473531772e-16) - 3.14159265358979311600e+00;
}

function KernelSin(x: number, y: number, iy: s64): number {
    const ix: s64 = HighWord(x);
    if (ix < s64(1044381696)) {
        if (s64(x) === s64(0)) { return x; }
    }
    const z: number = x * x;
    const v: number = z * x;
    const r: number = 8.33333333332248946124e-03 + z * (-1.98412698298579493134e-04 + z * (2.75573137070700676789e-06 + z * (-2.50507602534068634195e-08 + z * 1.58969099521155010221e-10)));
    if (iy === s64(0)) {
        return x + v * (-1.66666666666666324348e-01 + z * r);
    }
    return x - ((z * (0.5 * y - v * r) - y) - v * -1.66666666666666324348e-01);
}

function KernelCos(x: number, y: number): number {
    const ix: s64 = HighWord(x);
    if (ix < s64(1044381696)) {
        if (s64(x) === s64(0)) { return 1.0; }
    }
    const z: number = x * x;
    const r: number = z * (4.16666666666666019037e-02 + z * (-1.38888888888741095749e-03 + z * (2.48015872894767294178e-05 + z * (-2.75573143513906633035e-07 + z * (2.08757232129817482790e-09 + z * -1.13596475577881948265e-11)))));
    if (ix < s64(1070805811)) {
        return 1.0 - (0.5 * z - (z * r - x * y));
    }
    let qx: number = 0.0;
    if (ix > s64(1072234496)) { qx = 0.28125; } else { qx = FromWords(false, ix - s64(2097152), s64(0)); }
    const iz: number = 0.5 * z - qx;
    const a: number = 1.0 - qx;
    return a - (iz - (z * r - x * y));
}

export function MathSin(x: number): number {
    const ix: s64 = HighWord(x);
    if (ix <= s64(1072243195)) { return KernelSin(x, 0.0, s64(0)); }
    if (ix >= s64(2146435072)) { return x - x; }
    const rm = RemPio2(x);
    const rn: number = nativeAt(rm, s64(0));
    const ry0: number = nativeAt(rm, s64(1));
    const ry1: number = nativeAt(rm, s64(2));
    let m: s64 = s64(rn) % s64(4);
    if (m < s64(0)) { m = m + s64(4); }
    if (m === s64(0)) { return KernelSin(ry0, ry1, s64(1)); }
    if (m === s64(1)) { return KernelCos(ry0, ry1); }
    if (m === s64(2)) { return -KernelSin(ry0, ry1, s64(1)); }
    return -KernelCos(ry0, ry1);
}

export function MathCos(x: number): number {
    const ix: s64 = HighWord(x);
    if (ix <= s64(1072243195)) { return KernelCos(x, 0.0); }
    if (ix >= s64(2146435072)) { return x - x; }
    const rm = RemPio2(x);
    const rn: number = nativeAt(rm, s64(0));
    const ry0: number = nativeAt(rm, s64(1));
    const ry1: number = nativeAt(rm, s64(2));
    let m: s64 = s64(rn) % s64(4);
    if (m < s64(0)) { m = m + s64(4); }
    if (m === s64(0)) { return KernelCos(ry0, ry1); }
    if (m === s64(1)) { return -KernelSin(ry0, ry1, s64(1)); }
    if (m === s64(2)) { return -KernelCos(ry0, ry1); }
    return KernelSin(ry0, ry1, s64(1));
}



function TwoOverPiAt(index: s64): s64 {
    if (index === s64(0)) { return s64(10680707); }
    if (index === s64(1)) { return s64(7228996); }
    if (index === s64(2)) { return s64(1387004); }
    if (index === s64(3)) { return s64(2578385); }
    if (index === s64(4)) { return s64(16069853); }
    if (index === s64(5)) { return s64(12639074); }
    if (index === s64(6)) { return s64(9804092); }
    if (index === s64(7)) { return s64(4427841); }
    if (index === s64(8)) { return s64(16666979); }
    if (index === s64(9)) { return s64(11263675); }
    if (index === s64(10)) { return s64(12935607); }
    if (index === s64(11)) { return s64(2387514); }
    if (index === s64(12)) { return s64(4345298); }
    if (index === s64(13)) { return s64(14681673); }
    if (index === s64(14)) { return s64(3074569); }
    if (index === s64(15)) { return s64(13734428); }
    if (index === s64(16)) { return s64(16653803); }
    if (index === s64(17)) { return s64(1880361); }
    if (index === s64(18)) { return s64(10960616); }
    if (index === s64(19)) { return s64(8533493); }
    if (index === s64(20)) { return s64(3062596); }
    if (index === s64(21)) { return s64(8710556); }
    if (index === s64(22)) { return s64(7349940); }
    if (index === s64(23)) { return s64(6258241); }
    if (index === s64(24)) { return s64(3772886); }
    if (index === s64(25)) { return s64(3769171); }
    if (index === s64(26)) { return s64(3798172); }
    if (index === s64(27)) { return s64(8675211); }
    if (index === s64(28)) { return s64(12450088); }
    if (index === s64(29)) { return s64(3874808); }
    if (index === s64(30)) { return s64(9961438); }
    if (index === s64(31)) { return s64(366607); }
    if (index === s64(32)) { return s64(15675153); }
    if (index === s64(33)) { return s64(9132554); }
    if (index === s64(34)) { return s64(7151469); }
    if (index === s64(35)) { return s64(3571407); }
    if (index === s64(36)) { return s64(2607881); }
    if (index === s64(37)) { return s64(12013382); }
    if (index === s64(38)) { return s64(4155038); }
    if (index === s64(39)) { return s64(6285869); }
    if (index === s64(40)) { return s64(7677882); }
    if (index === s64(41)) { return s64(13102053); }
    if (index === s64(42)) { return s64(15825725); }
    if (index === s64(43)) { return s64(473591); }
    if (index === s64(44)) { return s64(9065106); }
    if (index === s64(45)) { return s64(15363067); }
    if (index === s64(46)) { return s64(6271263); }
    if (index === s64(47)) { return s64(9264392); }
    if (index === s64(48)) { return s64(5636912); }
    if (index === s64(49)) { return s64(4652155); }
    if (index === s64(50)) { return s64(7056368); }
    if (index === s64(51)) { return s64(13614112); }
    if (index === s64(52)) { return s64(10155062); }
    if (index === s64(53)) { return s64(1944035); }
    if (index === s64(54)) { return s64(9527646); }
    if (index === s64(55)) { return s64(15080200); }
    if (index === s64(56)) { return s64(6658437); }
    if (index === s64(57)) { return s64(6231200); }
    if (index === s64(58)) { return s64(6832269); }
    if (index === s64(59)) { return s64(16767104); }
    if (index === s64(60)) { return s64(5075751); }
    if (index === s64(61)) { return s64(3212806); }
    if (index === s64(62)) { return s64(1398474); }
    if (index === s64(63)) { return s64(7579849); }
    if (index === s64(64)) { return s64(6349435); }
    if (index === s64(65)) { return s64(12618859); }
    return s64(0);
}

function Npio2HwAt(index: s64): s64 {
    if (index === s64(0)) { return s64(1073291771); }
    if (index === s64(1)) { return s64(1074340347); }
    if (index === s64(2)) { return s64(1074977148); }
    if (index === s64(3)) { return s64(1075388923); }
    if (index === s64(4)) { return s64(1075800698); }
    if (index === s64(5)) { return s64(1076025724); }
    if (index === s64(6)) { return s64(1076231611); }
    if (index === s64(7)) { return s64(1076437499); }
    if (index === s64(8)) { return s64(1076643386); }
    if (index === s64(9)) { return s64(1076849274); }
    if (index === s64(10)) { return s64(1076971356); }
    if (index === s64(11)) { return s64(1077074300); }
    if (index === s64(12)) { return s64(1077177244); }
    if (index === s64(13)) { return s64(1077280187); }
    if (index === s64(14)) { return s64(1077383131); }
    if (index === s64(15)) { return s64(1077486075); }
    if (index === s64(16)) { return s64(1077589019); }
    if (index === s64(17)) { return s64(1077691962); }
    if (index === s64(18)) { return s64(1077794906); }
    if (index === s64(19)) { return s64(1077897850); }
    if (index === s64(20)) { return s64(1077968460); }
    if (index === s64(21)) { return s64(1078019932); }
    if (index === s64(22)) { return s64(1078071404); }
    if (index === s64(23)) { return s64(1078122876); }
    if (index === s64(24)) { return s64(1078174348); }
    if (index === s64(25)) { return s64(1078225820); }
    if (index === s64(26)) { return s64(1078277292); }
    if (index === s64(27)) { return s64(1078328763); }
    if (index === s64(28)) { return s64(1078380235); }
    if (index === s64(29)) { return s64(1078431707); }
    if (index === s64(30)) { return s64(1078483179); }
    if (index === s64(31)) { return s64(1078534651); }
    return s64(0);
}

function Pio2At(index: s64): number {
    if (index === s64(0)) { return 1.57079625129699707031e+00; }
    if (index === s64(1)) { return 7.54978941586159635335e-08; }
    if (index === s64(2)) { return 5.39030252995776476554e-15; }
    if (index === s64(3)) { return 3.28200341580791294123e-22; }
    if (index === s64(4)) { return 1.27065575308067607349e-29; }
    if (index === s64(5)) { return 1.22933308981111328932e-36; }
    if (index === s64(6)) { return 2.73370053816464559624e-44; }
    if (index === s64(7)) { return 2.16741683877804819444e-51; }
    return 0.0;
}

function Pow2S64(n: s64): s64 {
    let r: s64 = s64(1);
    let i: s64 = s64(0);
    while (i < n) { r = r * s64(2); i = i + s64(1); }
    return r;
}

function KernelTan(xIn: number, yIn: number, iy: s64): number {
    const hxSign: boolean = SignBit(xIn);
    const ix: s64 = HighWord(xIn);
    let x: number = xIn;
    let y: number = yIn;
    if (ix < s64(1043333120)) {
        if (s64(x) === s64(0)) {
            const low: s64 = LowWord(x);
            if (ix === s64(0) && low === s64(0) && iy === s64(-1)) { return 1.0 / MathAbsolute(x); }
            if (iy === s64(1)) { return x; }
            const w: number = x + y;
            const z: number = FromWords(SignBit(w), HighWord(w), s64(0));
            const v: number = y - (z - x);
            const a: number = -1.0 / w;
            const t: number = FromWords(SignBit(a), HighWord(a), s64(0));
            const s: number = 1.0 + t * z;
            return t + a * (s + t * v);
        }
    }
    if (ix >= s64(1072010280)) {
        if (hxSign) { x = -x; y = -y; }
        const z0: number = 7.85398163397448278999e-01 - x;
        const w0: number = 3.06161699786838301793e-17 - y;
        x = z0 + w0;
        y = 0.0;
    }
    const z: number = x * x;
    const w: number = z * z;
    const r0: number = 1.33333333333201242699e-01 + w * (2.18694882948595424599e-02 + w * (3.59207910759131235356e-03 + w * (5.88041240820264096874e-04 + w * (7.81794442939557092300e-05 + w * -1.85586374855275456654e-05))));
    const v0: number = z * (5.39682539762260521377e-02 + w * (8.86323982359930005737e-03 + w * (1.45620945432529025516e-03 + w * (2.46463134818469906812e-04 + w * (7.14072491382608190305e-05 + w * 2.59073051863633712884e-05)))));
    const s0: number = z * x;
    let r: number = y + z * (s0 * (r0 + v0) + y);
    r = r + 3.33333333333334091986e-01 * s0;
    const w2: number = x + r;
    if (ix >= s64(1072010280)) {
        const vv: number = Number(iy);
        let coef: number = 1.0;
        if (hxSign) { coef = -1.0; }
        return coef * (vv - 2.0 * (x - (w2 * w2 / (w2 + vv) - r)));
    }
    if (iy === s64(1)) { return w2; }
    const z2: number = FromWords(SignBit(w2), HighWord(w2), s64(0));
    const v2: number = r - (z2 - x);
    const a2: number = -1.0 / w2;
    const t2: number = FromWords(SignBit(a2), HighWord(a2), s64(0));
    const s2: number = 1.0 + t2 * z2;
    return t2 + a2 * (s2 + t2 * v2);
}

function RemPio2(xIn: number): Vec<float64> {
    const out = nativeInit<Vec<float64>>({});
    VecPush(out, 0.0);
    VecPush(out, 0.0);
    VecPush(out, 0.0);

    const hxSign: boolean = SignBit(xIn);
    const ix: s64 = HighWord(xIn);
    if (ix <= s64(1072243195)) {
        nativeSet(out, s64(0), 0.0); nativeSet(out, s64(1), xIn); nativeSet(out, s64(2), 0.0);
        return out;
    }
    if (ix < s64(1073928572)) {
        let z: number = 0.0;
        let y0: number = 0.0;
        let y1: number = 0.0;
        if (!hxSign) {
            z = xIn - 1.57079632673412561417e+00;
            if (ix !== s64(1073291771)) {
                y0 = z - 6.07710050650619224932e-11;
                y1 = (z - y0) - 6.07710050650619224932e-11;
            } else {
                z = z - 6.07710050630396597660e-11;
                y0 = z - 2.02226624879595063154e-21;
                y1 = (z - y0) - 2.02226624879595063154e-21;
            }
            nativeSet(out, s64(0), 1.0); nativeSet(out, s64(1), y0); nativeSet(out, s64(2), y1);
            return out;
        }
        z = xIn + 1.57079632673412561417e+00;
        if (ix !== s64(1073291771)) {
            y0 = z + 6.07710050650619224932e-11;
            y1 = (z - y0) + 6.07710050650619224932e-11;
        } else {
            z = z + 6.07710050630396597660e-11;
            y0 = z + 2.02226624879595063154e-21;
            y1 = (z - y0) + 2.02226624879595063154e-21;
        }
        nativeSet(out, s64(0), -1.0); nativeSet(out, s64(1), y0); nativeSet(out, s64(2), y1);
        return out;
    }
    if (ix <= s64(1094263291)) {
        let t: number = MathAbsolute(xIn);
        const n: s64 = s64(t * 6.36619772367581382433e-01 + 0.5);
        const fn: number = Number(n);
        let r: number = t - fn * 1.57079632673412561417e+00;
        let w: number = fn * 6.07710050650619224932e-11;
        let y0: number = 0.0;
        if (n < s64(32) && ix !== Npio2HwAt(n - s64(1))) {
            y0 = r - w;
        } else {
            const j: s64 = ix / s64(1048576);
            y0 = r - w;
            const high: s64 = HighWord(y0);
            let i: s64 = j - high / s64(1048576);
            if (i > s64(16)) {
                t = r;
                w = fn * 6.07710050630396597660e-11;
                r = t - w;
                w = fn * 2.02226624879595063154e-21 - ((t - r) - w);
                y0 = r - w;
                const high2: s64 = HighWord(y0);
                i = j - high2 / s64(1048576);
                if (i > s64(49)) {
                    t = r;
                    w = fn * 2.02226624871116645580e-21;
                    r = t - w;
                    w = fn * 8.47842766036889956997e-32 - ((t - r) - w);
                    y0 = r - w;
                }
            }
        }
        const y1: number = (r - y0) - w;
        if (hxSign) {
            nativeSet(out, s64(0), Number(-n)); nativeSet(out, s64(1), -y0); nativeSet(out, s64(2), -y1);
            return out;
        }
        nativeSet(out, s64(0), Number(n)); nativeSet(out, s64(1), y0); nativeSet(out, s64(2), y1);
        return out;
    }
    if (ix >= s64(2146435072)) {
        const nanv: number = xIn - xIn;
        nativeSet(out, s64(0), 0.0); nativeSet(out, s64(1), nanv); nativeSet(out, s64(2), nanv);
        return out;
    }
    const low: s64 = LowWord(xIn);
    const e0: s64 = ix / s64(1048576) - s64(1046);
    let zz: number = FromWords(false, ix - e0 * s64(1048576), low);
    const tx = nativeInit<Vec<float64>>({});
    let i: s64 = s64(0);
    while (i < s64(3)) { VecPush(tx, 0.0); i = i + s64(1); }
    i = s64(0);
    while (i < s64(2)) {
        const tv: number = Number(s64(zz));
        nativeSet(tx, i, tv);
        zz = (zz - tv) * 1.67772160000000000000e+07;
        i = i + s64(1);
    }
    nativeSet(tx, s64(2), zz);
    let nx: s64 = s64(3);
    while (nativeAt(tx, nx - s64(1)) === 0.0) { nx = nx - s64(1); }
    const kr = KernelRemPio2(tx, e0, nx);
    if (hxSign) {
        nativeSet(kr, s64(0), -nativeAt(kr, s64(0)));
        nativeSet(kr, s64(1), -nativeAt(kr, s64(1)));
        nativeSet(kr, s64(2), -nativeAt(kr, s64(2)));
    }
    return kr;
}

function KernelRemPio2(xv: Vec<float64>, e0: s64, nx: s64): Vec<float64> {
    const out = nativeInit<Vec<float64>>({});
    VecPush(out, 0.0);
    VecPush(out, 0.0);
    VecPush(out, 0.0);

    const jk: s64 = s64(4);
    const jp: s64 = s64(4);
    const jx: s64 = nx - s64(1);
    let jv: s64 = (e0 - s64(3)) / s64(24);
    if (jv < s64(0)) { jv = s64(0); }
    let q0: s64 = e0 - s64(24) * (jv + s64(1));
    const f = nativeInit<Vec<float64>>({});
    const q = nativeInit<Vec<float64>>({});
    const fq = nativeInit<Vec<float64>>({});
    const iq = nativeInit<Vec<s64>>({});
    let i: s64 = s64(0);
    while (i < s64(32)) {
        VecPush(f, 0.0);
        VecPush(q, 0.0);
        VecPush(fq, 0.0);
        VecPush(iq, s64(0));
        i = i + s64(1);
    }
    let j: s64 = jv - jx;
    const m: s64 = jx + jk;
    i = s64(0);
    while (i <= m) {
        let fv: number = 0.0;
        if (j >= s64(0)) { fv = Number(TwoOverPiAt(j)); }
        nativeSet(f, i, fv);
        i = i + s64(1);
        j = j + s64(1);
    }
    i = s64(0);
    while (i <= jk) {
        j = s64(0);
        let fw: number = 0.0;
        while (j <= jx) {
            fw = fw + nativeAt(xv, j) * nativeAt(f, jx + i - j);
            j = j + s64(1);
        }
        nativeSet(q, i, fw);
        i = i + s64(1);
    }
    let jz: s64 = jk;
    let n: s64 = s64(0);
    let ih: s64 = s64(0);
    let z: number = 0.0;
    let done: boolean = false;
    while (!done) {
        i = s64(0);
        j = jz;
        z = nativeAt(q, jz);
        while (j > s64(0)) {
            const fwi: number = Number(s64(5.96046447753906250000e-08 * z));
            nativeSet(iq, i, s64(z - 1.67772160000000000000e+07 * fwi));
            z = nativeAt(q, j - s64(1)) + fwi;
            i = i + s64(1);
            j = j - s64(1);
        }
        z = Scalbn(z, q0);
        z = z - 8.0 * MathFloor(z * 0.125);
        n = s64(z);
        z = z - Number(n);
        ih = s64(0);
        if (q0 > s64(0)) {
            const iv: s64 = nativeAt(iq, jz - s64(1)) / Pow2S64(s64(24) - q0);
            n = n + iv;
            nativeSet(iq, jz - s64(1), nativeAt(iq, jz - s64(1)) - iv * Pow2S64(s64(24) - q0));
            ih = nativeAt(iq, jz - s64(1)) / Pow2S64(s64(23) - q0);
        } else {
            if (q0 === s64(0)) {
                ih = nativeAt(iq, jz - s64(1)) / s64(8388608);
            } else {
                if (z >= 0.5) { ih = s64(2); }
            }
        }
        if (ih > s64(0)) {
            n = n + s64(1);
            let carry: s64 = s64(0);
            i = s64(0);
            while (i < jz) {
                const jj: s64 = nativeAt(iq, i);
                if (carry === s64(0)) {
                    if (jj !== s64(0)) {
                        carry = s64(1);
                        nativeSet(iq, i, s64(16777216) - jj);
                    }
                } else {
                    nativeSet(iq, i, s64(16777215) - jj);
                }
                i = i + s64(1);
            }
            if (q0 === s64(1)) { nativeSet(iq, jz - s64(1), nativeAt(iq, jz - s64(1)) % s64(8388608)); }
            if (q0 === s64(2)) { nativeSet(iq, jz - s64(1), nativeAt(iq, jz - s64(1)) % s64(4194304)); }
            if (ih === s64(2)) {
                z = 1.0 - z;
                if (carry !== s64(0)) { z = z - Scalbn(1.0, q0); }
            }
        }
        if (z === 0.0) {
            let anyNz: boolean = false;
            i = jz - s64(1);
            while (i >= jk) {
                if (nativeAt(iq, i) !== s64(0)) { anyNz = true; }
                i = i - s64(1);
            }
            if (!anyNz) {
                let k: s64 = s64(1);
                while (jk >= k && nativeAt(iq, jk - k) === s64(0)) { k = k + s64(1); }
                i = jz + s64(1);
                while (i <= jz + k) {
                    nativeSet(f, jx + i, Number(TwoOverPiAt(jv + i)));
                    j = s64(0);
                    let fw2: number = 0.0;
                    while (j <= jx) {
                        fw2 = fw2 + nativeAt(xv, j) * nativeAt(f, jx + i - j);
                        j = j + s64(1);
                    }
                    nativeSet(q, i, fw2);
                    i = i + s64(1);
                }
                jz = jz + k;
            } else {
                done = true;
            }
        } else {
            done = true;
        }
    }
    if (z === 0.0) {
        jz = jz - s64(1);
        q0 = q0 - s64(24);
        while (nativeAt(iq, jz) === s64(0)) {
            jz = jz - s64(1);
            q0 = q0 - s64(24);
        }
    } else {
        z = Scalbn(z, -q0);
        if (z >= 1.67772160000000000000e+07) {
            const fw3: number = Number(s64(5.96046447753906250000e-08 * z));
            nativeSet(iq, jz, s64(z - 1.67772160000000000000e+07 * fw3));
            jz = jz + s64(1);
            q0 = q0 + s64(24);
            nativeSet(iq, jz, s64(fw3));
        } else {
            nativeSet(iq, jz, s64(z));
        }
    }
    let fwq: number = Scalbn(1.0, q0);
    i = jz;
    while (i >= s64(0)) {
        nativeSet(q, i, fwq * Number(nativeAt(iq, i)));
        fwq = fwq * 5.96046447753906250000e-08;
        i = i - s64(1);
    }
    i = jz;
    while (i >= s64(0)) {
        let fwf: number = 0.0;
        let k2: s64 = s64(0);
        while (k2 <= jp && k2 <= jz - i) {
            fwf = fwf + Pio2At(k2) * nativeAt(q, i + k2);
            k2 = k2 + s64(1);
        }
        nativeSet(fq, jz - i, fwf);
        i = i - s64(1);
    }
    let fwy: number = 0.0;
    i = jz;
    while (i >= s64(0)) {
        fwy = fwy + nativeAt(fq, i);
        i = i - s64(1);
    }
    let y0: number = 0.0;
    if (ih === s64(0)) { y0 = fwy; } else { y0 = -fwy; }
    fwy = nativeAt(fq, s64(0)) - fwy;
    i = s64(1);
    while (i <= jz) {
        fwy = fwy + nativeAt(fq, i);
        i = i + s64(1);
    }
    let y1: number = 0.0;
    if (ih === s64(0)) { y1 = fwy; } else { y1 = -fwy; }
    nativeSet(out, s64(0), Number(n % s64(8))); nativeSet(out, s64(1), y0); nativeSet(out, s64(2), y1);
    return out;
}

export function MathTan(x: number): number {
    const ix: s64 = HighWord(x);
    if (ix <= s64(1072243195)) { return KernelTan(x, 0.0, s64(1)); }
    if (ix >= s64(2146435072)) { return x - x; }
    const rm = RemPio2(x);
    const rn: number = nativeAt(rm, s64(0));
    const ry0: number = nativeAt(rm, s64(1));
    const ry1: number = nativeAt(rm, s64(2));
    const n: s64 = s64(rn);
    let odd: s64 = n % s64(2);
    if (odd < s64(0)) { odd = odd + s64(2); }
    return KernelTan(ry0, ry1, s64(1) - odd * s64(2));
}

export function MathAbs(value: number): number {
    if (value < 0.0) { return -value; }
    if (value === 0.0) { return 0.0; }
    return value;
}

export function MathCeil(value: number): number {
    if (value !== value || value === InfinityValue() || value === -InfinityValue() || value === 0.0) { return value; }
    if (value > 0.0 && value < 1.0) { return 1.0; }
    if (value >= 9007199254740992.0 || value <= -9007199254740992.0) { return value; }
    const truncated: number = MathTrunc(value);
    if (truncated < value) { return truncated + 1.0; }
    return truncated;
}

export function MathFloor(value: number): number {
    if (value !== value || value === InfinityValue() || value === -InfinityValue() || value === 0.0) { return value; }
    if (value >= 9007199254740992.0 || value <= -9007199254740992.0) { return value; }
    const truncated: number = MathTrunc(value);
    if (truncated > value) { return truncated - 1.0; }
    return truncated;
}

export function MathRound(value: number): number {
    if (value !== value || value === InfinityValue() || value === -InfinityValue() || value === 0.0) { return value; }
    const lower: number = MathFloor(value);
    const frac: number = value - lower;
    let result: number = lower;
    if (frac >= 0.5) { result = lower + 1.0; }
    if (result === 0.0 && value < 0.0) { return -0.0; }
    return result;
}

export function MathSign(value: number): number {
    if (value !== value) { return NotANumberValue(); }
    if (value > 0.0) { return 1.0; }
    if (value < 0.0) { return -1.0; }
    return value;
}

export function MathTrunc(value: number): number {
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

export function MathSqrt(value: number): number { return Sqrt(value); }

export function MathFround(value: number): number {
    return Number(float32(value));
}

function WordPow2(n: s64): s64 {
    let r: s64 = s64(1);
    let i: s64 = s64(0);
    while (i < n) { r = r * s64(2); i = i + s64(1); }
    return r;
}

function Pow2Int(n: s64): number {
    let r: number = 1.0;
    let i: s64 = s64(0);
    while (i < n) { r = r * 2.0; i = i + s64(1); }
    return r;
}

function HighWordSigned(v: number): s64 {
    const m: s64 = HighWord(v);
    if (SignBit(v)) { return m - s64(2147483648); }
    return m;
}

export function MathPow(x: number, y: number): number {
    const xs: boolean = SignBit(x);
    const ys: boolean = SignBit(y);
    const ix: s64 = HighWord(x);
    const iy: s64 = HighWord(y);
    const lx: s64 = LowWord(x);
    const ly: s64 = LowWord(y);
    if (iy === s64(0) && ly === s64(0)) { return 1.0; }
    if (ix > s64(2146435072) || iy > s64(2146435072)) { return x + y; }
    let yisint: s64 = s64(0);
    if (xs) {
        if (iy >= s64(1128267776)) {
            yisint = s64(2);
        } else {
            if (iy >= s64(1072693248)) {
                const kk: s64 = iy / s64(1048576) - s64(1023);
                if (kk > s64(20)) {
                    const sh: s64 = s64(52) - kk;
                    const p2: s64 = WordPow2(sh);
                    const jj: s64 = ly / p2;
                    if (jj * p2 === ly) { yisint = s64(2) - (jj % s64(2)); }
                } else {
                    if (ly === s64(0)) {
                        const p2: s64 = WordPow2(s64(20) - kk);
                        const jj: s64 = iy / p2;
                        if (jj * p2 === iy) { yisint = s64(2) - (jj % s64(2)); }
                    }
                }
            }
        }
    }
    if (ly === s64(0)) {
        if (iy === s64(2146435072)) {
            if (ix === s64(1072693248) && lx === s64(0)) { return y - y; }
            if (ix >= s64(1072693248)) {
                if (ys) { return 0.0; }
                return y;
            }
            if (ys) { return -y; }
            return 0.0;
        }
        if (iy === s64(1072693248)) {
            if (ys) { return 1.0 / x; }
            return x;
        }
        if (!ys && iy === s64(1073741824)) { return x * x; }
        if (!ys && iy === s64(1071644672)) {
            if (!xs) { return Sqrt(x); }
        }
    }
    if (lx === s64(0)) {
        if (ix === s64(2146435072) || ix === s64(0) || ix === s64(1072693248)) {
            let z0: number = MathAbsolute(x);
            if (ys) { z0 = 1.0 / z0; }
            if (xs) {
                if (ix === s64(1072693248) && yisint === s64(0)) { return NotANumberValue(); }
                if (yisint === s64(1)) { z0 = -z0; }
            }
            return z0;
        }
    }
    const n0: s64 = xs ? s64(0) : s64(1);
    if (n0 === s64(0) && yisint === s64(0)) { return NotANumberValue(); }
    let s: number = 1.0;
    if (n0 === s64(0) && yisint === s64(1)) { s = -1.0; }
    let t1: number = 0.0;
    let t2: number = 0.0;
    if (iy > s64(1105199104)) {
        if (iy > s64(1139802112)) {
            if (ix <= s64(1072693247)) {
                if (ys) { return 1.0e300 * 1.0e300; }
                return 1.0e-300 * 1.0e-300;
            }
            if (ix >= s64(1072693248)) {
                if (ys) { return 1.0e-300 * 1.0e-300; }
                return 1.0e300 * 1.0e300;
            }
        }
        if (ix < s64(1072693247)) {
            if (ys) { return s * 1.0e300 * 1.0e300; }
            return s * 1.0e-300 * 1.0e-300;
        }
        if (ix > s64(1072693248)) {
            if (ys) { return s * 1.0e-300 * 1.0e-300; }
            return s * 1.0e300 * 1.0e300;
        }
        const tt: number = MathAbsolute(x) - 1.0;
        const ww: number = (tt * tt) * (0.5 - tt * (0.3333333333333333333333 - tt * 0.25));
        const uu: number = 1.44269502162933349609e+00 * tt;
        const vv: number = tt * 1.92596299112661746887e-08 - ww * 1.44269504088896338700e+00;
        const t12: number = uu + vv;
        t1 = FromWords(SignBit(t12), HighWord(t12), s64(0));
        t2 = vv - (t1 - uu);
    } else {
        let ax: number = MathAbsolute(x);
        let n2: s64 = s64(0);
        if (ix < s64(1048576)) {
            ax = ax * 9007199254740992.0;
            n2 = n2 - s64(53);
        }
        const ix1: s64 = HighWord(ax);
        n2 = n2 + ix1 / s64(1048576) - s64(1023);
        const j1: s64 = ix1 % s64(1048576);
        let ix3: s64 = j1 + s64(1072693248);
        let kk: s64 = s64(0);
        if (j1 > s64(235662)) {
            if (j1 < s64(767610)) {
                kk = s64(1);
            } else {
                kk = s64(0);
                n2 = n2 + s64(1);
                ix3 = ix3 - s64(1048576);
            }
        }
        ax = FromWords(false, ix3, LowWord(ax));
        const bp: number = kk === s64(1) ? 1.5 : 1.0;
        const u1: number = ax - bp;
        const v1: number = 1.0 / (ax + bp);
        const ss: number = u1 * v1;
        const sH: number = FromWords(SignBit(ss), HighWord(ss), s64(0));
        const tHi: s64 = ix3 / s64(2) + s64(536870912) + s64(524288) + kk * s64(262144);
        const tH: number = FromWords(false, tHi, s64(0));
        const tL: number = ax - (tH - bp);
        const sL: number = v1 * ((u1 - sH * tH) - sH * tL);
        let s2: number = ss * ss;
        let r: number = s2 * s2 * (5.99999999999994648725e-01 + s2 * (4.28571428578550184252e-01 + s2 * (3.33333329818377432918e-01 + s2 * (2.72728123808534006489e-01 + s2 * (2.30660745775561754067e-01 + s2 * 2.06975017800338417784e-01)))));
        r = r + sL * (sH + ss);
        s2 = sH * sH;
        let tH2: number = 3.0 + s2 + r;
        tH2 = FromWords(SignBit(tH2), HighWord(tH2), s64(0));
        const tL2: number = r - ((tH2 - 3.0) - s2);
        const u2: number = sH * tH2;
        const v2: number = sL * tH2 + tL2 * ss;
        let pH: number = u2 + v2;
        pH = FromWords(SignBit(pH), HighWord(pH), s64(0));
        const pL: number = v2 - (pH - u2);
        const zH: number = 9.61796700954437255859e-01 * pH;
        const dpH: number = kk === s64(1) ? 5.84962487220764160156e-01 : 0.0;
        const dpL: number = kk === s64(1) ? 1.35003920212974897128e-08 : 0.0;
        const zL: number = -7.02846165095275826516e-09 * pH + pL * 9.61796693925975554329e-01 + dpL;
        const tv: number = Number(n2);
        let t13: number = ((zH + zL) + dpH) + tv;
        t13 = FromWords(SignBit(t13), HighWord(t13), s64(0));
        t1 = t13;
        t2 = zL - (((t13 - tv) - dpH) - zH);
    }
    const y1: number = FromWords(SignBit(y), HighWord(y), s64(0));
    const pL2: number = (y - y1) * t1 + y * t2;
    let pH2: number = y1 * t1;
    const z: number = pL2 + pH2;
    const zSign: boolean = SignBit(z);
    const jz: s64 = HighWord(z);
    const iz: s64 = LowWord(z);
    if (!zSign && jz >= s64(1083179008)) {
        if (jz !== s64(1083179008) || iz !== s64(0)) { return s * 1.0e300 * 1.0e300; }
        if (pL2 + 8.0085662595372944372e-0017 > z - pH2) { return s * 1.0e300 * 1.0e300; }
    } else {
        if (jz >= s64(1083231232)) {
            if (jz !== s64(1083231232) || iz !== s64(0)) { return s * 1.0e-300 * 1.0e-300; }
            if (pL2 <= z - pH2) { return s * 1.0e-300 * 1.0e-300; }
        }
    }
    const mag: s64 = jz;
    const kz: s64 = mag / s64(1048576) - s64(1023);
    let nAdj: s64 = s64(0);
    if (mag > s64(1071644672)) {
        const delta: s64 = s64(1048576) / WordPow2(kz + s64(1));
        const nBits: s64 = (zSign ? mag + s64(2147483648) : mag) + delta;
        const nMag: s64 = nBits % s64(2147483648);
        const kNew: s64 = nMag / s64(1048576) - s64(1023);
        const step: s64 = WordPow2(s64(20) - kNew);
        const clearedBits: s64 = nBits - nBits % step;
        const tExp: number = FromWords(clearedBits >= s64(2147483648), clearedBits % s64(2147483648), s64(0));
        const nPos: s64 = (nBits % s64(1048576) + s64(1048576)) / step;
        nAdj = zSign ? -nPos : nPos;
        pH2 = pH2 - tExp;
    }
    let tt2: number = pL2 + pH2;
    tt2 = FromWords(SignBit(tt2), HighWord(tt2), s64(0));
    const uu2: number = tt2 * 6.93147182464599609375e-01;
    const vv2: number = (pL2 - (tt2 - pH2)) * 6.93147180559945286227e-01 + tt2 * -1.90465429995776804525e-09;
    const z2: number = uu2 + vv2;
    const w2: number = vv2 - (z2 - uu2);
    const tq: number = z2 * z2;
    const tq1: number = z2 - tq * (1.66666666666666019037e-01 + tq * (-2.77777777770155933842e-03 + tq * (6.61375632143793436117e-05 + tq * (-1.65339022054652515390e-06 + tq * 4.13813679705723846039e-08))));
    const rr: number = (z2 * tq1) / ((tq1 - 2.0) - (w2 + z2 * w2));
    const zr: number = 1.0 - (rr - z2);
    const jr: s64 = HighWord(zr);
    let shift: s64 = nAdj * s64(1048576);
    shift = ((shift % s64(4294967296)) + s64(4294967296)) % s64(4294967296);
    const jNewBits: s64 = (jr + shift) % s64(4294967296);
    const jNewSigned: s64 = jNewBits >= s64(2147483648) ? jNewBits - s64(4294967296) : jNewBits;
    let zz: number = 0.0;
    if (jNewSigned / s64(1048576) <= s64(0)) {
        zz = Scalbn(zr, nAdj);
    } else {
        zz = FromWords(jNewBits >= s64(2147483648), jNewBits % s64(2147483648), LowWord(zr));
    }
    return s * zz;
}

export function MathClz32(value: number): number {
    let t: number = value;
    if (t !== t) { t = 0.0; }
    if (t === InfinityValue() || t === -InfinityValue()) { t = 0.0; }
    let word: number = 0.0;
    if (t >= 9007199254740992.0 || t <= -9007199254740992.0) {
        const a: number = MathAbsolute(t);
        const mp = MagParts(a);
        const f0: number = nativeAt(mp, s64(0));
        const e0: number = nativeAt(mp, s64(1));
        const m: s64 = s64(f0 * 4503599627370496.0);
        const shift: s64 = s64(e0) - s64(52);
        let mod: number = 0.0;
        if (shift < s64(32)) {
            const lowPart: s64 = m % WordPow2(s64(32) - shift);
            mod = Number(lowPart * WordPow2(shift));
        }
        word = mod;
        if (t < 0.0 && mod !== 0.0) { word = 4294967296.0 - mod; }
    } else {
        const w: s64 = s64(t);
        let m32: s64 = w % s64(4294967296);
        if (m32 < s64(0)) { m32 = m32 + s64(4294967296); }
        word = Number(m32);
    }
    if (word === 0.0) { return 32.0; }
    let n: number = 0.0;
    let v2: number = word;
    while (v2 < 2147483648.0) { v2 = v2 * 2.0; n = n + 1.0; }
    return n;
}
