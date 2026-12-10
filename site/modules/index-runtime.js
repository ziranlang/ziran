import { decode, OP } from "./index-format.js";
import { imagePainter } from "./index-images.js";
import { dialogHost } from "./index-dialog.js";
import { popoverHost } from "./index-popover.js";
import { frameHost } from "./index-frames.js";
import { threeHost } from "./index-three.js";
export class Runtime {
    program;
    globals;
    numbers = new WeakMap();
    depth = 0;
    initialized = false;
    builtins = [];
    styles = [];
    resources = [];
    root;
    callService;
    callValueService;
    native;
    image;
    viewport;
    bounds;
    focus;
    write;
    now;
    readData;
    writeData;
    constructor(program, host = {}) {
        this.program = program;
        // Decode immutable numeric instructions once, outside the execution loop.
        const bits = new DataView(new ArrayBuffer(8));
        for (const fn of program.functions) {
            for (const code of fn.code) {
                if (code[0] === OP.NUMBER) {
                    bits.setUint32(0, code[2], true);
                    bits.setUint32(4, code[3], true);
                    this.numbers.set(code, bits.getFloat64(0, true));
                }
            }
        }
        this.callService = host.callService;
        this.callValueService = host.callValueService;
        this.native = host.native;
        this.image = host.image;
        this.globals = program.modules.map((m) => Array(m.slots));
        this.depth = 0;
        this.write = host.write ?? ((text) => console.log(text));
        this.now = host.now ?? (() => Date.now() / 1000);
        this.readData =
            host.readData ??
                ((namespace, key, initial) => {
                    if (typeof localStorage === "undefined") {
                        throw Error("data host is unavailable");
                    }
                    const raw = localStorage.getItem(`ziran:${namespace}:main:${key}`);
                    if (raw === null) {
                        return initial;
                    }
                    const value = JSON.parse(raw);
                    if (typeof value !== typeof initial) {
                        throw Error(`wrong data type for ${key}`);
                    }
                    return value;
                });
        this.writeData =
            host.writeData ??
                ((namespace, key, value) => {
                    if (typeof localStorage === "undefined") {
                        throw Error("data host is unavailable");
                    }
                    localStorage.setItem(`ziran:${namespace}:main:${key}`, JSON.stringify(value));
                });
    }
    createChild(bytes, host) {
        return new Runtime(decode(bytes), host);
    }
    builtin(id) {
        if (!Number.isInteger(id) || id < 0 || id >= 52 || id === 23 || id === 24) {
            throw Error("invalid builtin");
        }
        if (this.builtins[id]) {
            return this.builtins[id];
        }
        const fn = (...args) => {
            switch (id) {
                case 0:
                    this.write(args.map(primitiveText).join(" "));
                    return;
                case 1:
                    if (args.length !== 1) {
                        throw Error("signal needs one argument");
                    }
                    return { value: args[0] };
                case 2:
                    if (args.length !== 1) {
                        throw Error("String needs one argument");
                    }
                    return primitiveText(args[0]);
                case 3:
                    if (args.length) {
                        throw Error("today takes no arguments");
                    }
                    return Math.floor(this.now() / 86400);
                case 4:
                    if (args.length !== 3) {
                        throw Error("invalid JSX call");
                    }
                    return { tag: args[0], props: args[1], children: args[2] };
                case 12:
                case 13:
                    if (args.length !== 3 ||
                        typeof args[0] !== "string" ||
                        typeof args[1] !== "string" ||
                        !["string", "number"].includes(typeof args[2])) {
                        throw Error("data access requires a namespace, key and scalar value");
                    }
                    const validateNumber = (value) => {
                        if (typeof value === "number" &&
                            (!Number.isInteger(value) || value < -2147483648 || value > 2147483647)) {
                            throw Error("stored number must be a signed 32-bit integer");
                        }
                    };
                    validateNumber(args[2]);
                    if (id === 12) {
                        const value = this.readData(args[0], args[1], args[2]);
                        if (typeof value !== typeof args[2]) {
                            throw Error("data host returned the wrong type");
                        }
                        validateNumber(value);
                        return value;
                    }
                    this.writeData(args[0], args[1], args[2]);
                    return;
                case 14:
                    if (args.length !== 1 || typeof args[0] !== "string") {
                        throw Error("invalid stylesheet");
                    }
                    this.styles.push(args[0]);
                    return;
                case 15:
                case 17: {
                    if (args.length !== 1 || typeof args[0] !== "string") {
                        throw Error("JSON parsing requires a string");
                    }
                    try {
                        const value = jsonValue(JSON.parse(args[0]));
                        return id === 17 ? { ok: true, value, error: "" } : value;
                    }
                    catch (error) {
                        if (id !== 17) {
                            throw error;
                        }
                        return { ok: false, value: undefined, error: String(error.message) };
                    }
                }
                case 16:
                    if (args.length !== 1) {
                        throw Error("JSON.stringify requires one argument");
                    }
                    jsonDepth(args[0]);
                    return JSON.stringify(args[0]);
                case 18:
                    if (args.length) {
                        throw Error("Date.now takes no arguments");
                    }
                    return Math.floor(this.now() * 1000);
                case 19:
                    if (args.length !== 1) {
                        throw Error("typeof requires one value");
                    }
                    return typeof args[0];
                case 20:
                    if (args.length !== 1) {
                        throw Error("Array.isArray requires one argument");
                    }
                    return Array.isArray(args[0]);
                case 21:
                    if (args.length !== 1 ||
                        args[0] === null ||
                        typeof args[0] !== "object" ||
                        Array.isArray(args[0])) {
                        throw Error("Object.keys requires a record object");
                    }
                    return Object.keys(args[0]);
                case 22:
                    if (args.some((value) => typeof value !== "number")) {
                        throw Error("String.fromCharCode requires numbers");
                    }
                    return String.fromCharCode(...args);
                case 25: {
                    if (args.length !== 1 ||
                        typeof args[0] !== "number" ||
                        !Number.isFinite(args[0]) ||
                        Math.abs(args[0]) > 8640000000000) {
                        throw Error("localTime requires a valid epoch timestamp in seconds");
                    }
                    const date = new Date(Math.floor(args[0]) * 1000);
                    return {
                        year: date.getFullYear(),
                        month: date.getMonth() + 1,
                        day: date.getDate(),
                        hour: date.getHours(),
                        minute: date.getMinutes(),
                        second: date.getSeconds(),
                        offset: date.getTimezoneOffset()
                    };
                }
                case 26: {
                    if (args.length) {
                        throw Error("randomId takes no arguments");
                    }
                    const bytes = crypto.getRandomValues(new Uint8Array(16));
                    return Array.from(bytes, (value) => value.toString(16).padStart(2, "0")).join("");
                }
                case 50:
                case 51:
                    if (args.length) {
                        throw Error("window close takes no arguments");
                    }
                    return false;
                case 48:
                    if (args.length) {
                        throw Error("monitorBounds takes no arguments");
                    }
                    return undefined;
                case 49:
                    if (args.length !== 4 ||
                        args.some((v, i) => !Number.isInteger(v) ||
                            v < -32768 ||
                            v > (i < 2 ? 32767 : 65535) ||
                            (i >= 2 && v <= 0))) {
                        throw Error("setWindowBounds requires valid integer desktop bounds");
                    }
                    return false;
                case 27:
                    if (args.length) {
                        throw Error("viewport takes no arguments");
                    }
                    if (!this.viewport) {
                        throw Error("viewport host is unavailable");
                    }
                    return this.viewport();
                case 28:
                    if (args.length !== 1 || typeof args[0] !== "string") {
                        throw Error("bounds requires an element ID");
                    }
                    if (!this.bounds) {
                        throw Error("bounds host is unavailable");
                    }
                    return this.bounds(args[0]);
                case 29:
                    if (args.length < 1 ||
                        args.length > 2 ||
                        typeof args[0] !== "string" ||
                        (args.length === 2 && typeof args[1] !== "number")) {
                        throw Error("focus requires an element ID and optional caret");
                    }
                    if (!this.focus) {
                        throw Error("focus host is unavailable");
                    }
                    this.focus(args[0], args[1]);
                    return undefined;
                case 32:
                    if (!args.length) {
                        return 0;
                    }
                    if (typeof args[0] === "function" ||
                        (typeof args[0] === "object" && args[0] !== null)) {
                        throw Error("Number requires a primitive value");
                    }
                    return Number(args[0]);
                case 30:
                case 31:
                    if (args.length !== 1 || typeof args[0] !== "number") {
                        throw Error("trigonometry requires one number");
                    }
                    return id === 30 ? Math.sin(args[0]) : Math.cos(args[0]);
                case 33:
                case 34:
                case 35:
                case 36:
                case 37:
                case 38:
                case 39:
                case 40:
                case 41:
                case 42:
                case 43:
                case 44:
                case 45:
                case 46: {
                    const math = [
                        Math.tan,
                        Math.asin,
                        Math.acos,
                        Math.atan,
                        Math.atan2,
                        Math.pow,
                        Math.exp,
                        Math.log,
                        Math.log2,
                        Math.log10,
                        Math.round,
                        Math.sign,
                        Math.cbrt,
                        Math.hypot
                    ];
                    const expected = id === 37 || id === 38 ? 2 : id === 46 ? args.length : 1;
                    if (args.length !== expected || args.some((a) => typeof a !== "number")) {
                        throw Error("Math requires numbers");
                    }
                    return math[id - 33](...args);
                }
                default: {
                    const functions = [
                        Math.floor,
                        Math.ceil,
                        Math.trunc,
                        Math.abs,
                        Math.sqrt,
                        Math.min,
                        Math.max
                    ];
                    if (!functions[id - 5] ||
                        (!args.length && id < 10) ||
                        args.some((a) => typeof a !== "number")) {
                        throw Error("Math requires numbers");
                    }
                    return functions[id - 5](...args);
                }
            }
        };
        fn.arity =
            id === 3 || id === 18 || id === 26
                ? 0
                : id === 12 || id === 13 || id === 24
                    ? 3
                    : id === 23 || id === 37 || id === 38 || id === 46
                        ? 2
                        : 1;
        return (this.builtins[id] = fn);
    }
    closure(id, captures = []) {
        if (!this.program.functions[id] ||
            captures.length !== this.program.functions[id].captures) {
            throw Error("invalid closure");
        }
        const fn = (...args) => this.execute(id, captures, args);
        fn.arity = this.program.functions[id].arity;
        return fn;
    }
    execute(id, captures, args) {
        const fn = this.program.functions[id];
        if (args.length < fn.arity) {
            throw Error(`${this.program.strings[fn.name]}: expected ${fn.arity} arguments, received ${args.length}`);
        }
        for (let i = 0; i < fn.arity; i++) {
            if (fn.parameters[i] !== 255 && valueType(args[i]) !== fn.parameters[i]) {
                throw Error("function argument type mismatch");
            }
        }
        if (++this.depth > 512) {
            throw Error("function call depth exceeded");
        }
        const registers = Array(fn.registers);
        const locals = Array(fn.locals).fill(undefined);
        let localCells;
        for (let i = 0; i < fn.arity; i++) {
            locals[i] = args[i];
        }
        const read = (i) => {
            if (i >= registers.length) {
                throw Error("bad register");
            }
            return registers[i];
        };
        const write = (i, v) => {
            if (i >= registers.length) {
                throw Error("bad register");
            }
            registers[i] = v;
        };
        const global = (m, i) => {
            if (!this.globals[m] || i >= this.globals[m].length) {
                throw Error("bad global");
            }
            return this.globals[m];
        };
        try {
            for (let pc = 0; pc < fn.code.length; pc++) {
                const a = fn.code[pc], op = a[0];
                switch (op) {
                    case OP.UNDEFINED:
                        write(a[1], undefined);
                        break;
                    case OP.NULL:
                        write(a[1], null);
                        break;
                    case OP.NUMBER: {
                        write(a[1], this.numbers.get(a));
                        break;
                    }
                    case OP.BOOLEAN:
                        write(a[1], !!a[2]);
                        break;
                    case OP.STRING:
                        if (a[2] >= this.program.strings.length) {
                            throw Error("bad string reference");
                        }
                        write(a[1], this.program.strings[a[2]]);
                        break;
                    case OP.NATIVE: {
                        const name = this.program.strings[a[2]];
                        if (!this.native || typeof name !== "string") {
                            throw Error(`native ${name} is not linked into this program`);
                        }
                        write(a[1], this.native(name));
                        break;
                    }
                    case OP.VALUE_SERVICE:
                    case OP.SERVICE: {
                        const name = this.program.strings[a[2]];
                        if (typeof name !== "string" || !/^[a-z][a-z0-9-]{0,62}$/.test(name)) {
                            throw Error("invalid service reference");
                        }
                        write(a[1], (...args) => {
                            if (op === OP.VALUE_SERVICE) {
                                if (args.length !== 1) {
                                    throw Error("value service requires one request");
                                }
                                return this.callValueService?.(name, args[0]);
                            }
                            if (args.length !== 1 || typeof args[0] !== "string") {
                                throw Error("service requires one string request");
                            }
                            const result = this.callService?.(name, args[0]);
                            if (result !== undefined && typeof result !== "string") {
                                throw Error("service returned a non-string response");
                            }
                            return result;
                        });
                        break;
                    }
                    case OP.MOVE:
                        write(a[1], read(a[2]));
                        break;
                    case OP.RESOURCE: {
                        const resource = this.program.resources?.[a[2]];
                        if (!resource) {
                            throw Error("invalid resource reference");
                        }
                        write(a[1], (this.resources[a[2]] ??= { __ziranResource: a[2], mime: resource.mime }));
                        break;
                    }
                    case OP.LOCAL_GET: {
                        const index = a[2];
                        if (index >= fn.locals) {
                            throw Error("bad local");
                        }
                        const cell = localCells?.[index];
                        write(a[1], cell ? cell.value : locals[index]);
                        break;
                    }
                    case OP.LOCAL_NEW: {
                        const index = a[1];
                        if (index >= fn.locals) {
                            throw Error("bad local");
                        }
                        locals[index] = read(a[2]);
                        if (localCells) {
                            localCells[index] = undefined;
                        }
                        break;
                    }
                    case OP.LOCAL_SET: {
                        const index = a[1];
                        if (index >= fn.locals) {
                            throw Error("bad local");
                        }
                        const cell = localCells?.[index];
                        const value = read(a[2]);
                        if (cell) {
                            cell.value = value;
                        }
                        else {
                            locals[index] = value;
                        }
                        break;
                    }
                    case OP.GLOBAL_GET:
                        write(a[1], global(a[2], a[3])[a[3]]);
                        break;
                    case OP.GLOBAL_SET:
                        global(a[1], a[2])[a[2]] = read(a[3]);
                        break;
                    case OP.CAPTURE_GET:
                        if (!captures[a[2]]) {
                            throw Error("bad capture");
                        }
                        write(a[1], captures[a[2]].value);
                        break;
                    case OP.CAPTURE_SET:
                        if (!captures[a[1]]) {
                            throw Error("bad capture");
                        }
                        captures[a[1]].value = read(a[2]);
                        break;
                    case OP.CELL_LOCAL: {
                        const index = a[2];
                        if (index >= fn.locals) {
                            throw Error("bad local capture");
                        }
                        localCells ??= Array(fn.locals).fill(undefined);
                        write(a[1], (localCells[index] ??= { value: locals[index] }));
                        break;
                    }
                    case OP.CELL_CAPTURE:
                        if (!captures[a[2]]) {
                            throw Error("bad capture");
                        }
                        write(a[1], captures[a[2]]);
                        break;
                    case OP.BINARY:
                        write(a[1], binary(a[2], read(a[3]), read(a[4])));
                        break;
                    case OP.UNARY: {
                        const value = read(a[3]);
                        if (a[2] === 0) {
                            write(a[1], !value);
                        }
                        else {
                            if (typeof value !== "number") {
                                throw Error("numeric unary operator requires a number");
                            }
                            write(a[1], a[2] === 1 ? -value : a[2] === 3 ? ~value : value);
                        }
                        break;
                    }
                    case OP.JUMP:
                        pc = a[1] - 1;
                        break;
                    case OP.BRANCH:
                        if (!read(a[1])) {
                            pc = a[2] - 1;
                        }
                        break;
                    case OP.RETURN:
                        return read(a[1]);
                    case OP.CALL: {
                        const callee = read(a[2]);
                        if (typeof callee !== "function") {
                            throw Error("value is not callable");
                        }
                        write(a[1], callee(...a.slice(3).map(read)));
                        break;
                    }
                    case OP.CLOSURE:
                        write(a[1], this.closure(a[2], a.slice(3).map(read)));
                        break;
                    case OP.BUILTIN:
                        write(a[1], this.builtin(a[2]));
                        break;
                    case OP.ARRAY:
                        write(a[1], a.slice(2).map(read));
                        break;
                    case OP.OBJECT: {
                        const obj = Object.create(null);
                        for (let i = 2; i < a.length; i += 2) {
                            obj[this.program.strings[a[i]]] = read(a[i + 1]);
                        }
                        write(a[1], obj);
                        break;
                    }
                    case OP.GET: {
                        const obj = read(a[2]), key = read(a[3]);
                        checkProperty(obj, key);
                        write(a[1], obj[key]);
                        break;
                    }
                    case OP.SET: {
                        const obj = read(a[1]), key = read(a[2]);
                        checkProperty(obj, key);
                        if (typeof obj === "string") {
                            throw Error("property assignment requires an object");
                        }
                        if (Array.isArray(obj) && key === "length") {
                            throw Error("assigning array length is unsupported");
                        }
                        if (Array.isArray(obj) && key > obj.length) {
                            throw Error("sparse arrays are unsupported");
                        }
                        obj[key] = read(a[3]);
                        break;
                    }
                    case OP.METHOD:
                        write(a[1], method(read(a[2]), this.program.strings[a[3]], a.slice(4).map(read)));
                        break;
                    case OP.THROW:
                        throw read(a[1]);
                    case OP.AWAIT:
                        throw Error("await is unsupported in the web runtime");
                    case OP.SPREAD_ARRAY: {
                        const out = [];
                        for (let i = 2; i < a.length; i += 2) {
                            const value = read(a[i]);
                            if (read(a[i + 1])) {
                                if (!Array.isArray(value)) {
                                    throw Error("spread requires an array");
                                }
                                out.push(...value);
                            }
                            else {
                                out.push(value);
                            }
                        }
                        write(a[1], out);
                        break;
                    }
                    case OP.SPREAD_OBJECT: {
                        const obj = Object.create(null);
                        for (let i = 2; i < a.length; i += 3) {
                            const spread = read(a[i]), keyOrObject = read(a[i + 1]);
                            if (spread) {
                                if (typeof keyOrObject !== "object" ||
                                    keyOrObject === null ||
                                    Array.isArray(keyOrObject)) {
                                    throw Error("object spread requires an object");
                                }
                                for (const key of Object.keys(keyOrObject)) {
                                    obj[key] = keyOrObject[key];
                                }
                            }
                            else {
                                obj[keyOrObject] = read(a[i + 2]);
                            }
                        }
                        write(a[1], obj);
                        break;
                    }
                    case OP.CALL_SPREAD: {
                        const callee = read(a[2]);
                        if (typeof callee !== "function") {
                            throw Error("value is not callable");
                        }
                        write(a[1], callee(...spreadArguments(read, a, 3)));
                        break;
                    }
                    case OP.METHOD_SPREAD:
                        write(a[1], method(read(a[2]), this.program.strings[a[3]], spreadArguments(read, a, 4)));
                        break;
                    case OP.TRY: {
                        const body = read(a[2]), catcher = read(a[3]), finisher = read(a[4]), mark = 2052674642;
                        const transfer = (value) => Array.isArray(value) && value.length === 3 && value[2] === mark;
                        const finish = () => {
                            if (typeof finisher === "function") {
                                finisher();
                            }
                        };
                        let result, ok = true;
                        try {
                            result = body();
                        }
                        catch (error) {
                            ok = false;
                            result = error;
                        }
                        if (ok && transfer(result)) {
                            finish();
                            write(a[1], result);
                            break;
                        }
                        if (ok) {
                            finish();
                            write(a[1], [0, result, mark]);
                            break;
                        }
                        if (typeof catcher !== "function") {
                            finish();
                            throw result;
                        }
                        let caught, handled = true;
                        try {
                            caught = catcher(result);
                        }
                        catch (error) {
                            handled = false;
                            caught = error;
                        }
                        if (handled && transfer(caught)) {
                            finish();
                            write(a[1], caught);
                            break;
                        }
                        finish();
                        if (!handled) {
                            throw caught;
                        }
                        write(a[1], [5, caught, mark]);
                        break;
                    }
                    default:
                        throw Error("unknown ZX instruction");
                }
            }
            throw Error("function has no return");
        }
        finally {
            this.depth--;
        }
    }
    initialize() {
        if (this.initialized) {
            return;
        }
        this.initialized = true;
        for (const m of this.program.modules) {
            this.closure(m.init)();
        }
    }
    export(moduleId, name) {
        this.initialize();
        const i = this.program.modules.findIndex((m) => this.program.strings[m.id] === moduleId);
        const e = this.program.modules[i]?.exports.find((e) => this.program.strings[e.name] === name);
        if (!e) {
            throw Error(`unknown export ${moduleId}:${name}`);
        }
        return this.globals[i][e.slot];
    }
    start() {
        this.initialize();
        const root = this.globals[this.program.root];
        if (this.program.entry >= 0) {
            this.root = root[this.program.entry]();
        }
        else if (this.program.view >= 0) {
            this.root = root[this.program.view];
            if (typeof this.root === "function") {
                this.root = this.root();
            }
        }
        return this.root;
    }
}
function jsonValue(value, depth = 0) {
    if (depth > 512) {
        throw Error("JSON nesting exceeds 512");
    }
    if (Array.isArray(value)) {
        return value.map((item) => jsonValue(item, depth + 1));
    }
    if (value !== null && typeof value === "object") {
        const result = Object.create(null);
        for (const key of Object.keys(value)) {
            result[key] = jsonValue(value[key], depth + 1);
        }
        return result;
    }
    return value;
}
function jsonDepth(value, ancestors = new Set()) {
    if (value === null || typeof value !== "object") {
        return;
    }
    if (ancestors.size > 512) {
        throw Error("JSON nesting exceeds 512");
    }
    if (ancestors.has(value)) {
        throw Error("cyclic JSON value");
    }
    ancestors.add(value);
    for (const key of Object.keys(value)) {
        jsonDepth(value[key], ancestors);
    }
    ancestors.delete(value);
}
function valueType(value) {
    if (value === undefined) {
        return 0;
    }
    if (typeof value === "number") {
        return 1;
    }
    if (typeof value === "boolean") {
        return 2;
    }
    if (typeof value === "string") {
        return 3;
    }
    if (Array.isArray(value)) {
        return 4;
    }
    if (value === null) {
        return 7;
    }
    if (typeof value === "function") {
        return 6;
    }
    return 5;
}
function primitiveText(value) {
    if (value !== null && ["object", "function"].includes(typeof value)) {
        throw Error("conversion to string requires a primitive value");
    }
    return String(value);
}
function binary(op, a, b) {
    if (op === 6) {
        return a === b;
    }
    if (op === 7) {
        return a !== b;
    }
    if (op === 0 && (typeof a === "string" || typeof b === "string")) {
        return primitiveText(a) + primitiveText(b);
    }
    if (op >= 8 && op <= 11 && typeof a === "string" && typeof b === "string") {
        return op === 8 ? a < b : op === 9 ? a <= b : op === 10 ? a > b : a >= b;
    }
    if (typeof a !== "number" || typeof b !== "number") {
        throw Error("numeric operator requires numbers");
    }
    switch (op) {
        case 0:
            return a + b;
        case 1:
            return a - b;
        case 2:
            return a * b;
        case 3:
            return a / b;
        case 4:
            return a % b;
        case 5:
            return a ** b;
        case 8:
            return a < b;
        case 9:
            return a <= b;
        case 10:
            return a > b;
        case 11:
            return a >= b;
        case 12:
            return a & b;
        case 13:
            return a | b;
        case 14:
            return a ^ b;
        case 15:
            return a << b;
        case 16:
            return a >> b;
        case 17:
            return a >>> b;
        default:
            throw Error("invalid binary operation");
    }
}
function checkProperty(value, key) {
    if (Array.isArray(value) || typeof value === "string") {
        if (key === "length") {
            return;
        }
        if (typeof key !== "number" ||
            !Number.isInteger(key) ||
            key < 0 ||
            key > 0xffffffff) {
            throw Error("invalid array index");
        }
        return;
    }
    if (value === null || typeof value !== "object" || typeof key !== "string") {
        throw Error("property access requires an object");
    }
}
function spreadArguments(read, a, first) {
    const args = [];
    for (let i = first; i < a.length; i += 2) {
        const value = read(a[i]);
        if (read(a[i + 1])) {
            if (!Array.isArray(value)) {
                throw Error("spread requires an array");
            }
            args.push(...value);
        }
        else {
            args.push(value);
        }
    }
    return args;
}
function method(value, name, args) {
    if (name === "toString" && !args.length) {
        return primitiveText(value);
    }
    if (typeof value === "string" &&
        ["charAt", "charCodeAt", "slice", "indexOf", "includes"].includes(name)) {
        return value[name](...args);
    }
    if (Array.isArray(value) && name === "push") {
        return value.push(...args);
    }
    if (Array.isArray(value) && name === "map" && args.length === 1) {
        if (typeof args[0] !== "function") {
            throw Error("map needs a function");
        }
        return value.map((item, i) => args[0](...[item, i, value].slice(0, args[0].arity)));
    }
    throw Error("unsupported method");
}
export function mount(runtime, container = document.body) {
    let pendingFocus, pendingCaret;
    runtime.focus = (id, caret) => {
        pendingFocus = id;
        pendingCaret = caret;
    };
    runtime.viewport = () => ({ width: window.innerWidth, height: window.innerHeight });
    const measurements = new Map();
    let measuredLayout = new Map(), rendering = false;
    const measure = (id) => {
        const element = document.getElementById(id);
        if (!element || !container.contains(element)) {
            return undefined;
        }
        const rect = element.getBoundingClientRect();
        return { x: rect.x, y: rect.y, width: rect.width, height: rect.height };
    };
    runtime.bounds = (id) => {
        const box = rendering ? measuredLayout.get(id) : measure(id);
        measurements.set(id, box);
        return box;
    };
    const sheet = document.createElement("style");
    sheet.textContent = [
        ":where(ziran-img){display:inline-block}:where(ziran-img)>canvas{display:block;width:100%;height:100%;pointer-events:none}",
        ":where(ziran-three){display:block;height:300px}:where(ziran-three)>canvas{display:block;width:100%;height:100%;touch-action:none}",
        ...runtime.styles
    ].join("\n");
    document.head.append(sheet);
    const evaluate = (value) => (typeof value === "function" ? value() : value);
    const keys = new WeakMap();
    const handlers = new WeakMap();
    const dismissals = new WeakMap();
    const composing = new WeakSet();
    const lastSelection = new WeakMap();
    let restoringSelection = false;
    const choiceDefaults = new WeakSet();
    const valueDefaults = new WeakSet();
    let windowElement, documentId;
    const syncDialogs = dialogHost();
    let modal;
    let wantedDialogs = [];
    let wantedPopovers = [];
    let wantedFrames = [];
    let wantedThrees = [];
    const frames = frameHost(() => refresh());
    const syncPopovers = popoverHost((element) => {
        dismissals.get(element)?.();
        refresh();
    });
    const normalize = (value, result = []) => {
        value = evaluate(value);
        if (Array.isArray(value)) {
            for (const child of value) {
                normalize(child, result);
            }
        }
        else if (value !== null && value !== undefined && typeof value !== "boolean") {
            if (typeof value === "object") {
                if (typeof value.tag !== "string" ||
                    !value.props ||
                    !Array.isArray(value.children)) {
                    throw Error("UI expression returned an ordinary object");
                }
                if (value.props.when !== undefined && !evaluate(value.props.when)) {
                    return result;
                }
                if (value.tag === "dialog" && !evaluate(value.props.open)) {
                    return result;
                }
                if (value.props.popover !== undefined) {
                    if (evaluate(value.props.popover) !== "manual") {
                        throw Error("controlled popovers require popover=manual");
                    }
                    if (!evaluate(value.props.popoverOpen)) {
                        return result;
                    }
                }
                else if (evaluate(value.props.popoverOpen)) {
                    throw Error("popoverOpen requires popover=manual");
                }
            }
            result.push(value);
        }
        return result;
    };
    const key = (value) => typeof value === "object"
        ? String(evaluate(value.props.key) ?? evaluate(value.props.id) ?? "")
        : "";
    const richSelection = (element) => {
        const selection = document.getSelection();
        if (!selection?.anchorNode ||
            !selection.focusNode ||
            !element.contains(selection.anchorNode) ||
            !element.contains(selection.focusNode)) {
            return;
        }
        const offset = (node, at) => {
            const range = document.createRange();
            range.selectNodeContents(element);
            range.setEnd(node, at);
            return range.toString().length;
        };
        const a = offset(selection.anchorNode, selection.anchorOffset), b = offset(selection.focusNode, selection.focusOffset);
        return [Math.min(a, b), Math.max(a, b)];
    };
    const richPlace = (element, anchor, caret) => {
        if (!element.firstChild) {
            element.append(document.createTextNode(""));
        }
        const point = (offset) => {
            const walker = document.createTreeWalker(element, NodeFilter.SHOW_TEXT);
            let node;
            let last = element.firstChild;
            while ((node = walker.nextNode())) {
                last = node;
                const length = node.textContent?.length ?? 0;
                if (offset <= length) {
                    return [node, Math.max(0, offset)];
                }
                offset -= length;
            }
            return [
                last,
                last.nodeType === Node.TEXT_NODE ? (last.textContent?.length ?? 0) : 0
            ];
        };
        const range = document.createRange();
        range.setStart(...point(anchor));
        range.setEnd(...point(caret));
        const selection = document.getSelection();
        selection?.removeAllRanges();
        selection?.addRange(range);
    };
    const tag = (value) => typeof value === "object"
        ? value.tag === "textarea" && evaluate(value.props.richText)
            ? "div"
            : value.tag === "window"
                ? "main"
                : value.tag === "threeCanvas"
                    ? "ziran-three"
                    : value.tag === "img"
                        ? "ziran-img"
                        : value.tag
        : "";
    const svgTags = new Set([
        "svg",
        "g",
        "line",
        "rect",
        "circle",
        "polyline",
        "polygon",
        "path"
    ]);
    const compatible = (node, value) => typeof value === "object"
        ? node instanceof Element && node.localName === tag(value)
        : node.nodeType === Node.TEXT_NODE;
    const refresh = () => {
        const focused = document.activeElement;
        const start = focused?.selectionStart, end = focused?.selectionEnd;
        for (let pass = 0;; pass++) {
            // Guest bounds must observe a completed layout, never a half-patched
            // dialog or popover. A newly requested ID settles on the next pass.
            measuredLayout = new Map(Array.from(measurements.keys(), (id) => [id, measure(id)]));
            measurements.clear();
            wantedDialogs = [];
            wantedPopovers = [];
            wantedFrames = [];
            wantedThrees = [];
            rendering = true;
            try {
                patchChildren(container, runtime.root);
            }
            finally {
                rendering = false;
            }
            modal = syncDialogs(wantedDialogs);
            syncPopovers(wantedPopovers, modal);
            const id = (windowElement?.firstElementChild ?? container.firstElementChild)?.id ?? "";
            if (id !== documentId) {
                documentId = id;
                window.scrollTo(0, 0);
            }
            let changed = false;
            for (const [id, before] of measurements) {
                const after = measure(id);
                if (!!before !== !!after ||
                    (before &&
                        after &&
                        (before.x !== after.x ||
                            before.y !== after.y ||
                            before.width !== after.width ||
                            before.height !== after.height))) {
                    changed = true;
                }
            }
            if (!changed) {
                break;
            }
            if (pass === 7) {
                throw Error("measured UI layout did not settle");
            }
        }
        const focusLayer = wantedPopovers.find((surface) => surface.element.contains(document.activeElement));
        if (focused?.isConnected &&
            document.activeElement !== focused &&
            (!modal || modal.contains(focused)) &&
            (!focusLayer || focusLayer.element.contains(focused))) {
            focused.focus();
            if (typeof start === "number") {
                focused.setSelectionRange(start, end);
            }
        }
        if (pendingFocus !== undefined) {
            const target = document.getElementById(pendingFocus);
            const wantedCaret = pendingCaret;
            pendingFocus = undefined;
            pendingCaret = undefined;
            if ((target instanceof HTMLElement || target instanceof SVGElement) &&
                container.contains(target) &&
                (!modal || modal.contains(target)) &&
                !target.matches(":disabled") &&
                target.getClientRects().length) {
                target.focus();
                if (wantedCaret !== undefined) {
                    const field = target instanceof HTMLTextAreaElement ||
                        (target instanceof HTMLInputElement &&
                            ["text", "search", "url", "tel", "password"].includes(target.type))
                        ? target
                        : undefined;
                    if (!field && target instanceof HTMLElement && target.isContentEditable) {
                        richPlace(target, wantedCaret, wantedCaret);
                    }
                    else if (!field) {
                        throw Error("focus caret requires a text field");
                    }
                    if (field) {
                        const at = Math.max(0, Math.min(Math.floor(wantedCaret), field.value.length));
                        restoringSelection = true;
                        field.setSelectionRange(at, at);
                        restoringSelection = false;
                    }
                }
            }
        }
        frames.update(wantedFrames);
        three.update(wantedThrees);
    };
    const three = threeHost(runtime, () => refresh());
    const paintImage = imagePainter(runtime.program, refresh, runtime.image);
    const patchChildren = (parent, children) => {
        const previous = Array.from(parent.childNodes), used = new Set();
        const wanted = normalize(children).map((value) => {
            const id = key(value);
            let node = previous.find((n) => !used.has(n) && (keys.get(n) ?? "") === id && compatible(n, value));
            if (!node) {
                node =
                    typeof value === "object"
                        ? svgTags.has(value.tag)
                            ? document.createElementNS("http://www.w3.org/2000/svg", tag(value))
                            : document.createElement(tag(value))
                        : document.createTextNode(primitiveText(value));
            }
            used.add(node);
            keys.set(node, id);
            return { node, value };
        });
        // Remove obsolete siblings first. Moving a retained top-layer element
        // past one that will be deleted would dismiss it and lose its focus.
        for (const node of previous) {
            if (!used.has(node)) {
                parent.removeChild(node);
            }
        }
        let position = 0;
        for (const { node, value } of wanted) {
            if (typeof value === "object") {
                patchElement(node, value);
            }
            else if (node.nodeValue !== primitiveText(value)) {
                node.nodeValue = primitiveText(value);
            }
            const at = parent.childNodes[position++];
            if (at !== node) {
                parent.insertBefore(node, at ?? null);
            }
        }
    };
    const patchElement = (element, value) => {
        const props = value.props, attributes = new Set(), svg = svgTags.has(value.tag);
        if (props.popover !== undefined) {
            const placement = evaluate(props.popoverPlacement);
            if (!["top-start", "top-end", "bottom-start", "bottom-end"].includes(placement)) {
                throw Error("invalid popover placement");
            }
            wantedPopovers.push({
                element: element,
                anchor: evaluate(props.popoverAnchor),
                placement,
                x: evaluate(props.popoverX),
                y: evaluate(props.popoverY)
            });
        }
        let style = value.tag === "img" ? "width:100px;height:60px;" : "";
        let inlineStyle = "";
        let inputIndeterminate;
        let inputValue;
        const cssNames = {
            bg: "background",
            padding: "padding",
            margin: "margin",
            width: "width",
            height: "height",
            gap: "gap",
            color: "color"
        };
        const css = new Set([
            "font-size",
            "display",
            "flex-direction",
            "justify-content",
            "align-items",
            "flex-grow",
            "border-radius",
            "border",
            "border-color",
            "font-weight",
            "font-style",
            "font-family",
            "min-width",
            "max-width",
            "flex-shrink",
            "cursor",
            "outline",
            "outline-offset"
        ]);
        let listeners = handlers.get(element);
        if (!listeners) {
            listeners = new Map();
            handlers.set(element, listeners);
            if (svg) {
                element.addEventListener("keydown", (event) => {
                    const key = event.key;
                    if (!listeners.has("onKeyDown") &&
                        element.getAttribute("role") === "button" &&
                        (key === "Enter" || key === " ")) {
                        event.preventDefault();
                        element.dispatchEvent(new MouseEvent("click", { bubbles: true }));
                    }
                });
            }
            element.addEventListener("beforeinput", (event) => {
                const input = event;
                if (!element.isContentEditable ||
                    input.isComposing ||
                    !["insertParagraph", "insertLineBreak"].includes(input.inputType)) {
                    return;
                }
                event.preventDefault();
                const selection = document.getSelection();
                if (!selection?.rangeCount) {
                    return;
                }
                const range = selection.getRangeAt(0);
                range.deleteContents();
                const text = document.createTextNode("\n");
                range.insertNode(text);
                range.setStartAfter(text);
                range.collapse(true);
                selection.removeAllRanges();
                selection.addRange(range);
                element.dispatchEvent(new InputEvent("input", {
                    bubbles: true,
                    inputType: "insertText",
                    data: "\n"
                }));
            });
            element.addEventListener("paste", (event) => {
                if (!element.isContentEditable) {
                    return;
                }
                const clipboard = event;
                event.preventDefault();
                const selection = document.getSelection();
                if (!selection?.rangeCount) {
                    return;
                }
                const range = selection.getRangeAt(0);
                range.deleteContents();
                const text = document.createTextNode(clipboard.clipboardData?.getData("text/plain") ?? "");
                range.insertNode(text);
                range.setStartAfter(text);
                range.collapse(true);
                selection.removeAllRanges();
                selection.addRange(range);
                element.dispatchEvent(new InputEvent("input", { bubbles: true }));
            });
            element.addEventListener("compositionstart", () => composing.add(element));
            element.addEventListener("compositionend", () => {
                composing.delete(element);
                listeners
                    .get("onInput")
                    ?.current(element.isContentEditable
                    ? (element.textContent ?? "")
                    : element.value);
                refresh();
            });
        }
        for (const [name, registered] of listeners) {
            if (props[name] === undefined) {
                element.removeEventListener(name.slice(2).toLowerCase(), registered.listener);
                listeners.delete(name);
            }
        }
        dismissals.delete(element);
        element.toggleAttribute("data-ziran-pointer-middle", props.pointerMiddle === true);
        for (const [name, raw] of Object.entries(props)) {
            if ([
                "when",
                "children",
                "w",
                "h",
                "key",
                "popoverOpen",
                "popoverAnchor",
                "popoverPlacement",
                "popoverX",
                "popoverY",
                "pointerMiddle"
            ].includes(name)) {
                continue;
            }
            if (value.tag === "dialog" && name === "open") {
                continue;
            }
            if (value.tag === "img" &&
                ["src", "srcX", "srcY", "srcWidth", "srcHeight", "imageColor", "alt"].includes(name)) {
                continue;
            }
            if (raw === undefined && name.startsWith("on")) {
                continue;
            }
            if (name === "onFrame") {
                if (typeof raw !== "function") {
                    throw Error("frame handler must be a function");
                }
                wantedFrames.push({ element, handler: raw });
                continue;
            }
            if (value.tag === "threeCanvas" &&
                (["camera", "orthographic", "flat", "linear"].includes(name) ||
                    name.startsWith("on"))) {
                continue;
            }
            if (name === "onDismiss") {
                if (typeof raw !== "function") {
                    throw Error("popover close handler must be a function");
                }
                dismissals.set(element, raw);
                continue;
            }
            if (name.startsWith("on")) {
                if (typeof raw !== "function") {
                    throw Error("event handler must be a function");
                }
                const existing = listeners.get(name);
                if (existing) {
                    existing.current = raw;
                }
                else {
                    const registered = {
                        current: raw,
                        listener: null
                    };
                    registered.listener = (event) => {
                        if (name === "onCancel") {
                            event.preventDefault();
                        }
                        if (name === "onInput" &&
                            (composing.has(element) || event.isComposing)) {
                            return;
                        }
                        if (name === "onInput" || name === "onChange") {
                            const input = element;
                            registered.current(input.type === "checkbox" || input.type === "radio"
                                ? input.checked
                                : element.isContentEditable
                                    ? (element.textContent ?? "")
                                    : input.value);
                        }
                        else if (name === "onClick" ||
                            name === "onContextMenu" ||
                            name.startsWith("onPointer")) {
                            if (name.startsWith("onPointer") && !event.isPrimary) {
                                return;
                            }
                            if (name === "onContextMenu") {
                                const disabled = event.target.closest(":disabled, [aria-disabled='true']");
                                if (disabled && element.contains(disabled)) {
                                    return;
                                }
                            }
                            if (name === "onPointerDown") {
                                const down = event;
                                const middle = down.button === 1 &&
                                    element.hasAttribute("data-ziran-pointer-middle");
                                if ((down.button !== 0 && !middle) || !down.isPrimary) {
                                    return;
                                }
                                element.setPointerCapture(down.pointerId);
                                if (middle) {
                                    event.stopPropagation();
                                }
                                else if (element instanceof HTMLElement) {
                                    element.focus({ preventScroll: true });
                                }
                                event.preventDefault();
                            }
                            const pointer = event;
                            if (name === "onPointerUp" &&
                                pointer.button === 1 &&
                                !element.hasAttribute("data-ziran-pointer-middle")) {
                                return;
                            }
                            const handled = registered.current(...(registered.current.arity === 0
                                ? []
                                : [
                                    {
                                        clientX: pointer.clientX,
                                        clientY: pointer.clientY,
                                        button: pointer.button,
                                        detail: pointer.detail,
                                        shiftKey: pointer.shiftKey,
                                        ctrlKey: pointer.ctrlKey,
                                        altKey: pointer.altKey,
                                        pointerType: event.pointerType
                                    }
                                ]));
                            if ((name === "onClick" || name === "onContextMenu") && handled) {
                                event.preventDefault();
                                event.stopPropagation();
                            }
                            if ((name === "onPointerMove" ||
                                name === "onPointerEnter" ||
                                name === "onPointerLeave") &&
                                handled === false) {
                                return;
                            }
                        }
                        else if (name === "onWheel") {
                            if (modal && !modal.contains(element)) {
                                return;
                            }
                            const wheel = event;
                            const handled = registered.current(...(registered.current.arity === 0
                                ? []
                                : [
                                    {
                                        clientX: wheel.clientX,
                                        clientY: wheel.clientY,
                                        deltaX: wheel.deltaX,
                                        deltaY: wheel.deltaY,
                                        deltaZ: wheel.deltaZ,
                                        deltaMode: wheel.deltaMode,
                                        shiftKey: wheel.shiftKey,
                                        ctrlKey: wheel.ctrlKey,
                                        altKey: wheel.altKey
                                    }
                                ]));
                            if (handled) {
                                event.preventDefault();
                                event.stopPropagation();
                            }
                        }
                        else if (name === "onKeyDown") {
                            // selectionchange is queued by the browser. Publish the current
                            // range before commands such as Enter that consume it immediately.
                            if (element.isContentEditable) {
                                const selection = richSelection(element);
                                if (selection) {
                                    lastSelection.set(element, selection);
                                    listeners
                                        .get("onSelectionChange")
                                        ?.current({ anchor: selection[0], caret: selection[1] });
                                }
                            }
                            const key = event;
                            const handled = registered.current(...(registered.current.arity === 0
                                ? []
                                : [
                                    {
                                        key: key.key,
                                        shiftKey: key.shiftKey,
                                        ctrlKey: key.ctrlKey,
                                        altKey: key.altKey
                                    }
                                ]));
                            if (handled) {
                                event.preventDefault();
                                event.stopPropagation();
                            }
                            else if (svg &&
                                element.getAttribute("role") === "button" &&
                                (key.key === "Enter" || key.key === " ")) {
                                event.preventDefault();
                                element.dispatchEvent(new MouseEvent("click", { bubbles: true }));
                            }
                        }
                        else if (name === "onSelectionChange") {
                            const input = element;
                            if (restoringSelection ||
                                document.activeElement !== element ||
                                typeof input.selectionStart !== "number") {
                                return;
                            }
                            const anchor = input.selectionStart, caret = input.selectionEnd ?? anchor;
                            const reported = lastSelection.get(element);
                            if (reported && reported[0] === anchor && reported[1] === caret) {
                                return;
                            }
                            lastSelection.set(element, [anchor, caret]);
                            registered.current({ anchor, caret });
                        }
                        else {
                            registered.current();
                        }
                        // Choice input/change events are one commit. Rebuilding between
                        // them would restore the old controlled checked value before change.
                        if (name === "onInput" &&
                            element instanceof HTMLInputElement &&
                            (element.type === "checkbox" || element.type === "radio") &&
                            listeners.has("onChange")) {
                            return;
                        }
                        refresh();
                    };
                    listeners.set(name, registered);
                    element.addEventListener(name.slice(2).toLowerCase(), registered.listener, name === "onWheel" ? { passive: false } : undefined);
                }
                continue;
            }
            const v = evaluate(raw);
            if (v === undefined || v === null) {
                continue;
            }
            if (name === "style") {
                inlineStyle = v + ";";
            }
            else if ((name === "bg" || name === "color") && typeof v === "number") {
                style += `${cssNames[name]}:#${((v >>> 0) & 0xffffff).toString(16).padStart(6, "0")};`;
            }
            else if ((!svg || !["width", "height"].includes(name)) &&
                (name in cssNames || css.has(name))) {
                style += `${cssNames[name] ?? name}:${typeof v === "number" && !["flex-grow", "flex-shrink", "font-weight"].includes(name) ? `${v}px` : String(v)};`;
            }
            else if (name === "richText") {
                element.setAttribute("contenteditable", "true");
                attributes.add("contenteditable");
                element.setAttribute("role", "textbox");
                attributes.add("role");
                element.setAttribute("tabindex", "0");
                attributes.add("tabindex");
                element.setAttribute("aria-multiline", "true");
                attributes.add("aria-multiline");
            }
            else if (name === "defaultChecked") {
                const input = element;
                if (!choiceDefaults.has(element)) {
                    input.defaultChecked = !!v;
                    choiceDefaults.add(element);
                }
                if (input.defaultChecked) {
                    attributes.add("checked");
                }
            }
            else if (name === "defaultValue") {
                const input = element;
                if (!valueDefaults.has(element)) {
                    input.defaultValue = String(v);
                    valueDefaults.add(element);
                }
                attributes.add("value");
            }
            else if (name === "indeterminate") {
                inputIndeterminate = !!v;
            }
            else if (name === "value") {
                if (value.tag === "select") {
                    continue;
                }
                if (value.tag === "option") {
                    element.setAttribute("value", String(v));
                    attributes.add("value");
                    continue;
                }
                // Apply after constraints and attribute removal, independent of JSX order.
                inputValue = v;
            }
            else {
                const attr = name === "className"
                    ? "class"
                    : name === "htmlFor"
                        ? "for"
                        : name === "tabIndex"
                            ? "tabindex"
                            : svg
                                ? name
                                : name.toLowerCase();
                const selectedChanged = name === "selected" && element.hasAttribute(attr) !== !!v;
                if (typeof v === "boolean" && !attr.startsWith("aria-")) {
                    element.toggleAttribute(attr, v);
                }
                else {
                    element.setAttribute(attr, String(v));
                }
                attributes.add(attr);
                if (name === "checked") {
                    element.checked = !!v;
                }
                if (selectedChanged) {
                    element.selected = !!v;
                }
            }
        }
        style += inlineStyle;
        if (value.tag === "window") {
            windowElement = element;
            document.title = evaluate(props.title) ?? "Ziran";
            style += "min-height:100vh;";
        }
        if (style) {
            if (element.style.cssText !== style) {
                element.style.cssText = style;
            }
            attributes.add("style");
        }
        if (value.tag === "img") {
            for (const name of ["role", "aria-label"]) {
                attributes.add(name);
            }
        }
        if (value.tag === "dialog") {
            attributes.add("open");
        }
        for (const name of element.getAttributeNames()) {
            if (!attributes.has(name)) {
                element.removeAttribute(name);
            }
        }
        if (value.tag === "img") {
            element.setAttribute("role", "img");
            element.setAttribute("aria-label", String(evaluate(props["aria-label"]) ?? evaluate(props.alt) ?? ""));
            let surface = element.firstElementChild;
            if (!(surface instanceof HTMLCanvasElement) || element.childNodes.length !== 1) {
                surface = document.createElement("canvas");
                element.replaceChildren(surface);
            }
            paintImage(surface, props, evaluate);
        }
        if (value.tag === "dialog") {
            wantedDialogs.push(element);
        }
        if (value.tag === "threeCanvas") {
            wantedThrees.push({ element: element, value });
        }
        const rich = value.tag === "textarea" && evaluate(props.richText);
        const selection = rich && document.activeElement === element ? richSelection(element) : undefined;
        if (value.tag !== "img" &&
            value.tag !== "threeCanvas" &&
            !(rich && composing.has(element))) {
            patchChildren(element, value.children);
        }
        if (rich && selection && !composing.has(element)) {
            restoringSelection = true;
            richPlace(element, selection[0], selection[1]);
            restoringSelection = false;
        }
        if (!rich && inputValue !== undefined && !composing.has(element)) {
            const input = element;
            if (input.value !== String(inputValue)) {
                const keepsSelection = document.activeElement === element &&
                    typeof input.selectionStart === "number" &&
                    !(pendingFocus === keys.get(element) && pendingCaret !== undefined);
                const anchor = keepsSelection ? input.selectionStart : null, caret = keepsSelection ? input.selectionEnd : null;
                restoringSelection = true;
                input.value = String(inputValue);
                if (keepsSelection && anchor !== null && caret !== null) {
                    const at = Math.max(0, Math.min(anchor, input.value.length)), end = Math.max(0, Math.min(caret, input.value.length));
                    input.setSelectionRange(at, end);
                    lastSelection.set(input, [at, end]);
                }
                restoringSelection = false;
            }
        }
        if (element instanceof HTMLInputElement) {
            element.indeterminate = inputIndeterminate ?? false;
        }
        // Options must exist before a controlled select value can be resolved.
        if (value.tag === "select") {
            const selected = evaluate(props.value);
            if (selected !== undefined && selected !== null) {
                element.value = String(selected);
            }
        }
    };
    document.addEventListener("selectionchange", () => {
        const element = document.activeElement;
        if (!(element instanceof HTMLElement) ||
            !element.isContentEditable ||
            restoringSelection) {
            return;
        }
        const selection = richSelection(element);
        if (!selection) {
            return;
        }
        const previous = lastSelection.get(element);
        if (previous && previous[0] === selection[0] && previous[1] === selection[1]) {
            return;
        }
        lastSelection.set(element, selection);
        handlers
            .get(element)
            ?.get("onSelectionChange")
            ?.current({ anchor: selection[0], caret: selection[1] });
    });
    window.addEventListener("resize", refresh);
    let scrollQueued = false;
    window.addEventListener("scroll", () => {
        if (!measurements.size || scrollQueued) {
            return;
        }
        scrollQueued = true;
        requestAnimationFrame(() => {
            scrollQueued = false;
            refresh();
        });
    }, { passive: true, capture: true });
    refresh();
    return {
        refresh,
        setServing: frames.setServing,
        advanceServiceFrames: frames.advanceServiceFrames
    };
}
