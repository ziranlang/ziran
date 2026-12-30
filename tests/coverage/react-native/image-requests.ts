import { exerciseEvent, eventMethods } from "./synthetic.ts";
import type { Case } from "./case.ts";

// Compare the request assembled by React Native's Android Image component
// with the path and headers that reach the loopback server from ZX.
export const imageControls = ["Image", "ImageBackground"];
export const requests = ["set", "source", "error", "cached", "kept"];
/* The cache modes of a source. No server has the picture of "cached" seen before. */
const modes: Record<string, string> = { cached: "only-if-cached", kept: "force-cache" };
export const failing = (variant: string) => ["error", "cached"].includes(variant);
export const requestName = (component: string, variant: string) =>
  `${component}-${variant}`;
export const requestTree = (native: any, create: any, origin: string, logs: any) => {
  const items = imageControls.flatMap((component) =>
    requests.map((variant) => {
      const name = requestName(component, variant);
      const url = `${origin}/${name}`;
      const record = (entry: any) => (logs[name] ??= []).push(entry);
      const image: any = {
        key: name,
        nativeID: name,
        style: { width: 24, height: 24 },
        onLoadStart: () => record("start"),
        onLoad: (event: any) => {
          const { uri, width, height } = event.nativeEvent.source;
          record([uri.slice(origin.length), width, height, exerciseEvent(event)]);
        },
        onLoadEnd: () => record("end"),
        onError: (event: any) => {
          record(exerciseEvent(event));
          if (variant === "cached") {
            record("error");
            return;
          }
          record(event.nativeEvent.error ? "error" : "empty error");
        }
      };
      if (variant === "error") {
        image.src = url;
      } else if (modes[variant]) {
        image.source = { uri: url, cache: modes[variant] };
      } else {
        image.crossOrigin = "use-credentials";
        image.referrerPolicy = "no-referrer";
        if (variant === "set") {
          image.src = `${url}/src`;
          image.srcSet = `${url}/selected 1x`;
        } else {
          image.source = {
            uri: url,
            headers: { "X-Picture": "source", "Referrer-Policy": "origin" }
          };
        }
      }
      return create(native[component], image);
    })
  );
  return create(native.View, {}, ...items);
};

export const pictures = (read: (name: string, variant: string) => any): Case[] =>
  imageControls.flatMap((component) =>
    requests.map((variant) => {
      const name = requestName(component, variant);
      if (modes[variant]) {
        return {
          id: `${name} request`,
          covers: ["ImageURISource.cache"],
          run: () => read(name, variant)
        };
      }
      const props =
        variant === "error"
          ? ["src", "onError", "onLoadStart"]
          : variant === "set"
            ? [
                "srcSet",
                "crossOrigin",
                "referrerPolicy",
                "onLoad",
                "onLoadStart",
                "onLoadEnd"
              ]
            : ["source", "crossOrigin", "referrerPolicy", "onLoad", "onLoadEnd"];
      return {
        id: `${name} request`,
        covers: [
          ...eventMethods(variant === "error" ? "ImageErrorEvent" : "ImageLoadEvent"),
          ...props.map((p) => `${component}Props.${p}`),
          variant === "error"
            ? "ImageErrorEvent.nativeEvent"
            : "ImageLoadEvent.nativeEvent",
          ...(variant === "source"
            ? ["ImageURISource.headers", "ImageURISource.uri"]
            : [])
        ],
        run: () => read(name, variant)
      };
    })
  );
