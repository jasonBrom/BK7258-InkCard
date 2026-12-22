import fs from 'node:fs'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
const web=fileURLToPath(new URL('../',import.meta.url))
let data='InkCard 4 / Web and embedded manager\n'
for(const id of ['react','react-dom','scheduler','three','lucide-react','daisyui','tailwindcss']){
  const folder=path.join(web,'node_modules',id)
  const info=JSON.parse(fs.readFileSync(path.join(folder,'package.json'),'utf8'))
  data+='\n'+'-'.repeat(68)+'\n'+info.name+' '+info.version+'\n\n'
  data+=fs.readFileSync(path.join(folder,'LICENSE'),'utf8').replaceAll('\r\n','\n').trim()+'\n'
}
data+='\n'+'-'.repeat(68)+'\n'+fs.readFileSync(path.resolve(web,'../firmware/licenses/MiSans.txt'),'utf8')
fs.copyFileSync(path.resolve(web,'../firmware/licenses/MiSans-Agreement.pdf'),path.join(web,'public/MiSans-Agreement.pdf'))
fs.writeFileSync(path.join(web,'public/WEB_LICENSES.txt'),data)
