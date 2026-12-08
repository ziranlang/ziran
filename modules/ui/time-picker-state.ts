// Keep one state per picker outside reactive render expressions.
export interface TimePickerState {
  open:boolean; column:number; offset:number[]; anchor:number;
  pressY:number; pressOffset:number; pressColumn:number; pressRow:number;
  dragged:boolean; bar:boolean; grab:number;
}
export function timePickerState():TimePickerState {
  return {open:false,column:0,offset:[0,0],anchor:0,pressY:0,pressOffset:0,
    pressColumn:0,pressRow:0,dragged:false,bar:false,grab:0};
}
