// Generate the hosted page, firmware channel, and self-contained release HTML.
import {createHash} from 'node:crypto'
import {readFileSync as read, writeFileSync as write, mkdirSync as mkdir, copyFileSync as copy} from 'node:fs'
import {resolve,join} from 'node:path'
import {fileURLToPath} from 'node:url'
import {layout,checkManifest,checkBytes} from './core.mjs'
const [input,dest,kind] = process.argv.slice(2)
if (!input || !dest || !['hosted','offline','channel'].includes(kind)) throw Error('Expected release directory, output directory, hosted|offline|channel')
const source = resolve(input), out = resolve(dest)
process.chdir(fileURLToPath(new URL('.',import.meta.url)))
mkdir(out,{recursive:true})
const hash = (b,alg='sha256',format='hex') => createHash(alg).update(b).digest(format)
const manifest = JSON.parse(read(join(source,'manifest.json'),'utf8'))
const sums = new Map(read(join(source,'SHA256SUMS.txt'),'utf8').trim().split(/\r?\n/).map(line=>line.split(/\s+/).reverse()))
if (sums.get('manifest.json') !== hash(read(join(source,'manifest.json')))) throw Error('Manifest checksum failure')
const meta = {schema:1,board:manifest.board,flash_mb:manifest.flash_mb,version:manifest.version,commit:manifest.commit,build:manifest.build,files:[]}
const payloads = {}
for (const [name,offset] of layout) {
  const bytes = read(join(source,name))
  if (Number(manifest.offsets[name]) !== offset || hash(bytes) !== sums.get(name)) throw Error('Invalid release asset ' + name)
  const file = {name,offset,size:bytes.length,sha256:hash(bytes),deviceDigest:hash(bytes,'md5')}
  await checkBytes(file,bytes)
  meta.files.push(file)
  if (kind === 'offline') payloads[name] = bytes.toString('base64')
  else {
    const folder = kind === 'channel' ? out : join(out,'bundled')
    mkdir(folder,{recursive:true})
    copy(join(source,name),join(folder,name))
  }
}
checkManifest(meta)
if (kind === 'channel') {
  write(join(out,'latest.json'),JSON.stringify(meta))
} else {
  const txt = p => read(p,'utf8')
  const bundle = txt('node_modules/esptool-js/bundle.js')
  if (hash(bundle) !== 'd6a4b0b7c9b747a7370cfa976164a962f56332d5faa7c3b45cdb95a2a8b1d456') throw Error('Unexpected esptool-js build')
  // Isolate the exact pinned ESM build and expose only the two required exports.
  const vendor = bundle.replace(/export\{[^}]+\};?\s*$/, 'return {ESPLoader:yi,Transport:Pe};')
  if (vendor === bundle) throw Error('Unexpected library exports')
  const app = txt('app.mjs').replace(/^import .*\n/,'')
  const script = 'const SERIAL=(()=>{' + vendor + '})();\n' +
    'const BUNDLED=' + JSON.stringify(meta) + ',PAYLOADS=' + JSON.stringify(payloads) + ',OFFLINE=' + (kind === 'offline') + ';\n' +
    txt('core.mjs').replace(/^export /gm,'') + '\n' + app
  const css = txt('style.css').replace('__FONT__',read('assets/manrope.woff2').toString('base64'))
  const licenses = ['SPIDEY OS · GPL-3.0-or-later','../LICENSE','assets/Manrope-LICENSE.txt','node_modules/esptool-js/LICENSE','node_modules/pako/LICENSE','node_modules/atob-lite/LICENSE.md'].map((f,i)=>i?f+'\n'+txt(f):f).join('\n\n').replaceAll('&','&amp;').replaceAll('<','&lt;')
  const html = txt('index.html').replace('__LICENSES__',()=>licenses)
    .replace('__PHOTO__','data:image/webp;base64,'+read('../docs/images/cyd.webp').toString('base64'))
    .replace('__STYLE__',()=>css).replace('__CSSHASH__',hash(css,'sha256','base64'))
    .replace('__SCRIPT__',()=>script).replace('__HASH__',hash(script,'sha256','base64'))
  write(join(out,kind==='offline'?'SPIDEY-Flash.html':'index.html'),html)
}
console.log(kind, 'build',meta.build,'validated',meta.files.length,'images')
