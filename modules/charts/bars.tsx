import "./charts.css";

interface BarChartProps {
  id:string;label:()=>string;values:()=>number[];labels:()=>string[];
  width:()=>number;color:()=>string;height?:number;ticks?:()=>string[];
  colors?:()=>string[];
  maximum?:()=>number;
}
function highest(values:number[]): number {let value=1;for (let i=0;i<values.length;i++) if (values[i]>value) value=values[i];return value;}
function plotWidth(width:number): number {return Math.max(0,Math.floor(width)-52);}
function cellWidth(width:number,count:number,index:number): number {
  const total=Math.max(1,count);return Math.floor((index+1)*width/total)-Math.floor(index*width/total);
}
export function BarChart(props:BarChartProps) {
  const maximum=()=>props.maximum?Math.max(1,props.maximum()):highest(props.values());
  return <div id={props.id} className="bar-chart" role="img" aria-label={props.label()} width={props.width()}>
    <div className="bar-plot-row">
      <div className="bar-scale" height={props.height ?? 100}><p>{maximum()}</p><div className="bar-scale-space"/><p>0</p></div>
      <div className="bar-plot" width={plotWidth(props.width())} height={props.height ?? 100}>
        {props.values().map((value,index)=><div className="bar-slot" key={`bar-${index}`} width={cellWidth(plotWidth(props.width()),props.values().length,index)}>
          <div className="bar-column" aria-label={`${props.labels()[index]}: ${value}`}
            width={Math.max(2,cellWidth(plotWidth(props.width()),props.values().length,index)-6)}
            height={value>0 ? Math.max(1,Math.floor(value*(props.height ?? 100)/maximum())) : 3}
            bg={value>0 ? props.colors?props.colors()[index]:props.color() : "#dedede"}/>
        </div>)}
      </div>
    </div>
    <div className="bar-baseline" width={plotWidth(props.width())}/>
    <div className="bar-labels" width={plotWidth(props.width())}>
      {(props.ticks ? props.ticks() : props.labels()).map((label,index)=><div className="bar-label" key={`tick-${index}`} width={cellWidth(plotWidth(props.width()),(props.ticks ? props.ticks() : props.labels()).length,index)}><p>{label}</p></div>)}
    </div>
  </div>;
}
