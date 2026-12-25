export type RidgeState={
  board:number[], seed:number, moves:number, score:number, end:''|'win'|'loss',
  spawn:number, gain:number, tracks:[number,number,number,boolean][]
}
export function peakNew(finish:boolean,seed:number):RidgeState
export function peakNext(seed:number):number
export function peakDone(board:number[]):RidgeState['end']
export function peakSlide(state:RidgeState,dir:number):RidgeState|null
