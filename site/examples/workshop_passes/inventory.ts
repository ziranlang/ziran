export interface Passes {
    available: s32;
    reserved: s32;
}

export interface Receipt {
    accepted: boolean;
    passes: Passes;
}

let inventory: Passes = {available: 8n, reserved: 0n};

export function ReadPasses(): Passes {
    return inventory;
}

export function Reserve(quantity: s32): Receipt {
    if (quantity <= 0n || quantity > inventory.available) {
        return {accepted: false, passes: inventory};
    }
    inventory = {
        available: inventory.available - quantity,
        reserved: inventory.reserved + quantity,
    };
    return {accepted: true, passes: inventory};
}

export function Release(quantity: s32): Receipt {
    if (quantity <= 0n || quantity > inventory.reserved) {
        return {accepted: false, passes: inventory};
    }
    inventory = {
        available: inventory.available + quantity,
        reserved: inventory.reserved - quantity,
    };
    return {accepted: true, passes: inventory};
}
