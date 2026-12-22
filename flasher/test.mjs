// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the release images through the real installer with a simulated USB loader.
import assert from 'node:assert/strict'
import {readFileSync as read} from 'node:fs'
import {join} from 'node:path'
import {createHash} from 'node:crypto'
import {spawnSync} from 'node:child_process'
import {inspectDevice, install, checkManifest, selectedFiles} from './core.mjs'

const [folder,offline] = process.argv.slice(2)
const release = checkManifest(JSON.parse(read(join(folder,'latest.json'))))
const load = f => read(join(folder,f.name))
const digest = (bytes,alg='md5',encoding='hex') => createHash(alg).update(bytes).digest(encoding)
for (const change of [
  m => m.files[0].offset = 0, m => m.files[3].size = 0x200000,
  m => m.files[1].deviceDigest = '0'.repeat(32), m => m.files[0].name = '../other',
  m => m.version = '../main', m => m.flash_mb = 8, m => m.files.pop()
]) {
  const bad = structuredClone(release)
  change(bad)
  assert.throws(() => checkManifest(bad))
}
assert.throws(() => selectedFiles(release,'unknown',false))

function mock({chip='ESP32', capacity='4MB', encrypted=false, secure=false, mismatch=false, damaged=false}={}) {
  const memory = new Map([[0x8000,load(release.files[1])]])
  return {
    main(){}, IS_STUB:true,
    chip:{CHIP_NAME:chip, readEfuse:(_,word)=>word === 6 ? Number(secure)<<4 : Number(encrypted)<<20},
    detectFlashSize:()=>capacity,
    writes:[],
    writeFlash(opts) {
      assert.equal(opts.eraseAll,false)
      assert.equal(opts.fileArray.length,1)
      const [{data,address}] = opts.fileArray
      this.writes.push(address)
      memory.set(address,data)
      opts.reportProgress(0,data.length,data.length)
    },
    flashMd5sum(addr,size) {
      assert.equal(memory.get(addr).length,size)
      if ((mismatch && addr === 0x8000) || (damaged && this.writes.length)) return '0'.repeat(32)
      return digest(memory.get(addr)).toUpperCase()
    }
  }
}
for (const config of [{chip:'ESP32-S3'},{capacity:'8MB'},{encrypted:true},{secure:true}]) {
  const loader = mock(config)
  await assert.rejects(inspectDevice(loader))
  assert.deepEqual(loader.writes,[])
}
for (const [mode,fs,offsets] of [
  ['update',true,[0x10000]],
  ['install',false,[0x1000,0x8000,0xe000,0x10000]],
  ['install',true,[0x1000,0x8000,0xe000,0x10000,0x1e0000]]
]) {
  const loader = mock()
  await inspectDevice(loader)
  let progress = 0
  await install(loader,release,mode,fs,load,(_,p)=>{assert(p>=progress && p<=100); progress=p})
  assert.equal(progress,100)
  assert.deepEqual(loader.writes,offsets)
}
const noop = ()=>{}
const incompatible = mock({mismatch:true})
await assert.rejects(install(incompatible,release,'update',false,load,noop),/partition table/)
assert.deepEqual(incompatible.writes,[])
for (const truncate of [true,false]) {
  const loader = mock()
  await assert.rejects(install(loader,release,'install',true,f=>{
    const data = load(f)
    if (f.name === 'littlefs.bin') {
      if (truncate) return data.subarray(1)
      data[128] ^= 1
    }
    return data
  },noop),/incomplete|SHA-256/)
  assert.deepEqual(loader.writes,[])
}
const damaged = mock({damaged:true})
await assert.rejects(install(damaged,release,'install',true,load,noop),/Verification failed/)
assert.deepEqual(damaged.writes,[0x1000])

const html = read(offline,'utf8')
const script = html.match(/<script type="module">([\s\S]*?)<\/script>/)[1]
for (const content of [script,html.match(/<style>([\s\S]*?)<\/style>/)[1]]) {
  assert(html.includes("'sha256-"+digest(content,'sha256','base64')+"'"))
}
const syntax = spawnSync(process.execPath,['--input-type=module','--check'],{input:script})
assert.equal(syntax.status,0,String(syntax.stderr))
assert(script.includes('OFFLINE=true'))
for (const file of release.files) assert(script.includes(load(file).toString('base64')))
console.log('USB simulation, recovery guards, image integrity and offline installer checks passed')
