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
  result["AnimationUtils.getKeyframeOrder"] = THREE.AnimationUtils.getKeyframeOrder([
    2, -1, 0, 2
  ]);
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
  return result;
}
