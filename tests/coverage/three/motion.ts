import { THREE } from "./reference.ts";

export function motion() {
  const result: any = {};
  const times = [0, 1, 3];
  const values = [0, 2, 10];
  const base = new THREE.Interpolant(times, values, 1);
  result.Interpolant = [base.evaluate(-2)[0], base.evaluate(4)[0]];
  const step = new THREE.DiscreteInterpolant(times, values, 1);
  result.DiscreteInterpolant = [
    step.evaluate(2.5)[0],
    step.evaluate(0.75)[0],
    step.evaluate(3)[0]
  ];
  const linear = new THREE.LinearInterpolant(times, [0, 5, 2, 7, 8, 11], 2);
  result.LinearInterpolant = [
    linear.evaluate(2)[0],
    linear.evaluate(0.5)[1],
    linear.evaluate(-2)[1]
  ];
  const cubic = new THREE.CubicInterpolant([0, 1, 3, 4], [3, 6, 2, 8], 1);
  result.CubicInterpolant = [
    cubic.evaluate(2)[0],
    cubic.evaluate(0.5)[0],
    cubic.evaluate(3.75)[0]
  ];
  const qvalues = [0, 0, 0, 1, 0, 0, 1, 0];
  const q = new THREE.QuaternionLinearInterpolant([0, 1], qvalues, 4);
  result.QuaternionLinearInterpolant = [
    Math.round(q.evaluate(0.5)[2] * 10000),
    Math.round(q.evaluate(0.25)[3] * 10000)
  ];
  const order = THREE.AnimationUtils.getKeyframeOrder([3, 0, 1, 1]);
  result.AnimationUtils = [
    order,
    THREE.AnimationUtils.sortedArray([0, 1, 2, 3, 4, 5, 6, 7], 2, order)
  ];
  const track = new THREE.KeyframeTrack(".opacity", times, values);
  track.shift(1).scale(0.5).trim(0.75, 2);
  result.KeyframeTrack = [
    track.times[0],
    track.values[0],
    track.getValueSize(),
    track.validate()
  ];
  const number = new THREE.NumberKeyframeTrack(".position[x]", times, values);
  const numberClone = number.clone().shift(1);
  result.NumberKeyframeTrack = [
    number.createInterpolant().evaluate(2)[0],
    numberClone.times[1],
    number.times[1]
  ];
  const vector = new THREE.VectorKeyframeTrack(".position", [0, 2], [0, 0, 0, 4, 6, 8]);
  const midpoint = vector.createInterpolant().evaluate(1);
  result.VectorKeyframeTrack = [
    midpoint[0],
    midpoint[1],
    midpoint[2],
    vector.getValueSize()
  ];
  const color = new THREE.ColorKeyframeTrack(".color", [0, 2], [1, 0, 0, 0, 1, 1]);
  const mix = color.createInterpolant().evaluate(0.5);
  result.ColorKeyframeTrack = [mix[0], mix[1], mix[2], color.ValueTypeName];
  const orientation = new THREE.QuaternionKeyframeTrack(".quaternion", [0, 1], qvalues);
  result.QuaternionKeyframeTrack = [
    orientation.getValueSize(),
    Math.round(orientation.createInterpolant().evaluate(0.5)[3] * 100000)
  ];
  const on = new THREE.BooleanKeyframeTrack(".visible", times, [false, true, false]);
  result.BooleanKeyframeTrack = [
    on.createInterpolant().evaluate(0.5)[0],
    on.createInterpolant().evaluate(1)[0],
    on.getInterpolation()
  ];
  const name = new THREE.StringKeyframeTrack(".name", times, ["a", "b", "c"]);
  name.trim(1, 3);
  result.StringKeyframeTrack = [
    name.createInterpolant().evaluate(2)[0],
    name.values[1],
    name.times.length
  ];
  const util: any = THREE.AnimationUtils;
  const sourceNumbers = [0.1, 1.5, 256.75];
  const floatValues = util.convertArray(sourceNumbers, Float32Array);
  const ordinary = util.convertArray(floatValues, Array);
  const narrowed = util.convertArray(floatValues, Uint8Array);
  result["AnimationUtils.convertArray"] = [
    floatValues[0],
    ordinary[2],
    Array.isArray(ordinary),
    narrowed[2],
    util.convertArray(floatValues, Float32Array) === floatValues,
    util.convertArray(null, Array) === null
  ];
  result["AnimationUtils.isTypedArray"] = [
    util.isTypedArray(sourceNumbers),
    util.isTypedArray(floatValues),
    util.isTypedArray(narrowed),
    util.isTypedArray(new DataView(new ArrayBuffer(8))),
    util.isTypedArray({ BYTES_PER_ELEMENT: 4 }),
    util.isTypedArray(null)
  ];
  const timed: any = new THREE.NumberKeyframeTrack(".x", floatValues, floatValues);
  const independent = timed.clone();
  timed.shift(1);
  result["KeyframeTrack.prototype.TimeBufferType"] = [
    timed.TimeBufferType === Float32Array,
    timed.times === floatValues,
    timed.times[0],
    independent.times[0],
    timed.times !== independent.times
  ];
  result["KeyframeTrack.prototype.ValueBufferType"] = [
    timed.ValueBufferType === Float32Array,
    timed.values === floatValues,
    independent.values[0],
    timed.values[0],
    timed.values !== independent.values
  ];
  const flags = [true, false],
    labels = ["north", "south"];
  const flagTrack: any = new THREE.BooleanKeyframeTrack(".visible", [0, 1], flags);
  const labelTrack: any = new THREE.StringKeyframeTrack(".name", [0, 1], labels);
  flags[1] = true;
  labels[0] = "east";
  result["BooleanKeyframeTrack.prototype.ValueBufferType"] = [
    flagTrack.ValueBufferType === Array,
    flagTrack.values === flags,
    flagTrack.values[1],
    flagTrack.clone().values !== flags
  ];
  result["StringKeyframeTrack.prototype.ValueBufferType"] = [
    labelTrack.ValueBufferType === Array,
    labelTrack.values === labels,
    labelTrack.values[0],
    labelTrack.clone().values !== labels
  ];
  const clip = new THREE.AnimationClip("walk", -1, [vector]);
  const second = clip.clone();
  second.tracks[0].scale(2);
  second.resetDuration();
  result.AnimationClip = [
    clip.duration,
    second.duration,
    second.validate(),
    second.tracks[0] === vector
  ];
  const object = new THREE.Group();
  object.position.set(4, 5, 6);
  const binding = new THREE.PropertyBinding(object, ".position[x]");
  const storage: number[] = [0, 0];
  binding.getValue(storage, 1);
  binding.setValue([12], 0);
  const tableTarget: any = new THREE.Object3D();
  tableTarget.weights = [2, 3];
  const dispatch: any = new THREE.PropertyBinding(tableTarget, ".weights");
  const types = dispatch.BindingType,
    modes = dispatch.Versioning;
  dispatch.bind();
  const dataOut = [-1, -2, -3, -4];
  dispatch.getValue(dataOut, 1);
  const beforeDispatch = dataOut.slice();
  tableTarget.matrixWorldNeedsUpdate = false;
  dispatch.setValue([0, 7, 8], 1);
  const dirtyTarget = tableTarget.matrixWorldNeedsUpdate;
  const component: any = new THREE.PropertyBinding(tableTarget, ".position[z]");
  component.bind();
  component.setValue([1, 6], 1);
  const allAxes: any = new THREE.PropertyBinding(tableTarget, ".position");
  allAxes.bind();
  allAxes.getValue(dataOut, 1);
  const coat = new THREE.MeshBasicMaterial();
  const opacity: any = new THREE.PropertyBinding(coat as any, ".opacity");
  opacity.bind();
  const oldVersion = coat.version;
  opacity.setValue([0, 0.25], 1);
  const plain: any = { name: "plain", weight: 4 };
  const scalar: any = new THREE.PropertyBinding(plain, ".weight");
  scalar.bind();
  scalar.setValue([12], 0);
  result["PropertyBinding.prototype.BindingType"] = [
    types.Direct,
    types.EntireArray,
    types.ArrayElement,
    types.HasFromToArray,
    dispatch.getValue === dispatch.GetterByBindingType[types.EntireArray]
  ];
  result["PropertyBinding.prototype.Versioning"] = [
    modes.None,
    modes.NeedsUpdate,
    modes.MatrixWorldNeedsUpdate,
    dirtyTarget,
    coat.version - oldVersion,
    plain.weight,
    plain.matrixWorldNeedsUpdate === undefined
  ];
  result["PropertyBinding.prototype.GetterByBindingType"] = [
    beforeDispatch,
    dataOut,
    component.getValue === component.GetterByBindingType[types.ArrayElement],
    allAxes.getValue === allAxes.GetterByBindingType[types.HasFromToArray]
  ];
  result["PropertyBinding.prototype.SetterByBindingTypeAndVersioning"] = [
    tableTarget.weights,
    coat.opacity,
    opacity.setValue ===
      opacity.SetterByBindingTypeAndVersioning[types.Direct][modes.NeedsUpdate],
    scalar.setValue ===
      scalar.SetterByBindingTypeAndVersioning[types.Direct][modes.None],
    component.setValue ===
      component.SetterByBindingTypeAndVersioning[types.ArrayElement][
        modes.MatrixWorldNeedsUpdate
      ]
  ];
  result.PropertyBinding = [storage[1], object.position.x];
  const property = new THREE.PropertyMixer(binding, "number", 1);
  property.saveOriginalState();
  property.buffer[0] = 4;
  property.accumulate(0, 0.25);
  property.apply(0);
  const blended = object.position.x;
  property.restoreOriginalState();
  result.PropertyMixer = [blended, object.position.x];
  const other = new THREE.Group();
  const group = new THREE.AnimationObjectGroup(object, other);
  group.remove(other);
  const active = group.stats.objects.inUse;
  group.add(other);
  group.uncache(object);
  result.AnimationObjectGroup = [
    active,
    group.stats.objects.total,
    group.stats.objects.inUse
  ];
  const mixer = new THREE.AnimationMixer(object);
  const action = mixer.clipAction(clip).play();
  mixer.update(0.5);
  const pose = object.position.toArray();
  action.paused = true;
  mixer.update(0.25);
  const paused = object.position.toArray();
  action.paused = false;
  action.setDuration(1);
  mixer.update(1);
  const looped = object.position.toArray();
  result.AnimationAction = [
    pose,
    paused,
    looped,
    action.isRunning(),
    action.getEffectiveTimeScale()
  ];
  const duet = mixer.clipAction(second).setEffectiveWeight(0.5).play();
  action.setEffectiveWeight(0.5);
  mixer.setTime(0.5);
  const pair = object.position.toArray();
  duet.stop();
  mixer.stopAllAction();
  result.AnimationMixer = [
    pair,
    object.position.toArray(),
    mixer.time,
    action.isScheduled(),
    mixer.existingAction(clip) === action
  ];
  result["Interpolant.prototype.evaluate"] = [
    base.evaluate(5)[0],
    base.evaluate(-1)[0]
  ];
  result["Interpolant.instance.parameterPositions"] = [
    base.parameterPositions[1],
    base.parameterPositions[2]
  ];
  result["Interpolant.instance.sampleValues"] = [
    base.sampleValues[0],
    base.sampleValues[2]
  ];
  result["Interpolant.instance.valueSize"] = base.valueSize;
  result["Interpolant.instance.resultBuffer"] = [
    base.evaluate(4) === base.resultBuffer,
    base.resultBuffer[0]
  ];
  result["AnimationUtils.getKeyframeOrder"] = [
    THREE.AnimationUtils.getKeyframeOrder([2, -1, 0, 2]),
    THREE.AnimationUtils.getKeyframeOrder([]),
    THREE.AnimationUtils.getKeyframeOrder([5]),
    THREE.AnimationUtils.getKeyframeOrder([-2, -1, -1, 2, 3]),
    THREE.AnimationUtils.getKeyframeOrder([3, 2, 1, 0, -1, -2, -3]),
    THREE.AnimationUtils.getKeyframeOrder([5, 5, 2, 2, 1, 1, 5, 2, 1])
  ];
  result["AnimationUtils.sortedArray"] = THREE.AnimationUtils.sortedArray(
    [1, 2, 3, 4, 5, 6],
    2,
    [2, 0, 1]
  );
  const keys = new THREE.KeyframeTrack(".weight", [0, 1, 2, 4], [2, 2, 2, 6]);
  result["KeyframeTrack.instance.name"] = keys.name;
  result["KeyframeTrack.instance.times"] = [
    keys.times.length,
    keys.times[1],
    keys.times[3]
  ];
  result["KeyframeTrack.instance.values"] = [
    keys.values.length,
    keys.values[0],
    keys.values[3]
  ];
  result["KeyframeTrack.prototype.getValueSize"] = [
    keys.getValueSize(),
    vector.getValueSize()
  ];
  result["KeyframeTrack.prototype.getInterpolation"] = [
    keys.getInterpolation(),
    on.getInterpolation()
  ];
  result["KeyframeTrack.prototype.setInterpolation"] = [
    keys.setInterpolation(THREE.InterpolateDiscrete) === keys,
    keys.getInterpolation(),
    keys.createInterpolant().evaluate(3)[0]
  ];
  const shifted = keys.clone();
  result["KeyframeTrack.prototype.shift"] = [
    shifted.shift(2) === shifted,
    shifted.times[0],
    shifted.times[3]
  ];
  result["KeyframeTrack.prototype.clone"] = [
    shifted !== keys,
    shifted.times !== keys.times,
    shifted.values !== keys.values,
    keys.times[0],
    shifted.getInterpolation()
  ];
  result["KeyframeTrack.prototype.scale"] = [
    shifted.scale(0.25) === shifted,
    shifted.times[0],
    shifted.times[3]
  ];
  result["KeyframeTrack.prototype.trim"] = [
    shifted.trim(0.75, 1) === shifted,
    shifted.times.length,
    shifted.times[0],
    shifted.times[1],
    shifted.values.length
  ];
  result["KeyframeTrack.prototype.validate"] = [keys.validate(), shifted.validate()];
  result["KeyframeTrack.prototype.optimize"] = [
    keys.optimize() === keys,
    keys.times.length,
    keys.times[1],
    keys.values[2]
  ];
  result["KeyframeTrack.prototype.ValueTypeName"] = track.ValueTypeName;
  result["NumberKeyframeTrack.prototype.ValueTypeName"] = number.ValueTypeName;
  result["VectorKeyframeTrack.prototype.ValueTypeName"] = vector.ValueTypeName;
  result["ColorKeyframeTrack.prototype.ValueTypeName"] = color.ValueTypeName;
  result["BooleanKeyframeTrack.prototype.ValueTypeName"] = on.ValueTypeName;
  result["QuaternionKeyframeTrack.prototype.ValueTypeName"] = orientation.ValueTypeName;
  result["StringKeyframeTrack.prototype.ValueTypeName"] = name.ValueTypeName;

  result["KeyframeTrack.prototype.DefaultInterpolation"] = [
    track.DefaultInterpolation,
    keys.DefaultInterpolation,
    keys.getInterpolation()
  ];
  result["BooleanKeyframeTrack.prototype.DefaultInterpolation"] = [
    on.DefaultInterpolation,
    on.getInterpolation()
  ];
  result["StringKeyframeTrack.prototype.DefaultInterpolation"] = [
    name.DefaultInterpolation,
    name.getInterpolation()
  ];
  result["KeyframeTrack.toJSON"] = [
    THREE.KeyframeTrack.toJSON(keys),
    THREE.KeyframeTrack.toJSON(on),
    THREE.KeyframeTrack.toJSON(orientation)
  ];
  const flattenTimes = [-1],
    flattened = [6, 7, 8];
  const positions: any = [
    { time: 0 },
    { time: 1, pos: new THREE.Vector3(1, 0, -1) },
    { time: 2 },
    { time: 4, pos: new THREE.Vector3(4, 5, 8) }
  ];
  THREE.AnimationUtils.flattenJSON(positions, flattenTimes, flattened, "pos");
  result["AnimationUtils.flattenJSON"] = [flattenTimes, flattened];
  const dataClip = new THREE.AnimationClip("intro", -1, [
    vector,
    on,
    name,
    number.clone().setInterpolation(THREE.InterpolateSmooth)
  ]);
  dataClip.userData = { labels: ["fade", "move"], speed: 3 };
  const clonedClip = dataClip.clone();
  const clonedLabels: any = clonedClip.userData.labels;
  clonedLabels.push("hold");
  result["AnimationClip.instance.userData"] = [
    dataClip.userData,
    clonedClip.userData,
    clonedClip.uuid !== dataClip.uuid
  ];
  const encodedClip = THREE.AnimationClip.toJSON(dataClip);
  const sameId = encodedClip.uuid === dataClip.uuid;
  encodedClip.uuid = "clip-1";
  const decodedClip = THREE.AnimationClip.parse(encodedClip);
  result["AnimationClip.toJSON"] = [sameId, encodedClip];
  result["AnimationClip.prototype.toJSON"] = decodedClip.toJSON();
  const keyData: any = {
    name: "timed",
    duration: -1,
    uuid: "clip-2",
    fps: 4,
    tracks: [
      {
        name: ".position",
        type: "Vector3",
        keys: [
          { time: 0, value: [0, 1, 2] },
          { time: 4 },
          { time: 8, value: [2, 3, 4] }
        ]
      },
      {
        name: ".opacity",
        type: "FLOAT",
        keys: [
          { time: 0, value: 0 },
          { time: 4, value: 1 }
        ]
      },
      { name: ".visible", type: "boolean", times: [0, 4], values: [false, true] }
    ]
  };
  const timedClip = THREE.AnimationClip.parse(keyData);
  let badData = false,
    badType = false;
  try {
    THREE.AnimationClip.parse({ name: "bad", tracks: [], userData: "{" } as any);
  } catch {
    badData = true;
  }
  try {
    THREE.AnimationClip.parse({
      name: "bad",
      tracks: [{ type: "unsupported" }]
    } as any);
  } catch {
    badType = true;
  }
  result["AnimationClip.parse"] = [
    timedClip.toJSON(),
    timedClip.tracks[0].createInterpolant().evaluate(1)[2],
    decodedClip.userData,
    keyData.tracks[0].times,
    badData,
    badType
  ];
  const clipOwner: any = { animations: [dataClip, timedClip] };
  const original = THREE.AnimationClip.findByName(clipOwner, "intro");
  clipOwner.geometry = { animations: [decodedClip] };
  result["AnimationClip.findByName"] = [
    original === dataClip,
    THREE.AnimationClip.findByName(clipOwner, "intro") === decodedClip,
    THREE.AnimationClip.findByName([dataClip, decodedClip], "intro") === dataClip,
    THREE.AnimationClip.findByName(clipOwner, "timed") === null
  ];

  const repeated = new THREE.NumberKeyframeTrack(
    ".position[x]",
    [-1, 0, 1, 2, 3, 4],
    [4, 8, 8, 8, 12, 16]
  );
  const short = new THREE.AnimationClip("held", 3, [repeated]);
  result["AnimationClip.instance.uuid"] = [
    clip.uuid.length,
    clip.uuid[14],
    clip.uuid !== second.uuid,
    clip.uuid !== short.uuid
  ];
  result["AnimationClip.instance.tracks"] = [
    short.tracks.length,
    short.tracks[0] === repeated
  ];
  result["AnimationClip.instance.blendMode"] = short.blendMode;
  result["AnimationClip.instance.name"] = short.name;
  result["AnimationClip.instance.duration"] = [short.duration, clip.duration];
  result["AnimationClip.prototype.clone"] = [
    second !== clip,
    second.tracks !== clip.tracks,
    second.tracks[0] !== clip.tracks[0],
    second.tracks[0].times[1],
    clip.tracks[0].times[1]
  ];
  result["AnimationClip.prototype.trim"] = [
    short.trim() === short,
    repeated.times.length,
    repeated.times[0],
    repeated.times[3]
  ];
  result["AnimationClip.prototype.optimize"] = [
    short.optimize() === short,
    repeated.times.length,
    repeated.times[1],
    repeated.values[2]
  ];
  result["AnimationClip.prototype.validate"] = short.validate();
  repeated.shift(2);
  result["AnimationClip.prototype.resetDuration"] = [
    short.resetDuration() === short,
    short.duration
  ];

  const arm = new THREE.Group();
  arm.name = "arm";
  arm.position.z = 8;
  other.add(arm);
  const path = new THREE.PropertyBinding(other, "arm.position[z]");
  result["PropertyBinding.instance.path"] = path.path;
  result["PropertyBinding.instance.rootNode"] = path.rootNode === other;
  path.bind();
  const output = [-1, -1];
  path.getValue(output, 1);
  result["PropertyBinding.prototype.bind"] = [output[0], output[1]];
  path.setValue([0, 14], 1);
  result["PropertyBinding.instance.setValue"] = arm.position.z;
  path.getValue(output, 0);
  result["PropertyBinding.instance.getValue"] = [output[0], output[1]];
  path.unbind();
  other.remove(arm);
  const replacement = new THREE.Group();
  replacement.name = "arm";
  other.add(replacement);
  path.setValue([6], 0);
  result["PropertyBinding.prototype.unbind"] = [arm.position.z, replacement.position.z];
  const rigRoot: any = new THREE.Group();
  const rigChild: any = new THREE.Group();
  rigChild.name = "arm.segment";
  rigRoot.add(rigChild);
  const finger = new THREE.Bone();
  finger.name = "Finger.1";
  rigRoot.skeleton = new THREE.Skeleton([finger]);
  rigChild.material = { materials: [{ opacity: 1 }, { opacity: 0.8 }] };
  rigChild.geometry = { morphAttributes: {} };
  rigChild.morphTargetDictionary = { blink: 1 };
  rigChild.morphTargetInfluences = [0, 0];
  const paths = [
    ".position[x]",
    "body/upper:arm.segment.material.opacity",
    "arm.segment.materials[1].opacity",
    ".bones[Finger.1].position[z]",
    "body/腕.左.map.offset[y]",
    "arm.segment.morphTargetInfluences[blink]"
  ];
  const fragments = paths.map((value: string) =>
    THREE.PropertyBinding.parseTrackName(value)
  );
  const invalidTracks = [];
  for (const invalid of ["", "single", "x.", ".position[]", "a[b].x"]) {
    try {
      THREE.PropertyBinding.parseTrackName(invalid);
      invalidTracks.push(false);
    } catch {
      invalidTracks.push(true);
    }
  }
  // JSON drops undefined object members. Preserve both their presence and type.
  function describePath(fields: any) {
    return Object.keys(fields)
      .sort()
      .map((key: string) => [
        key,
        typeof fields[key],
        fields[key] === undefined ? null : fields[key]
      ]);
  }
  result["PropertyBinding.parseTrackName"] = [
    fragments.map(describePath),
    invalidTracks
  ];
  result["PropertyBinding.sanitizeNodeName"] = [
    THREE.PropertyBinding.sanitizeNodeName("A [left].b:one/two\t3"),
    THREE.PropertyBinding.sanitizeNodeName("腕.左\u00a0手 /🎵")
  ];
  result["PropertyBinding.findNode"] = [
    THREE.PropertyBinding.findNode(rigRoot, -1) === rigRoot,
    THREE.PropertyBinding.findNode(rigRoot, ".") === rigRoot,
    THREE.PropertyBinding.findNode(rigRoot, "arm.segment") === rigChild,
    THREE.PropertyBinding.findNode(rigRoot, rigChild.uuid) === rigChild,
    THREE.PropertyBinding.findNode(rigRoot, "Finger.1") === finger,
    THREE.PropertyBinding.findNode(rigRoot, "absent") === null
  ];
  const materialPath = new THREE.PropertyBinding(rigRoot, paths[2], fragments[2]);
  const bonePath = new THREE.PropertyBinding(rigRoot, paths[3]);
  const morphPath = new THREE.PropertyBinding(rigRoot, paths[5]);
  materialPath.setValue([0.25], 0);
  finger.matrixWorldNeedsUpdate = false;
  bonePath.setValue([7], 0);
  morphPath.setValue([0.75], 0);
  result["PropertyBinding.instance.parsedPath"] = [
    materialPath.parsedPath === fragments[2],
    describePath(bonePath.parsedPath),
    rigChild.material.materials[1].opacity,
    finger.position.z,
    finger.matrixWorldNeedsUpdate,
    rigChild.morphTargetInfluences
  ];
  const nodeMatch = morphPath.node === rigChild;
  morphPath.unbind();
  const cleared = morphPath.node === null;
  morphPath.bind();
  result["PropertyBinding.instance.node"] = [
    nodeMatch,
    cleared,
    morphPath.node === rigChild,
    bonePath.node === rigRoot
  ];
  const weight = new THREE.PropertyMixer(path, "number", 1);
  result["PropertyMixer.instance.binding"] = weight.binding === path;
  result["PropertyMixer.instance.valueSize"] = weight.valueSize;
  weight.saveOriginalState();
  result["PropertyMixer.prototype.saveOriginalState"] = [
    weight.buffer[1],
    weight.buffer[2],
    weight.buffer[3]
  ];
  weight.buffer[0] = 10;
  weight.accumulate(0, 0.25);
  result["PropertyMixer.instance.cumulativeWeight"] = weight.cumulativeWeight;
  weight.buffer[0] = 18;
  weight.accumulate(0, 0.25);
  result["PropertyMixer.prototype.accumulate"] = [
    weight.buffer[1],
    weight.cumulativeWeight
  ];
  result["PropertyMixer.instance.buffer"] = [
    weight.buffer.length,
    weight.buffer[0],
    weight.buffer[3]
  ];
  weight.apply(0);
  result["PropertyMixer.prototype.apply"] = [
    replacement.position.z,
    weight.cumulativeWeight
  ];
  weight.restoreOriginalState();
  result["PropertyMixer.prototype.restoreOriginalState"] = replacement.position.z;
  const selected = new THREE.AnimationObjectGroup(arm, replacement, object);
  result["AnimationObjectGroup.instance.uuid"] = [
    selected.uuid.length,
    selected.uuid[14],
    selected.uuid !== group.uuid
  ];
  result["AnimationObjectGroup.instance.isAnimationObjectGroup"] =
    selected.isAnimationObjectGroup;
  selected.remove(arm, object);
  const cachedActive = selected.stats.objects.inUse;
  selected.add(arm);
  const reactivated = selected.stats.objects.inUse;
  selected.uncache(object);
  group.add(object);
  result["AnimationObjectGroup.prototype.add"] = [
    group.stats.objects.total,
    group.stats.objects.inUse
  ];
  group.remove(other);
  result["AnimationObjectGroup.prototype.remove"] = [
    group.stats.objects.total,
    group.stats.objects.inUse
  ];
  group.uncache(other);
  result["AnimationObjectGroup.prototype.uncache"] = [
    group.stats.objects.total,
    group.stats.objects.inUse
  ];
  result["AnimationObjectGroup.instance.stats"] = [
    cachedActive,
    reactivated,
    selected.stats.objects.total,
    selected.stats.objects.inUse,
    active,
    group.stats.objects.inUse
  ];

  const playback = new THREE.AnimationMixer(arm);
  result["AnimationMixer.prototype.getRoot"] = playback.getRoot() === arm;
  const absent = playback.existingAction(clip) === null;
  const run = playback.clipAction(clip);
  result["AnimationMixer.prototype.clipAction"] = [
    run === playback.clipAction(clip),
    run !== action
  ];
  result["AnimationMixer.prototype.existingAction"] = [
    absent,
    playback.existingAction(clip) === run
  ];
  result["AnimationAction.prototype.getMixer"] = run.getMixer() === playback;
  result["AnimationAction.prototype.getClip"] = run.getClip() === clip;
  result["AnimationAction.prototype.getRoot"] = run.getRoot() === arm;
  const scheduled = run.isScheduled();
  result["AnimationAction.prototype.play"] = [run.play() === run, run.isRunning()];
  result["AnimationAction.prototype.isScheduled"] = [scheduled, run.isScheduled()];
  result["AnimationAction.prototype.setDuration"] = [
    run.setDuration(4) === run,
    run.timeScale
  ];
  result["AnimationAction.prototype.setEffectiveTimeScale"] = [
    run.setEffectiveTimeScale(2) === run,
    run.timeScale
  ];
  result["AnimationAction.prototype.getEffectiveTimeScale"] =
    run.getEffectiveTimeScale();
  result["AnimationAction.instance.timeScale"] = run.timeScale;
  result["AnimationAction.prototype.setEffectiveWeight"] = [
    run.setEffectiveWeight(0.75) === run,
    run.weight
  ];
  result["AnimationAction.prototype.getEffectiveWeight"] = run.getEffectiveWeight();
  result["AnimationAction.instance.weight"] = run.weight;
  result["AnimationAction.prototype.setLoop"] = [
    run.setLoop(THREE.LoopOnce, 1) === run,
    run.loop,
    run.repetitions
  ];
  result["AnimationAction.instance.loop"] = [run.loop, action.loop];
  result["AnimationAction.instance.repetitions"] = run.repetitions;
  run.clampWhenFinished = true;
  result["AnimationAction.instance.clampWhenFinished"] = [
    run.clampWhenFinished,
    action.clampWhenFinished
  ];
  playback.timeScale = 0.5;
  result["AnimationMixer.instance.timeScale"] = playback.timeScale;
  result["AnimationMixer.prototype.update"] = [
    playback.update(0.5) === playback,
    arm.position.toArray(),
    run.time
  ];
  result["AnimationMixer.instance.time"] = playback.time;
  result["AnimationAction.instance.time"] = run.time;
  const running = run.isRunning();
  playback.update(3);
  result["AnimationAction.prototype.isRunning"] = [running, run.isRunning()];
  result["AnimationAction.instance.paused"] = [
    run.paused,
    run.time,
    arm.position.toArray()
  ];
  result["AnimationAction.instance.enabled"] = run.enabled;
  result["AnimationAction.prototype.reset"] = [
    run.reset() === run,
    run.time,
    run.paused,
    run.enabled
  ];
  result["AnimationMixer.prototype.setTime"] = [
    playback.setTime(0.25) === playback,
    playback.time,
    run.time,
    arm.position.toArray()
  ];
  result["AnimationAction.prototype.stop"] = [
    run.stop() === run,
    run.isScheduled(),
    arm.position.toArray()
  ];
  run.play();
  playback.update(0.5);
  result["AnimationMixer.prototype.stopAllAction"] = [
    playback.stopAllAction() === playback,
    run.isScheduled(),
    arm.position.toArray()
  ];
  result["Interpolant.instance.settings"] = base.settings;
  result["Interpolant.instance.DefaultSettings_"] = [
    Object.keys(base.DefaultSettings_),
    cubic.DefaultSettings_.endingStart,
    cubic.DefaultSettings_.endingEnd
  ];
  const originalSettings = base.getSettings_() === base.DefaultSettings_;
  const interpolationOptions = {
    endingStart: THREE.ZeroSlopeEnding,
    endingEnd: THREE.WrapAroundEnding
  };
  base.settings = interpolationOptions;
  result["Interpolant.prototype.getSettings_"] = [
    originalSettings,
    base.getSettings_() === interpolationOptions
  ];
  result["Interpolant.prototype.copySampleValue_"] = [
    base.copySampleValue_(1) === base.resultBuffer,
    base.resultBuffer[0],
    base.copySampleValue_(2)[0]
  ];
  cubic.settings = interpolationOptions;
  result["Interpolant.prototype.intervalChanged_"] = [
    base.intervalChanged_(1, 0, 1) === undefined,
    cubic.intervalChanged_(1, 0, 1) === undefined,
    cubic.interpolate_(1, 0, 0.25, 1)[0]
  ];
  let abstractRejected = false;
  try {
    base.interpolate_(1, 0, 0.25, 1);
  } catch {
    abstractRejected = true;
  }
  result["Interpolant.prototype.interpolate_"] = [
    abstractRejected,
    linear.interpolate_(1, 0, 0.25, 1)[1],
    step.interpolate_(1, 0, 0.8, 1)[0],
    cubic.evaluate(3.5)[0]
  ];
  // Call individual interpolation methods with caller-owned result buffers.
  const direct = new THREE.CubicInterpolant([0, 1, 3, 4], [3, 6, 2, 8], 1);
  result["CubicInterpolant.instance.DefaultSettings_"] = [
    direct.DefaultSettings_,
    direct.DefaultSettings_ === direct.getSettings_()
  ];
  const beginning = direct.intervalChanged_(1, 0, 1);
  const firstSample = direct.interpolate_(1, 0, 0.5, 1)[0];
  direct.settings = interpolationOptions;
  direct.intervalChanged_(1, 0, 1);
  result["CubicInterpolant.prototype.intervalChanged_"] = [
    beginning === undefined,
    firstSample,
    direct.interpolate_(1, 0, 0.5, 1)[0]
  ];
  direct.intervalChanged_(3, 3, 4);
  result["CubicInterpolant.prototype.interpolate_"] = [
    direct.interpolate_(3, 3, 3.75, 4) === direct.resultBuffer,
    direct.resultBuffer[0]
  ];
  result["DiscreteInterpolant.prototype.interpolate_"] = [
    step.interpolate_(2, 1, 2.99, 3) === step.resultBuffer,
    step.resultBuffer[0]
  ];
  result["LinearInterpolant.prototype.interpolate_"] = [
    linear.interpolate_(2, 1, 1.5, 3) === linear.resultBuffer,
    linear.resultBuffer.slice()
  ];
  result["QuaternionLinearInterpolant.prototype.interpolate_"] = [
    q.interpolate_(1, 0, 0.25, 1) === q.resultBuffer,
    q.resultBuffer.map((v: number) => Math.round(v * 1e9))
  ];
  const factories: any = new THREE.NumberKeyframeTrack(
    ".weight",
    [0, 1, 3, 4],
    [3, 6, 2, 8]
  );
  const destination = [0, 88];
  const discrete = factories.InterpolantFactoryMethodDiscrete(destination);
  result["KeyframeTrack.prototype.InterpolantFactoryMethodDiscrete"] = [
    discrete.evaluate(2) === destination,
    destination.slice(),
    factories.getInterpolation()
  ];
  const interpolated = factories.InterpolantFactoryMethodLinear(destination);
  result["KeyframeTrack.prototype.InterpolantFactoryMethodLinear"] = [
    interpolated.evaluate(2) === destination,
    destination.slice(),
    factories.createInterpolant === factories.InterpolantFactoryMethodLinear
  ];
  const curveSampler = factories.InterpolantFactoryMethodSmooth(destination);
  factories.setInterpolation(THREE.InterpolateSmooth);
  result["KeyframeTrack.prototype.InterpolantFactoryMethodSmooth"] = [
    curveSampler.evaluate(2) === destination,
    destination.slice(),
    factories.createInterpolant === factories.InterpolantFactoryMethodSmooth,
    factories.getInterpolation()
  ];
  const rotations: any = orientation;
  const quaternionResult = [0, 0, 0, 0];
  const spherical = rotations.InterpolantFactoryMethodLinear(quaternionResult);
  result["QuaternionKeyframeTrack.prototype.InterpolantFactoryMethodLinear"] = [
    spherical.evaluate(0.25) === quaternionResult,
    quaternionResult.map((v: number) => Math.round(v * 1e9)),
    rotations.createInterpolant === rotations.InterpolantFactoryMethodLinear
  ];
  result["PropertyMixer.instance.referenceCount"] = weight.referenceCount;
  result["PropertyMixer.instance.useCount"] = weight.useCount;
  weight.saveOriginalState();
  weight.buffer[0] = 16;
  weight.accumulateAdditive(0.5);
  const addedWeight = weight.cumulativeWeightAdditive;
  weight.buffer[0] = -4;
  weight.accumulateAdditive(0.25);
  const addedValue = weight.buffer[4];
  weight.apply(1);
  const rotationTarget: any = new THREE.Group();
  rotationTarget.orientation = [0, 0, 0, 1];
  const rotationMixer = new THREE.PropertyMixer(
    new THREE.PropertyBinding(rotationTarget, ".orientation"),
    "quaternion",
    4
  );
  rotationMixer.saveOriginalState();
  rotationMixer.buffer[2] = 1;
  rotationMixer.accumulateAdditive(0.5);
  rotationMixer.apply(0);
  result["PropertyMixer.prototype.accumulateAdditive"] = [
    rotationTarget.orientation.map((value: number) => Math.round(value * 1e9)),
    addedValue,
    replacement.position.z
  ];
  result["PropertyMixer.instance.cumulativeWeightAdditive"] = [
    addedWeight,
    weight.cumulativeWeightAdditive
  ];
  weight.restoreOriginalState();
  selected.remove(arm);
  const inCache = selected.nCachedObjects_;
  selected.add(arm);
  result["AnimationObjectGroup.instance.nCachedObjects_"] = [
    inCache,
    selected.nCachedObjects_
  ];

  const actor = new THREE.Group();
  actor.position.set(8, 10, 12);
  const timeline = new THREE.AnimationMixer(actor);
  const walk = timeline.clipAction(clip);
  const stroll = timeline.clipAction(second);
  const transition = (seconds: number) => {
    timeline.update(seconds);
    return [
      walk.time,
      walk.isRunning(),
      walk.enabled,
      walk.paused,
      walk.getEffectiveWeight(),
      walk.getEffectiveTimeScale(),
      actor.position.toArray()
    ];
  };
  result["AnimationAction.prototype.startAt"] = [
    walk.startAt(1).play() === walk,
    walk.isScheduled(),
    walk.isRunning(),
    transition(0.25),
    transition(1)
  ];
  result["AnimationAction.prototype.fadeIn"] = [
    walk.fadeIn(1) === walk,
    transition(0.25),
    transition(0.25)
  ];
  result["AnimationAction.prototype.stopFading"] = [
    walk.stopFading() === walk,
    transition(0.125)
  ];
  result["AnimationAction.prototype.warp"] = [
    walk.warp(0.5, 1.5, 1) === walk,
    transition(0.25),
    transition(0.5),
    transition(0.5),
    walk.timeScale
  ];
  walk.warp(1, 0, 1);
  result["AnimationAction.prototype.stopWarping"] = [
    walk.stopWarping() === walk,
    transition(0.25)
  ];
  result["AnimationAction.prototype.syncWith"] = [
    stroll.warp(1, 0, 0.5).syncWith(walk) === stroll,
    stroll.time,
    stroll.timeScale
  ];
  result["AnimationAction.prototype.halt"] = [
    walk.halt(0.5) === walk,
    transition(0.25),
    transition(0.25),
    transition(0.25)
  ];
  walk.reset().setEffectiveTimeScale(1);
  result["AnimationAction.prototype.fadeOut"] = [
    walk.fadeOut(0.5) === walk,
    transition(0.25),
    transition(0.25),
    transition(0.25)
  ];
  walk.reset();
  stroll.reset().setEffectiveTimeScale(1).play();
  const cross = (dt: number) => [
    transition(dt),
    stroll.time,
    stroll.getEffectiveWeight(),
    stroll.getEffectiveTimeScale(),
    stroll.enabled
  ];
  result["AnimationAction.prototype.crossFadeFrom"] = [
    stroll.crossFadeFrom(walk, 1, true) === stroll,
    cross(0.25),
    cross(0.5),
    cross(0.5)
  ];
  walk.reset();
  result["AnimationAction.prototype.crossFadeTo"] = [
    stroll.crossFadeTo(walk, 1, false) === walk,
    cross(0.25),
    cross(0.75),
    cross(0.25)
  ];
  timeline.stopAllAction();
  const extra = new THREE.AnimationClip(
    "extra",
    2,
    [vector.clone()],
    THREE.AdditiveAnimationBlendMode
  );
  const layered = timeline.clipAction(extra).setEffectiveWeight(0.5).play();
  timeline.update(0.5);
  const modeMixer = new THREE.AnimationMixer(actor);
  const regular = modeMixer.clipAction(clip);
  const addMode = modeMixer.clipAction(clip, actor, THREE.AdditiveAnimationBlendMode);
  result["AnimationAction.instance.blendMode"] = [
    regular !== addMode,
    modeMixer.existingAction(clip) === addMode,
    addMode.blendMode,
    walk.blendMode,
    layered.blendMode,
    actor.position.toArray()
  ];
  timeline.stopAllAction();
  const smooth = new THREE.NumberKeyframeTrack(
    ".position[x]",
    [0, 1, 2],
    [1, 9, 5],
    THREE.InterpolateSmooth
  );
  const ease = new THREE.AnimationClip("ease", 2, [smooth]);
  const endpoints = (slope: boolean) => {
    const stepper = new THREE.AnimationMixer(actor),
      curve = stepper.clipAction(ease).setLoop(THREE.LoopOnce, 1);
    const initial = [curve.zeroSlopeAtStart, curve.zeroSlopeAtEnd];
    curve.zeroSlopeAtStart = slope;
    curve.zeroSlopeAtEnd = slope;
    curve.play();
    stepper.update(0.25);
    const begin = actor.position.x;
    stepper.update(1.5);
    const finish = actor.position.x;
    stepper.stopAllAction();
    return [initial[0], initial[1], begin, finish];
  };
  const eased = endpoints(true),
    straight = endpoints(false);
  result["AnimationAction.instance.zeroSlopeAtStart"] = [
    eased[0],
    eased[2],
    straight[2]
  ];
  result["AnimationAction.instance.zeroSlopeAtEnd"] = [eased[1], eased[3], straight[3]];
  const otherRoot = new THREE.Group();
  const scoped = timeline.clipAction(clip, otherRoot).play();
  walk.play();
  timeline.update(0.25);
  timeline.uncacheAction(clip, otherRoot);
  result["AnimationMixer.prototype.uncacheAction"] = [
    scoped.isScheduled(),
    timeline.existingAction(clip, otherRoot) === null,
    timeline.existingAction(clip) === walk,
    otherRoot.position.toArray()
  ];
  const renewed = timeline.clipAction(clip, otherRoot).play();
  timeline.uncacheClip(clip);
  result["AnimationMixer.prototype.uncacheClip"] = [
    renewed !== scoped,
    renewed.isScheduled(),
    walk.isScheduled(),
    scoped.isScheduled(),
    timeline.existingAction(clip) === null,
    timeline.existingAction(clip, otherRoot) === null,
    actor.position.toArray()
  ];
  const retained = timeline.clipAction(extra, otherRoot);
  timeline.uncacheRoot(actor);
  result["AnimationMixer.prototype.uncacheRoot"] = [
    timeline.existingAction(extra) === null,
    timeline.existingAction(second) === null,
    timeline.existingAction(extra, otherRoot) === retained
  ];
  function unsupported(track: any, mode: number) {
    const initial = track.createInterpolant;
    track.setInterpolation(mode);
    return [
      initial === track.createInterpolant,
      track.getInterpolation(),
      Array.from(track.createInterpolant().evaluate(0.25))
    ];
  }
  for (const flag of [true, false]) {
    const key = flag ? "BooleanKeyframeTrack" : "StringKeyframeTrack";
    const track = flag ? on : name;
    result[key + ".prototype.InterpolantFactoryMethodLinear"] = unsupported(
      track,
      THREE.InterpolateLinear
    );
    result[key + ".prototype.InterpolantFactoryMethodSmooth"] = unsupported(
      track,
      THREE.InterpolateSmooth
    );
  }
  result["QuaternionKeyframeTrack.prototype.InterpolantFactoryMethodSmooth"] =
    unsupported(orientation, THREE.InterpolateSmooth);
  function clipState(c: any) {
    return [
      c.name,
      c.duration,
      c.blendMode,
      c.tracks.map((t: any) => [
        t.name,
        t.ValueTypeName,
        Array.from(t.times),
        Array.from(t.values)
      ])
    ];
  }
  const frames = [
    { name: "walk_1_001" },
    { name: "walk_1_002" },
    { name: "walk_1_003" },
    { name: "walk_1_004" }
  ];
  const clipFactory: any = THREE.AnimationClip;
  result["AnimationClip.CreateFromMorphTargetSequence"] = [
    clipState(clipFactory.CreateFromMorphTargetSequence("walk", frames, 12, false)),
    clipState(clipFactory.CreateFromMorphTargetSequence("hold", frames, 8, true))
  ];
  const groups = clipFactory.CreateClipsFromMorphTargetSequences(
    [
      frames[0],
      { name: "fly-1" },
      frames[1],
      { name: "fly-2" },
      { name: "ignore" },
      frames[2]
    ],
    24,
    false
  );
  result["AnimationClip.CreateClipsFromMorphTargetSequences"] = groups.map(clipState);
  const hierarchy = [
    {
      keys: [
        { time: 0, pos: [0, 2, 3], rot: [0, 0, 0, 1] },
        { time: 1, pos: [1, 3, 4] },
        { time: 2, rot: [0, 1, 0, 0] }
      ]
    },
    { keys: [{ time: 1, scl: [2, 1, 2] }] }
  ];
  result["AnimationClip.parseAnimation"] = [
    clipState(
      clipFactory.parseAnimation({ hierarchy }, [{ name: "root" }, { name: "hand" }])
    ),
    clipFactory.parseAnimation({ hierarchy: [] }, []) === null
  ];
  const edit = new THREE.AnimationClip("take", -1, [
    new THREE.NumberKeyframeTrack(".weight", [0, 0.5, 1, 2], [4, 6, 10, 15]),
    new THREE.VectorKeyframeTrack(".position", [0.75, 1.5], [1, 2, 3, 4, 5, 6]),
    new THREE.BooleanKeyframeTrack(".visible", [0, 2], [false, true]),
    new THREE.QuaternionKeyframeTrack(".quaternion", [0, 1], [0, 0, 1, 0, 1, 0, 0, 0])
  ]);
  result["AnimationUtils.subclip"] = [
    clipState(THREE.AnimationUtils.subclip(edit, "trim", 15, 60, 30)),
    clipState(THREE.AnimationUtils.subclip(edit, "empty", 100, 120, 30)),
    clipState(edit)
  ];
  const relative = edit.clone();
  result["AnimationUtils.makeClipAdditive"] = [
    THREE.AnimationUtils.makeClipAdditive(relative, 15, edit, 30) === relative,
    clipState(relative),
    clipState(edit)
  ];
  const bindingFactory: any = THREE.PropertyBinding;
  const leftArm = new THREE.Group(),
    rightArm = new THREE.Group(),
    thirdArm = new THREE.Group();
  const ensemble: any = new THREE.AnimationObjectGroup(leftArm, rightArm);
  const parsedX = bindingFactory.parseTrackName(".position[x]");
  const members = ensemble.subscribe_(".position[x]", parsedX);
  const shared = ensemble.subscribe_(".position[x]", parsedX) === members;
  const originalMember = members[0];
  const combined = new bindingFactory.Composite(ensemble, ".position[x]", parsedX);
  combined.setValue([0, 6], 1);
  ensemble.remove(leftArm);
  ensemble.add(thirdArm);
  combined.setValue([9], 0);
  const reading = [-1, -1];
  combined.getValue(reading, 1);
  result["PropertyBinding.Composite"] = [
    reading,
    leftArm.position.x,
    rightArm.position.x,
    thirdArm.position.x
  ];
  ensemble.add(leftArm);
  combined.unbind();
  combined.bind();
  combined.setValue([4], 0);
  result["AnimationObjectGroup.prototype.subscribe_"] = [
    shared,
    members.length,
    members[0] === originalMember,
    members[2].rootNode === thirdArm,
    ensemble.stats.bindingsPerObject,
    leftArm.position.x
  ];
  const directBinding = bindingFactory.create(leftArm, ".position[y]");
  directBinding.setValue([8], 0);
  const all = bindingFactory.create(ensemble, ".position[z]");
  all.setValue([3], 0);
  result["PropertyBinding.create"] = [
    directBinding.rootNode === leftArm,
    leftArm.position.toArray(),
    rightArm.position.toArray()
  ];
  ensemble.unsubscribe_(".position[x]");
  ensemble.add(new THREE.Group());
  result["AnimationObjectGroup.prototype.unsubscribe_"] = [
    members.length,
    ensemble.stats.bindingsPerObject
  ];
  return result;
}
