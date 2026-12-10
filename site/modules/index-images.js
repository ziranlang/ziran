/** Each atlas has one decoded image. Canvas crops use the same coordinates as
 * XRender and Android, without creating a separate resource for each icon. */
export function imagePainter(program, ready, lookup) {
    const images = new Map();
    const painted = new WeakMap();
    const masks = new WeakMap();
    function unmask(canvas) {
        for (const name of [
            "background-color",
            "mask-image",
            "mask-size",
            "mask-repeat",
            "-webkit-mask-image",
            "-webkit-mask-size",
            "-webkit-mask-repeat"
        ]) {
            canvas.style.removeProperty(name);
        }
    }
    function mask(canvas, url) {
        const image = `url("${url}")`;
        const values = [
            ["background-color", "currentColor"],
            ["mask-image", image],
            ["mask-size", "100% 100%"],
            ["mask-repeat", "no-repeat"],
            ["-webkit-mask-image", image],
            ["-webkit-mask-size", "100% 100%"],
            ["-webkit-mask-repeat", "no-repeat"]
        ];
        for (const [name, value] of values) {
            if (canvas.style.getPropertyValue(name) !== value) {
                canvas.style.setProperty(name, value);
            }
        }
    }
    function maskUrl(image, sx, sy, sw, sh) {
        let crops = masks.get(image);
        if (!crops) {
            crops = new Map();
            masks.set(image, crops);
        }
        const key = `${sx},${sy},${sw},${sh}`;
        let url = crops.get(key);
        if (url === undefined) {
            const shape = document.createElement("canvas");
            shape.width = sw;
            shape.height = sh;
            const context = shape.getContext("2d");
            if (!context) {
                throw Error("canvas rendering is unavailable");
            }
            context.drawImage(image, sx, sy, sw, sh, 0, 0, sw, sh);
            url = shape.toDataURL("image/png");
            crops.set(key, url);
        }
        return url;
    }
    function imported(index) {
        const resource = Number.isInteger(index) && program.resources?.[index];
        if (!resource ||
            !["image/png", "image/webp", "image/avif"].includes(resource.mime)) {
            throw Error("img src must be an imported PNG or WebP resource");
        }
        let image = images.get(index);
        if (!image) {
            image = new Image();
            images.set(index, image);
            const url = URL.createObjectURL(new Blob([Uint8Array.from(resource.bytes)], { type: resource.mime }));
            image.onload = () => {
                URL.revokeObjectURL(url);
                ready();
            };
            image.onerror = () => {
                URL.revokeObjectURL(url);
                throw Error("cannot decode image resource");
            };
            image.src = url;
        }
        return image;
    }
    return (canvas, props, evaluate) => {
        const source = evaluate(props.src);
        const handle = source?.__ziranImage;
        const dynamic = Number.isInteger(handle) && handle > 0 && handle <= 2147483647;
        const index = dynamic ? -handle : source?.__ziranResource;
        const image = dynamic ? lookup?.(handle) : imported(index);
        if (!image) {
            painted.delete(canvas);
            unmask(canvas);
            canvas.width = 0;
            canvas.height = 0;
            return;
        }
        const width = image instanceof HTMLImageElement ? image.naturalWidth : image.width;
        const height = image instanceof HTMLImageElement ? image.naturalHeight : image.height;
        const crop = ["srcX", "srcY", "srcWidth", "srcHeight"].map((name) => evaluate(props[name]) ?? 0);
        if (crop.some((value) => !Number.isInteger(value) || value < 0 || value > 32767)) {
            throw Error("invalid image source rectangle");
        }
        if ((image instanceof HTMLImageElement && !image.complete) || !width || !height) {
            return;
        }
        const [sx, sy] = crop, sw = crop[2] || width, sh = crop[3] || height;
        if (width > 16384 || height > 16384 || width * height > 16777216) {
            throw Error("image dimensions exceed the 64 MiB decoded image limit");
        }
        if (sx + sw > width || sy + sh > height) {
            throw Error("source rectangle exceeds image");
        }
        const color = evaluate(props.imageColor);
        const current = typeof color === "string" && color.toLowerCase() === "currentcolor";
        if (color !== undefined &&
            !current &&
            (typeof color !== "string" || !/^#(?:[0-9a-f]{3}|[0-9a-f]{6})$/i.test(color))) {
            throw Error("invalid image color");
        }
        if (current) {
            mask(canvas, maskUrl(image, sx, sy, sw, sh));
        }
        else {
            unmask(canvas);
        }
        const signature = JSON.stringify([
            index,
            sx,
            sy,
            sw,
            sh,
            current ? "current" : color
        ]);
        if (painted.get(canvas) === signature &&
            canvas.width === sw &&
            canvas.height === sh) {
            return;
        }
        if (canvas.width !== sw) {
            canvas.width = sw;
        }
        if (canvas.height !== sh) {
            canvas.height = sh;
        }
        const context = canvas.getContext("2d");
        if (!context) {
            throw Error("canvas rendering is unavailable");
        }
        context.clearRect(0, 0, sw, sh);
        if (current) {
            painted.set(canvas, signature);
            return;
        }
        context.drawImage(image, sx, sy, sw, sh, 0, 0, sw, sh);
        if (color !== undefined) {
            context.save();
            context.globalCompositeOperation = "source-in";
            context.fillStyle = color;
            context.fillRect(0, 0, sw, sh);
            context.restore();
        }
        painted.set(canvas, signature);
    };
}
