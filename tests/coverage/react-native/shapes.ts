import { wait, type Case } from "./case.ts";

/* Plain records that React Native hands out or takes: each case shows the fields with
 * what they do, not just that a type has their name. */
const all = (owner: string, names: string) =>
  names.split(" ").map((name) => `${owner}.${name}`);
const metrics = "width height scale fontScale";

export const shapeCases = (R: any, imageOrigin: string): Case[] => {
  const url = (name: string) => `${imageOrigin}/${name}/picture`;
  const settled = async (promise: Promise<any>) => {
    try {
      return await promise;
    } catch {
      return "refused";
    }
  };
  return [
    {
      id: "Dimensions payload of the phone",
      covers: [
        ...all(
          "DimensionsPayload",
          "window screen windowPhysicalPixels screenPhysicalPixels"
        ),
        ...all("DisplayMetrics", metrics),
        ...all("DisplayMetricsAndroid", `${metrics} densityDpi`),
        ...all("ScaledSize", metrics)
      ],
      run: () => {
        const D = R.Dimensions,
          old = { window: D.get("window"), screen: D.get("screen") },
          seen: any[] = [];
        const listener = D.addEventListener("change", (sizes: any) => seen.push(sizes));
        const pixels = {
          width: 1080,
          height: 1920,
          scale: 3,
          fontScale: 1.5,
          densityDpi: 480
        };
        const window = { width: 300, height: 500, scale: 2, fontScale: 1.25 };
        try {
          D.set({
            windowPhysicalPixels: pixels,
            screenPhysicalPixels: { ...pixels, height: 2160 }
          });
          D.set({ window, screen: { ...window, height: 600 } });
          return [seen, D.get("window"), D.get("screen").height];
        } finally {
          listener.remove();
          D.set(old);
        }
      }
    },
    {
      id: "Event subscriptions end once",
      covers: [
        ...all("IEventEmitter", "addListener emit listenerCount removeAllListeners"),
        "EventSubscription.remove",
        "EmitterSubscription.remove",
        "NativeEventSubscription.remove"
      ],
      run: () => {
        const log: any[] = [];
        const trial = (emitter: any) => {
          const one = emitter.addListener("shape", (...args: any[]) =>
            log.push(["one", args])
          );
          emitter.addListener("shape", (...args: any[]) => log.push(["two", args]));
          const counts = [emitter.listenerCount("shape")];
          emitter.emit("shape", 1, "b");
          one.remove();
          one.remove();
          counts.push(emitter.listenerCount("shape"));
          emitter.emit("shape", 2);
          emitter.removeAllListeners("shape");
          emitter.emit("shape", 3);
          return [...counts, emitter.listenerCount("shape")];
        };
        const found = [
          trial(R.DeviceEventEmitter),
          trial(new R.NativeEventEmitter({ addListener() {}, removeListeners() {} }))
        ];
        const state = R.AppState.addEventListener("change", (value: any) =>
          log.push(value)
        );
        state.remove();
        state.remove();
        R.DeviceEventEmitter.emit("appStateDidChange", { app_state: "background" });
        R.DeviceEventEmitter.emit("appStateDidChange", { app_state: "active" });
        return [found, log];
      }
    },
    {
      id: "Registry of apps and sections",
      covers: [
        ...all("Registry", "sections runnables"),
        ...all("AppConfig", "appKey component run section")
      ],
      run: () => {
        const A = R.AppRegistry,
          log: any[] = [];
        const before = A.getRegistry().sections.length;
        A.registerConfig([
          { appKey: "entry-run", run: (given: any) => log.push(given.rootTag) },
          { appKey: "entry-part", component: () => () => null, section: true },
          { appKey: "entry-app", component: () => () => null, section: false }
        ]);
        const { sections, runnables } = A.getRegistry();
        runnables["entry-run"]({ rootTag: 71 });
        return [
          sections.length - before,
          sections.includes("entry-part"),
          sections.includes("entry-app"),
          Object.keys(runnables).filter((key) => key.startsWith("entry-")),
          log
        ];
      }
    },
    {
      id: "LayoutAnimation configurations",
      covers: [
        ...all("LayoutAnimationConfig", "duration create update delete"),
        ...all("LayoutAnimationAnim", "type property springDamping")
      ],
      run: () => {
        const L = R.LayoutAnimation;
        return [
          L.create(120, L.Types.spring, L.Properties.scaleXY),
          L.create(80),
          L.Presets.spring,
          L.Presets.easeInEaseOut,
          L.Presets.linear
        ];
      }
    },
    {
      id: "Picture that the packager made",
      covers: [
        ...all(
          "PackagerAsset",
          "fileSystemLocation hash height httpServerLocation name scales type width"
        ),
        ...all("ImageResolvedAssetSource", "uri width height scale"),
        // Android reads none of these, so all that a program sees of them is here.
        ...all("ImageURISource", "body method scale")
      ],
      run: () => {
        const asset = {
          __packager_asset: true,
          fileSystemLocation: "/home/me/img",
          httpServerLocation: "/assets/img",
          width: 12,
          height: 34,
          scales: [1],
          hash: "abc",
          name: "shape",
          type: "png"
        };
        const id = R.AssetRegistry.registerAsset(asset);
        const found = R.Image.resolveAssetSource(id);
        return [
          R.AssetRegistry.getAssetByID(id),
          found.width,
          found.height,
          found.scale,
          /shape/.test(found.uri),
          R.Image.resolveAssetSource({ uri: "a.png", width: 5, height: 6, scale: 2 }),
          R.Image.resolveAssetSource({ uri: "b.png", method: "POST", body: "a=1" })
        ];
      }
    },
    {
      id: "Pictures that name their resolver",
      covers: ["PackagerAsset.resolver"],
      run: () =>
        ["android", "generic"].map((resolver) => {
          const id = R.AssetRegistry.registerAsset({
            __packager_asset: true,
            fileSystemLocation: "/home/me/img",
            httpServerLocation: "/assets/img",
            width: 12,
            height: 34,
            scales: [1],
            hash: "abc",
            name: "shape",
            type: "png",
            resolver
          });
          try {
            const found = R.Image.resolveAssetSource(id);
            return [found.width, found.height, found.scale, /shape/.test(found.uri)];
          } catch (error: any) {
            return error.message.split("\n")[0];
          }
        })
    },
    {
      id: "Constants of the device",
      covers: [
        "DeviceInfo.getConstants",
        "DeviceInfoConstants.Dimensions",
        "DeviceInfoConstants.isEdgeToEdge",
        "TurboModule.getConstants"
      ],
      run: () => {
        const { Dimensions } = R.DeviceInfo.getConstants(),
          { window, windowPhysicalPixels } = Dimensions,
          size = window ?? windowPhysicalPixels,
          scale = window ? 1 : size.scale;
        return [
          Math.round(size.width / scale) ===
            Math.round(R.Dimensions.get("window").width),
          typeof size.height,
          typeof size.scale,
          typeof size.fontScale,
          R.DeviceInfo.getConstants().isEdgeToEdge
        ];
      }
    },
    {
      id: "Image.getSize tells the size of a picture",
      covers: [
        ...all("Image", "getSize getSizeWithHeaders"),
        ...all("ImageSize", "width height")
      ],
      run: async () => {
        const told: any[] = [];
        const both = await R.Image.getSize(url("size"));
        await new Promise<void>((done) =>
          R.Image.getSize(url("size"), (width: number, height: number) => {
            told.push(width, height);
            done();
          })
        );
        await new Promise<void>((done) =>
          R.Image.getSize(
            `${url("size")}-error`,
            () => done(),
            () => {
              told.push("failed");
              done();
            }
          )
        );
        const headers = { "x-picture": "own" };
        return [
          both,
          told,
          await R.Image.getSizeWithHeaders(url("size-headers"), headers),
          await settled(R.Image.getSize(`${url("size")}-error`))
        ];
      }
    },
    {
      id: "Image.prefetch loads ahead",
      covers: all("Image", "prefetch prefetchWithMetadata queryCache"),
      run: async () => {
        const numbers: number[] = [];
        const result = [
          await R.Image.prefetch(url("ahead"), (id: number) => numbers.push(id)),
          await R.Image.prefetchWithMetadata(
            url("ahead-more"),
            "query",
            1,
            (id: number) => numbers.push(id)
          )
        ];
        const cache = await R.Image.queryCache([url("ahead"), url("never")]);
        return [
          result,
          numbers.length,
          numbers[1] > numbers[0],
          typeof cache[url("ahead")],
          cache[url("never")]
        ];
      }
    },
    {
      id: "I18nManager keeps its direction until a restart",
      covers: all("I18nManager", "allowRTL forceRTL swapLeftAndRightInRTL"),
      run: async () => {
        const I = R.I18nManager,
          state = () => {
            const { isRTL, doLeftAndRightSwapInRTL } = I.getConstants();
            return [isRTL, doLeftAndRightSwapInRTL, I.isRTL];
          };
        const seen = [state()];
        for (const [name, value, back] of [
          ["allowRTL", false, true],
          ["forceRTL", true, false],
          ["swapLeftAndRightInRTL", false, true]
        ]) {
          seen.push([I[name as string](value) ?? "none", ...state()]);
          I[name as string](back);
          await wait(1);
        }
        return seen;
      }
    }
  ];
};
