// Pure range arithmetic; importing this file does not load a UI host or CSS.
export interface ProgressValue {value:number;min:number;max:number;percent:number}

export function progressValue(value:number,min=0,max=100): ProgressValue | undefined {
  const span=max-min;
  if((value-value)!==0 || (min-min)!==0 || (max-max)!==0 || (span-span)!==0 || span<=0) return undefined;
  const clamped=Math.max(min,Math.min(max,value));
  return {value:clamped,min,max,percent:(clamped-min)/span*100};
}

// A clockwise SVG arc starting at twelve o'clock in a 40×40 viewBox.
export function circularProgressPath(percent:number,thickness=3.6): string | undefined {
  if((percent-percent)!==0 || percent<0 || percent>100 ||
    (thickness-thickness)!==0 || thickness<=0 || thickness>=40) return undefined;
  if(percent===0) return "";
  const radius=(40-thickness)/2,top=20-radius;
  if(percent===100) return `M20 ${top} A${radius} ${radius} 0 0 1 20 ${20+radius} A${radius} ${radius} 0 0 1 20 ${top}`;
  const angle=percent*6.283185307179586/100;
  const x=20+radius*Math.sin(angle),y=20-radius*Math.cos(angle);
  return `M20 ${top} A${radius} ${radius} 0 ${percent>50?1:0} 1 ${x} ${y}`;
}
