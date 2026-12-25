// Directions turn clockwise from north. Cells contain exponents, zero is empty.
function peakRng(seed) {
  seed ^= seed << 13
  seed ^= seed >>> 17
  return (seed ^ (seed << 5)) >>> 0
}
function peakIndex(dir, lane, i) {
  return [lane+4*i,4*lane+3-i,lane+12-4*i,4*lane+i][dir]
}
function peakNext(seed) { return seed % 5 === 0 ? 2 : 1 }
function peakDone(board) {
  if (board.includes(10)) return 'win'
  for (let i=0;i<16;i++) {
    const x=board[i]
    if (!x || (i%4<3 && x===board[i+1]) || (i<12 && x===board[i+4])) return ''
  }
  return 'loss'
}
function peakSlide(state,dir) {
  if (state.end || !Number.isInteger(dir) || dir<0 || dir>3) return null
  const board=state.board.slice(), gates=[], tracks=[]
  let gain=0
  for (let lane=0;lane<4;lane++) {
    const line=[], at=i=>peakIndex(dir,lane,i)
    for(let i=0;i<4;i++){
      const k=at(i),v=board[k]
      if(!v) continue
      const prev=line[line.length-1]
      if(prev && !prev.joined && prev.v===v) {
        prev.v++;prev.joined=true
        gain+=1<<prev.v
        tracks.push([k,at(line.length-1),v,true])
      } else {
        tracks.push([k,at(line.length),v,false])
        line.push({v,joined:false})
      }
    }
    let changed=false
    for(let i=0;i<4;i++){
      const k=at(i),v=line[i]?.v||0
      if(board[k]!==v)changed=true
      board[k]=v
    }
    if(changed)gates.push(at(3))
  }
  if(!gates.length)return null
  const rand=peakRng(state.seed)
  const spawn=board.includes(10)?-1:gates[rand%gates.length]
  if(spawn>=0)board[spawn]=peakNext(state.seed)
  return {board,seed:spawn<0?state.seed:peakRng(rand),moves:state.moves+1,score:state.score+gain,
          end:peakDone(board),spawn,gain,tracks}
}
function peakNew(finish,seed) {
  return {board:finish?[9,0,2,1,7,7,1,0,8,0,0,2,3,0,1,0]:[0,0,0,0,0,1,1,0,0,2,0,0,0,0,0,0],
          seed:seed>>>0||413,moves:0,score:0,end:'',spawn:-1,gain:0,tracks:[]}
}

export { peakNew, peakNext, peakSlide, peakDone }
