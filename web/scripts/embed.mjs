// Copy only the built static console and the workstation-specific lab.
// Screenshots, personal projects and the local browser profile remain outside.
import fs from 'node:fs'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
const repo=fileURLToPath(new URL('../../',import.meta.url))
const dest=path.join(repo,'desktop/frontend')
const dist=path.join(repo,'web/dist')
if (!fs.existsSync(path.join(dist,'index.html'))) throw Error('Run npm run build first')
if (fs.existsSync(dest) && fs.lstatSync(dest).isSymbolicLink())throw Error('Refusing a symlink output')
fs.mkdirSync(dest,{recursive:true})
// Only remove previous hashed Vite assets listed by our last build.
const manifest=path.join(dest,'_previous.json')
if(fs.existsSync(manifest)){
  for(const file of JSON.parse(fs.readFileSync(manifest,'utf8'))){
    if(!/^assets\/[a-zA-Z0-9._-]+$/.test(file))continue
    const old=path.join(dest,file)
    if(fs.existsSync(old)&&fs.lstatSync(old).isFile()&&fs.realpathSync(old)===old)fs.unlinkSync(old)
  }
}
fs.cpSync(dist,dest,{recursive:true})
fs.cpSync(path.join(repo,'desktop/lab'),path.join(dest,'lab'),{recursive:true})
fs.writeFileSync(manifest,JSON.stringify(fs.readdirSync(path.join(dist,'assets')).map(x=>'assets/'+x)))
