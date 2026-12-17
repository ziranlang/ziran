import { signal } from "ziran";

const state = signal("waiting");
const steps = signal(0);

setTimeout(() => {
  state.value = "timer fired";
}, 400);

async function settle() {
  await Promise.resolve();
  steps.value = steps.value + 1;
}

settle();

function Status() {
  return (
    <div>
      <div bg={state.value === "timer fired" ? "#00ff00" : "#ff0000"} padding={20}></div>
      <p color="#ffffff" font-size={24}>
        {state.value} {steps.value}
      </p>
    </div>
  );
}

export default (
  <window title="timer" w={240} h={80} bg="#000000">
    <Status />
  </window>
);
