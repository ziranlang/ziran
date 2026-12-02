export function StringLength(text: string): number {
    let total = 0.0;
    let i = 0.0;
    while (i < text.length) {
        const b: number = text.charCodeAt(i);
        if (b < 128) { total += 1.0; i += 1.0; continue; }
        if (b >= 240) { total += 2.0; i += 4.0; continue; }
        if (b >= 224) { total += 1.0; i += 3.0; continue; }
        total += 1.0; i += 2.0;
    }
    return total;
}
