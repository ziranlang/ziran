// Pure range arithmetic; importing this file does not load a UI host or CSS.
export interface ProgressValue {value:number;min:number;max:number;percent:number}

export function progressValue(value:number,min=0,max=100): ProgressValue | undefined {
  const span=max-min;
  if((value-value)!==0 || (min-min)!==0 || (max-max)!==0 || (span-span)!==0 || span<=0) return undefined;
  const clamped=Math.max(min,Math.min(max,value));
  return {value:clamped,min,max,percent:(clamped-min)/span*100};
}
