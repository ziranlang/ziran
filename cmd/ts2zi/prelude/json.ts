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