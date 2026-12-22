/* InkCard monochrome pictograms. Regenerate with Node + sharp.
 * Each size is drawn from its own grid. No network resources. */
'use strict';
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const sharp=require('sharp');
const paths=[
 'M3 7h11a2.5 2.5 0 1 0-2.5-2.5M2 12h17a2.5 2.5 0 1 1-2.5 2.5M4 17h5a2.5 2.5 0 1 1-2.5 2.5',
 'M3 4H21V20H3ZM3 17L9 11L13 15L16 12L21 17M15 8H16',
 'M3 10V14M7 6V18M12 3V21M17 7V17M21 11V13',
 'M12 6Q7 3 2 5v14q5-2 10 1 5-3 10-1V5q-5-2-10 1v14',
 'M8 3h8m-6 0v6l-6 10q-1 2 2 2h12q3 0 2-2L14 9V3M8 14h8m-6 3h1',
 'M7 14a4 4 0 0 1-2-7l3-3a4 4 0 0 1 6 2m3 4a4 4 0 0 1 2 7l-3 3a4 4 0 0 1-6-2m-2-2 8-8',
 'M7 6H17Q20 6 21 11L22 18L20 20L16 16H8L4 20L2 18L3 11Q4 6 7 6ZM7 9V13M5 11H9M15 12H15.5M18 10H18.5',
 'M3 20V4h10l8 8-8 8zM7 10h3v3H7z',
 'M3 5H6M10 5H21M6 3H10V7H6ZM3 12H14M18 12H21M14 10H18V14H14ZM3 19H8M12 19H21M8 17H12V21H8Z',
 'M2 20L10 4L18 20ZM14 12L17 7L22 20H17',
 'M2 3H22V17H2ZM7 21H17M12 17V21M6 7H13M6 11H10',
 'M4 6v9m4-12v16m4-12v7m4-4v4m4-9v8m-4 6a2 2 0 1 0 4 0 2 2 0 1 0-4 0Z'
];
const climate=[
 'M9 16V7A4 4 0 0 1 17 7V16A6 6 0 1 1 9 16ZM13 12V21M12 20H14M21 7H24M21 12H23',
 'M14 3C11 8 6 12 6 17A8 8 0 0 0 22 17C22 12 17 8 14 3ZM10 17Q10 21 14 21',
 'M4 21A11 11 0 1 1 24 21ZM14 6V9M6 10L8 12M13 17L20 10M12 17H15',
 'M3 23L12 5L21 23ZM17 15L20 9L26 23H21M9 11L12 14L15 11',
 'M3 14L8 6H17L22 14L17 22H8ZM17 6L20 3M17 22L20 25M22 14H26M8 14L11 10H14',
 'M8 20A5 5 0 1 1 8 10A7 7 0 0 1 21 11A4.5 4.5 0 0 1 21 20ZM10 16H18'
];
const contour='M7 16H6a4 4 0 0 1 0-8 6 6 0 0 1 12 0 4 4 0 0 1 0 8h-1';
const clouds=contour+'H7';
const ray='M12 3v2m0 14v2M3 12h2m14 0h2M5 5l2 2m10 10 2 2M5 19l2-2M17 7l2-2';
const round='M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0Z';
const eyes='M8 10h1m6 0h1';
const marks=[
 ['TEMP','🌡','M9 14V6a3 3 0 0 1 6 0v8a5 5 0 1 1-6 0zM12 16v2m5-11h3m-3 4h2'],
 ['HUM','💧','M12 3C7 9 5 12 5 15a7 7 0 0 0 14 0C19 12 17 9 12 3zM9 14q0 3 3 4'],
 ['PRESS','','M4 18A9 9 0 1 1 20 18ZM12 6V8M12 14L17 9M11 14H13'],
 ['MOLECULE','','M2 12l4-6h7l4 6-4 6H6l-4-6zm11-6 3-3m-3 15 3 3m1-9h5M6 12l2-3h3'],
 ['SUN','☀🔆🔅',ray+'M16 12a4 4 0 1 1-8 0 4 4 0 1 1 8 0Z'],
 ['CLOUD','☁🌥',clouds],
 ['SHOWER','🌧🌦',contour+'M9 14l-2 6M14 14l-2 6M17 19l-1 2'],
 ['PARTIAL','⛅🌤','M6 19a4 4 0 0 1-1-8 5 5 0 0 1 10-1 5 5 0 0 1 2 9zM15 6a3 3 0 0 1 4 3M17 2v1m4 1 1-1'],
 ['RAIN','☔☂','M2 11a10 8 0 0 1 20 0H2zM12 3v-1m0 10v6a3 3 0 0 1-6 0M12 4q-4 2-4 7m4-7q4 2 4 7'],
 ['BOLT','⚡','M14 2 5 14h6l-1 8 9-12h-6z'],
 ['STORM','🌩⛈',contour+'M12 9l-4 6h5l-2 6 5-7h-4z'],
 ['SNOW','❄🌨','M12 2v20M3 7l18 10M3 17 21 7M9 4l3 3 3-3M9 20l3-3 3 3M3 11l4-2-1-4m0 14 1-4-4-2M21 11l-4-2 1-4m0 14-1-4 4-2'],
 ['FOG','🌫','M4 5h10m3 0h4M2 10h18M4 15h4m4 0h9M5 20h15'],
 ['MOON','🌙🌛🌜','M17 16A10 10 0 0 1 8 4a9 9 0 1 0 12 12zM17 4v6m-3-3h6'],
 ['HEART','❤♥💙💚🩵🧡💛💜🖤🤍🩷💗','M12 20 4 12Q0 7 5 4q4-2 7 2 3-4 7-2 5 3 1 8z'],
 ['WARN','⚠❗','M12 3 2 20h20zM12 10v4m0 3v.5'],
 ['OK','✅✔☑',round+'M7 12l3 3 7-7'],
 ['NO','❌❎',round+'M8 8l8 8m0-8-8 8'],
 ['SEARCH','🔍🔎','M17 10a7 7 0 1 1-14 0 7 7 0 1 1 14 0zm-2 5 6 6'],
 ['SPARK','✨🌟💫','M10 5q0 8 8 8-8 0-8 8 0-8-8-8 8 0 8-8zM19 3v6m-3-3h6'],
 ['SMILE','😀😃😄😁☺😊🙂😆😉🤗',round+eyes+'M8 15q4 4 8 0'],
 ['SAD','😢😔😞🙁☹',round+eyes+'M8 17q4-5 8 0'],
 ['SOUND','🔊🔉🔈','M3 9v6h4l5 4V5L7 9zM15 9q4 3 0 6M18 6q6 6 0 12'],
 ['MUSIC','🎵🎶','M9 17V6l11-2v11M9 17a3 2 0 1 1-6 0 3 2 0 1 1 6 0M20 15a3 2 0 1 1-6 0 3 2 0 1 1 6 0'],
 ['LEAF','🍃🌿','M5 18Q1 5 20 4q0 18-15 14zM3 21l12-12M9 15h5M9 15v-4'],
 ['TIME','⏰⏱⏲',round+'M12 6v6l4 3'],
 ['PIN','📍','M12 21q-7-7-7-12a7 7 0 0 1 14 0q0 5-7 12zM14 9a2 2 0 1 1-4 0 2 2 0 1 1 4 0z'],
 ['BULB','💡','M9 17q0-2-2-4a6 6 0 1 1 10 0q-2 2-2 4zM10 21h4M12 13v3'],
 ['THUMB','👍','M8 9l4-6q3-1 2 5h5q2 0 2 3l-2 8q-1 2-3 2l-8-1zM3 9h5v11H3z']
];
const links={0:'💨🌬',1:'🖼📸',2:'🎙🎤',3:'📚📖📕',4:'🧪',5:'🔗',6:'🎮',8:'⚙',9:'⛰🏔',10:'🖥'};
const byCode=[];
function mapChars(chars,id){for(const char of chars)byCode.push([char.codePointAt(0),id]);}
Object.entries(links).forEach(([i,chars])=>mapChars(chars,+i));
let defines='';
for(const [name,chars,d] of marks){
 defines+='#define SYMBOL_'+name+' '+paths.length+'u\n';
 mapChars(chars,paths.length);paths.push(d);
}
byCode.sort((a,b)=>a[0]-b[0]);
assert.equal(new Set(byCode.map(v=>v[0])).size,byCode.length);
(async()=>{
 // Area coverage, one threshold. Horizontal stems land on integer edges.
 async function draw(path,size,stroke){
    const scale=12,side=scale*size;
    const svg=`<svg width="${side}" height="${side}" viewBox="0 0 ${size} ${size}" xmlns="http://www.w3.org/2000/svg"><path d="${path}" fill="none" stroke="#000" stroke-width="${stroke}" stroke-linecap="round" stroke-linejoin="round"/></svg>`;
    const a=await sharp(Buffer.from(svg)).ensureAlpha().extractChannel(3).raw().toBuffer();
    const step=Math.ceil(size/8),bytes=Array(size*step).fill(0);
    for(let y=1;y<size-1;y++)for(let x=1;x<size-1;x++){
        let sum=0;
        for(let j=0;j<scale;j++)for(let i=0;i<scale;i++)
            sum+=a[(y*scale+j)*side+x*scale+i];
        if(sum>=scale*scale*121)bytes[step*y+(x>>3)]|=128>>(x&7);
    }
    return bytes;
 }
 const data=await Promise.all(paths.map(d=>draw(d,24,2)));
 const readings=await Promise.all(climate.map(d=>draw(d,28,2.12)));
  assert(data.every(b=>b.filter(Boolean).length>11));
  let code='/* Original InkCard monochrome pictograms. See tools/symbols.cjs. */\n'+defines;
  code+='static const uint8_t symbols[][72]={\n'+data.map(b=>'{'+b.join(',')+'},').join('\n')+'\n};\n';
  code+='static const uint8_t climate_symbols[][112]={\n'+readings.map(b=>'{'+b.join(',')+'},').join('\n')+'\n};\n';
  const lookup='#pragma once\n#include <stdint.h>\n/* Generated from tools/symbols.cjs. */\n'+
    'static const uint32_t symbol_map[]={\n'+byCode.map(([cp,i])=>((cp<<8)|i)+'u').join(',')+'\n};\n'+
    'static inline int ink_symbol(unsigned cp)\n{\n'+
    '    unsigned a=0,b=sizeof symbol_map/sizeof symbol_map[0];\n'+
    '    while(a<b){\n'+
    '        unsigned m=(a+b)/2,k=symbol_map[m]>>8;\n'+
    '        if(cp==k)return symbol_map[m]&255;\n'+
    '        if(cp>k)a=m+1;else b=m;\n'+
    '    }\n    return -1;\n}\n';
  fs.writeFileSync(path.join(__dirname,'../project/ap/symbol_map.h'),lookup);
  fs.writeFileSync(path.join(__dirname,'../project/ap/field_symbols.inc'),code);
  console.log('Built',paths.length,'field pictograms and',byCode.length,'Unicode matches');
})().catch(e=>{console.error(e);process.exitCode=1;});
