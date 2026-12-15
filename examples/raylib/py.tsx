import { preview } from "../raylib/preview";
import { sample } from "./sample.py";

export default preview(sample as (step: number) => number, false);
