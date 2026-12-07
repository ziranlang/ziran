// Pure range arithmetic; importing this file does not load a UI host or CSS.
export interface ProgressValue {value:number;min:number;max:number;percent:number}
export interface BufferedProgressValue {progress:ProgressValue;buffer:ProgressValue}

export function progressValue(value:number,min=0,max=100): ProgressValue | undefined {
  if((value-value)!==0 || (min-min)!==0 || (max-max)!==0 || min>=max) return undefined;
  const clamped=Math.max(min,Math.min(max,value));
  const span=max-min;
  // Opposite, very large finite bounds can overflow their difference.
  const fraction=(span-span)===0?(clamped-min)/span:(clamped/2-min/2)/(max/2-min/2);
  return {value:clamped,min,max,percent:fraction*100};
}

export function bufferedProgressValue(value:number,buffer:number,min=0,max=100): BufferedProgressValue | undefined {
  const progress=progressValue(value,min,max),buffered=progressValue(buffer,min,max);
  if(progress===undefined || buffered===undefined || buffered.value<progress.value) return undefined;
  return {progress,buffer:buffered};
}

// A clockwise SVG arc starting at twelve o'clock in a 40×40 viewBox.
export function circularProgressPath(percent:number,thickness=3.6,rotation=0): string | undefined {
  if((percent-percent)!==0 || percent<0 || percent>100 ||
    (thickness-thickness)!==0 || thickness<=0 || thickness>=40 || (rotation-rotation)!==0) return undefined;
  if(percent===0) return "";
  const radius=(40-thickness)/2,start=(rotation%360)/360*6.283185307179586;
  const startX=20+radius*Math.sin(start),startY=20-radius*Math.cos(start);
  if(percent===100) return `M${startX} ${startY} A${radius} ${radius} 0 0 1 ${40-startX} ${40-startY} A${radius} ${radius} 0 0 1 ${startX} ${startY}`;
  const angle=start+percent*6.283185307179586/100;
  const x=20+radius*Math.sin(angle),y=20-radius*Math.cos(angle);
  return `M${startX} ${startY} A${radius} ${radius} 0 ${percent>50?1:0} 1 ${x} ${y}`;
}

export function linearProgressFrame(elapsed:number,reverse=false): {before:number;bar:number;after:number} | undefined {
  if((elapsed-elapsed)!==0 || elapsed<0) return undefined;
  const position=(elapsed%1800)/1800*130-30;
  const before=Math.max(0,position),end=Math.min(100,position+30);
  return {before:reverse?100-end:before,bar:end-before,after:reverse?before:100-end};
}

export function circularProgressFrame(elapsed:number): {percent:number;rotation:number} | undefined {
  if((elapsed-elapsed)!==0 || elapsed<0) return undefined;
  const phase=(elapsed%1400)/1400;
  return {percent:5+35*(1-Math.cos(phase*6.283185307179586)),rotation:phase*360};
}
