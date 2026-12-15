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
  return result;
}
