import { verify } from "./api.ts";

const setup = `const a=document.createElement('canvas');a.width=20;a.height=20;const c=a.getContext('2d');const pixel=(x=0,y=0)=>c.getImageData(x,y,1,1).data;`;
verify(
  [
    "interface/CanvasGradient",
    "CanvasFillStrokeStyles.createLinearGradient(x0, y0, x1, y1)",
    "CanvasGradient.addColorStop(offset, color)"
  ],
  setup +
    `const g=c.createLinearGradient(0,0,20,0);c.fillStyle=g;g.addColorStop(1,'blue');g.addColorStop(0,'red');c.save();c.fillStyle='green';c.restore();c.fillRect(0,0,20,2);let errors=0;try{g.addColorStop(1.1,'red');}catch(e){if(e instanceof DOMException && e.name==='IndexSizeError')errors++;}try{g.addColorStop(0,'invalid');}catch(e){if(e instanceof DOMException && e.name==='SyntaxError')errors++;}print(errors===2 && g instanceof window.CanvasGradient && c.fillStyle===g && pixel(0,0)[0]>240 && pixel(19,0)[2]>240 && Math.abs(pixel(10,0)[0]-121)<3);`
);
verify(
  ["CanvasFillStrokeStyles.createRadialGradient(x0, y0, r0, x1, y1, r1)"],
  setup +
    `const g=c.createRadialGradient(10,10,0,10,10,8);g.addColorStop(0,'white');g.addColorStop(1,'black');c.fillStyle=g;c.fillRect(0,0,20,20);let bad=false;try{c.createRadialGradient(1,1,-1,2,2,3);}catch(e){bad=e instanceof DOMException && e.name==='IndexSizeError';}print(bad && pixel(10,10)[0]>225 && pixel(16,10)[0]<55 && pixel(19,10)[3]===255 && pixel(19,10)[0]===0);`
);
verify(
  ["CanvasFillStrokeStyles.createConicGradient(startAngle, x, y)"],
  setup +
    `const g=c.createConicGradient(Math.PI/2,10,10);g.addColorStop(0,'red');g.addColorStop(0.5,'red');g.addColorStop(0.5,'blue');g.addColorStop(1,'blue');c.strokeStyle=g;c.lineWidth=2;c.strokeRect(1,1,18,18);print(c.strokeStyle===g && pixel(0,9)[0]>250 && pixel(19,9)[2]>250 && pixel(10,10)[3]===0);`
);
verify(
  [
    "interface/CanvasPattern",
    "CanvasFillStrokeStyles.createPattern(image, repetition)",
    "CanvasPattern.setTransform(transform)"
  ],
  setup +
    `const b=document.createElement('canvas');b.width=2;b.height=2;const d=b.getContext('2d');d.fillStyle='red';d.fillRect(0,0,1,2);const p=c.createPattern(b,'repeat-x');d.clearRect(0,0,2,2);c.fillStyle=p;p.setTransform({e:1,f:2});c.fillRect(0,0,20,20);let bad=false;try{c.createPattern(b,'sometimes');}catch(e){bad=e instanceof DOMException && e.name==='SyntaxError';}print(bad && p instanceof window.CanvasPattern && c.fillStyle===p && pixel(1,2)[0]===255 && pixel(2,2)[3]===0 && pixel(17,3)[0]===255 && pixel(1,4)[3]===0);`
);
