import { InfinityValue, NumberToString } from "ts_prelude_number";
import { Vec } from "std/vec";

export function JSONStringifyString(value: string): string {
    const out = nativeInit<Vec<u8>>({});
    VecPush(out, u8(34));
    let i: s64 = s64(0);
    while (i < s64(value.length)) {
        const bn: number = value.charCodeAt(Number(i));
        if (bn === 34 || bn === 92) {
            VecPush(out, u8(92));
            VecPush(out, u8(bn));
        } else if (bn < 32) {
            if (bn === 8) { VecPush(out, u8(92)); VecPush(out, u8(98)); }
            else if (bn === 9) { VecPush(out, u8(92)); VecPush(out, u8(116)); }
            else if (bn === 10) { VecPush(out, u8(92)); VecPush(out, u8(110)); }
            else if (bn === 12) { VecPush(out, u8(92)); VecPush(out, u8(102)); }
            else if (bn === 13) { VecPush(out, u8(92)); VecPush(out, u8(114)); }
            else {
                VecPush(out, u8(92));
                VecPush(out, u8(117));
                VecPush(out, u8(48));
                VecPush(out, u8(48));
                const hi: number = bn >= 16 ? 1 : 0;
                const lo: number = bn >= 16 ? bn - 16 : bn;
                VecPush(out, hi < 10 ? u8(48 + hi) : u8(87 + hi));
                VecPush(out, lo < 10 ? u8(48 + lo) : u8(87 + lo));
            }
        } else if (bn === 237 && i + s64(2) < s64(value.length)) {
            const b1: number = value.charCodeAt(Number(i) + 1);
            const b2: number = value.charCodeAt(Number(i) + 2);
            if (b1 >= 160 && b1 <= 191 && b2 >= 128 && b2 <= 191) {
                const unit: number = (bn - 224) * 4096 + (b1 - 128) * 64 + (b2 - 128);
                const top: number = unit < 56320 ? 13 : 14;
                const rest1: number = unit - top * 4096;
                const d2: number = Number(s64(rest1 / 256));
                const rest2: number = rest1 - d2 * 256;
                const d3: number = Number(s64(rest2 / 16));
                const d4: number = rest2 - d3 * 16;
                VecPush(out, u8(92));
                VecPush(out, u8(117));
                VecPush(out, top < 10 ? u8(48 + top) : u8(87 + top));
                VecPush(out, d2 < 10 ? u8(48 + d2) : u8(87 + d2));
                VecPush(out, d3 < 10 ? u8(48 + d3) : u8(87 + d3));
                VecPush(out, d4 < 10 ? u8(48 + d4) : u8(87 + d4));
                i += s64(2);
            } else {
                VecPush(out, u8(bn));
            }
        } else {
            VecPush(out, u8(bn));
        }
        i += s64(1);
    }
    VecPush(out, u8(34));
    return BuilderFinish(out);
}

export function JSONStringifyNumber(value: number): string {
    if (value !== value) { return "null"; }
    if (value === InfinityValue() || value === -InfinityValue()) { return "null"; }
    return NumberToString(value, 10);
}

export function JSONStringifyBoolean(value: boolean): string {
    if (value) { return "true"; }
    return "false";
}