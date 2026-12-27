import * as upstream from "three";

// These probes exercise the JavaScript exports, including constructible base
// classes and structural inputs that @types/three restricts to browser objects.
// Keep the reference module itself intact. The same probe bodies run on ZX.
type Surface = { width: number; height: number };
type Pixels = Surface & { data: number[] };
type Eye = { projectionMatrix: upstream.Matrix4; matrixWorldInverse: upstream.Matrix4 };
type Space = {
  visible: boolean;
  addEventListener(event: "connected", handler: () => void): void;
};
type Device = { handedness: string };
type MipTexture = Omit<upstream.CompressedTexture, "mipmaps" | "clone"> & {
  mipmaps: Pixels[];
  clone(): MipTexture;
};

interface ProbeUniforms {
  setName(name: string): this;
  setUsage(usage: number): this;
  add(uniform: upstream.Uniform): this;
  remove(uniform: upstream.Uniform): this;
  clone(): {
    name: string;
    usage: number;
    uniforms: upstream.Uniform<upstream.Vector3>[];
  };
}

type RuntimeExports = {
  Curve: new () => upstream.Curve<upstream.Vector3>;
  Interpolant: new (
    times: number[],
    values: number[],
    size: number
  ) => upstream.Interpolant;
  EventDispatcher: new () => upstream.EventDispatcher<{ ready: object }>;
  Light: new (color: string, intensity: number) => upstream.Light;
  Controls: new (object: upstream.Camera) => upstream.EventDispatcher<{
    change: object;
  }> & {
    object: upstream.Camera;
    domElement: { width: number };
    connect(surface: { width: number }): void;
  };
  WebXRController: new () => {
    getGripSpace(): Space;
    getTargetRaySpace(): Space;
    connect(device: Device): void;
    disconnect(device: Device): void;
  };
  FrustumArray: new () => {
    coordinateSystem: number;
    clone(): { coordinateSystem: number };
    intersectsObject(object: upstream.Object3D, views: { cameras: Eye[] }): boolean;
    intersectsSprite(sprite: upstream.Sprite, views: { cameras: Eye[] }): boolean;
    intersectsSphere(sphere: upstream.Sphere, views: { cameras: Eye[] }): boolean;
    containsPoint(point: upstream.Vector3, views: { cameras: Eye[] }): boolean;
    intersectsBox(box: upstream.Box3, views: { cameras: Eye[] }): boolean;
  };
  ImageBitmapLoader: new (
    manager: upstream.LoadingManager
  ) => Omit<upstream.ImageBitmapLoader, "load"> & { load(url: string): unknown };
  UniformsGroup: new () => ProbeUniforms;
  PointLightHelper: new (
    light: upstream.PointLight,
    size: number
  ) => upstream.PointLightHelper & { material: upstream.MeshBasicMaterial };
  ImageUtils: { sRGBToLinear(image: Pixels): Pixels };
  Source: new (input: Pixels) => {
    data: Pixels;
    toJSON(): { url: Pixels & { type: string } };
  };
  Texture: new (image: Surface) => upstream.Texture;
  DataTexture: new (data: number[], w: number, h: number) => upstream.DataTexture;
  DataArrayTexture: new (
    data: number[],
    w: number,
    h: number,
    d: number
  ) => upstream.DataArrayTexture & { clearLayerUpdates(): void };
  Data3DTexture: new (
    data: number[],
    w: number,
    h: number,
    d: number
  ) => upstream.Data3DTexture;
  CanvasTexture: new (surface: Surface) => upstream.CanvasTexture;
  CompressedTexture: new (
    mips: Pixels[],
    w: number,
    h: number,
    format: number
  ) => MipTexture;
  CompressedArrayTexture: new (
    mips: Pixels[],
    w: number,
    h: number,
    d: number,
    format: number
  ) => upstream.CompressedArrayTexture & { clearLayerUpdates(): void };
  CompressedCubeTexture: new (
    faces: Surface[],
    format: number
  ) => Omit<upstream.CompressedCubeTexture, "image"> & { image: Surface[] };
  VideoTexture: new (video: {
    readyState: number;
    HAVE_CURRENT_DATA: number;
  }) => upstream.VideoTexture;
};
declare module "three" {
  interface Interpolant {
    settings: Record<string, number> | null;
    DefaultSettings_: Record<string, number>;
    getSettings_(): Record<string, number>;
    copySampleValue_(index: number): any[];
    intervalChanged_(right: number, start: number, end: number): void;
    interpolate_(right: number, start: number, time: number, end: number): any[];
  }
  interface KeyframeTrack {
    createInterpolant(): upstream.Interpolant;
  }
  interface PropertyBinding {
    getValue(values: number[], offset: number): void;
    setValue(values: number[], offset: number): void;
  }
  interface PropertyMixer {
    buffer: Float64Array;
  }
  interface AnimationObjectGroup {
    nCachedObjects_: number;
    stats: { objects: { inUse: number; total: number } };
  }
}
export const THREE = upstream as unknown as Omit<
  typeof upstream,
  keyof RuntimeExports
> &
  RuntimeExports;
