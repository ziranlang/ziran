import { expression } from "./classes.ts";
import type { Probe } from "../components/run.ts";

export const options: Probe[] = [
  expression(
    "getOpenInteractionType",
    `JSON.stringify([getOpenInteractionType({type:"pointerdown"}),getOpenInteractionType({type:"touchstart"}),getOpenInteractionType({type:"keydown"}),getOpenInteractionType({type:"click",detail:0}),getOpenInteractionType({type:"click",detail:1}),getOpenInteractionType(null)])`
  ),
  expression(
    "createFilterOptions",
    `(() => {const cities=["Córdoba","Cordova","Concord","Rome"];const state={inputValue:"cord",getOptionLabel:(s:string)=>s};return JSON.stringify([createFilterOptions()(cities,state),createFilterOptions({matchFrom:"start",limit:1,trim:true})(cities,{inputValue:" Co ",getOptionLabel:(s:string)=>s}),createFilterOptions({ignoreAccents:false})(cities,state)]);})()`
  ),
  {
    feature: "usePagination",
    id: "mui-pagination-next",
    source: `function App(){ const p=usePagination({count:12,defaultPage:6,showFirstButton:true,showLastButton:true});const next=p.items[p.items.length-2];return <button id="probe" onClick={next.onClick}>{p.items.map((item:any)=>item.type==="page"?(item.selected?"*":"")+String(item.page):item.type).join("/")}</button>}`,
    steps: ["#probe"],
    expected: [
      "first/previous/1/start-ellipsis/5/*6/7/end-ellipsis/12/next/last",
      "first/previous/1/start-ellipsis/6/*7/8/end-ellipsis/12/next/last"
    ]
  }
];
