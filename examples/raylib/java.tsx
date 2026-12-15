import { preview } from "../raylib/preview";
import { Sample } from "./Sample.java";

export default preview((step: number) => Sample.sample(step), false);
