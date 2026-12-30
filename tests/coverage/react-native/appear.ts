import type { Case } from "./case.ts";

/** Loads a picture that comes in two parts and tells how long it fades in, in
 * milliseconds. */
export type Appear = (draw: (loaded: () => void) => any) => Promise<number>;

export function appearCases(R: any, create: any, origin: string, load: Appear): Case[] {
  return ["Image", "ImageBackground"].map((name) => ({
    id: `${name} comes in parts and fades in`,
    covers: ["fadeDuration", "onProgress", "id"]
      .map((key) => `${name}Props.${key}`)
      .concat("ImagePropsAndroid.fadeDuration"),
    run: async () => {
      const seen: any[] = [];
      for (const [i, fadeDuration] of [undefined, 0, 70, -5].entries()) {
        const parts: any[] = [],
          picture: any = { current: null };
        let id: any;
        const fades = await load((onLoadEnd) =>
          create(R[name], {
            ...(name === "Image" ? { ref: picture } : { imageRef: picture }),
            id: "own",
            source: { uri: `${origin}/${name}-${i}/appear-slow` },
            style: { width: 24, height: 24 },
            fadeDuration,
            onProgress: ({ nativeEvent }: any) => parts.push(nativeEvent),
            onLoadEnd: () => {
              id = picture.current.id;
              onLoadEnd();
            }
          })
        );
        // How the parts are cut is up to the network.
        seen.push([
          fades,
          id,
          parts.length > 0,
          parts.every(({ loaded, total }) => loaded > 0 && loaded <= total),
          [...new Set(parts.map(({ total }) => total))]
        ]);
      }
      return seen;
    }
  }));
}
