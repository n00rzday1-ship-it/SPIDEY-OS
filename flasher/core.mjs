// SPDX-License-Identifier: GPL-3.0-or-later
// Only a real ESP32 with the supported 4 MB layout can enter the write path.
export const layout = Object.freeze([
  ['bootloader.bin', 0x1000, 0x7000], ['partitions.bin', 0x8000, 0x1000],
  ['boot_app0.bin', 0xe000, 0x2000], ['firmware.bin', 0x10000, 0x1d0000],
  ['littlefs.bin', 0x1e0000, 0x200000]
])
export const channel = 'https://raw.githubusercontent.com/n00rzday1-ship-it/SPIDEY-OS/flash-channel/'
export const repo = 'https://github.com/n00rzday1-ship-it/SPIDEY-OS'
export function checkManifest(m) {
  if (!m || m.schema !== 1 || m.board !== 'ESP32-2432S028 ILI9341' || m.flash_mb !== 4 ||
      typeof m.version !== 'string' || !/^\d+\.\d+(\.\d+)?$/.test(m.version) ||
      !Number.isSafeInteger(m.build) || m.build < 1 || !/^[a-f0-9]{40}$/.test(m.commit) ||
      !Array.isArray(m.files) || m.files.length !== layout.length) throw Error('Unsupported release manifest.')
  layout.forEach(([name, offset, capacity], index) => {
    const f = m.files[index]
    if (!f || f.name !== name || f.offset !== offset || !Number.isInteger(f.size) ||
        f.size <= 0 || f.size % 4 || f.size > capacity ||
        !/^[0-9a-f]{64}$/.test(f.sha256) || !/^[0-9a-f]{32}$/.test(f.deviceDigest))
      throw Error('Unsafe flash layout or missing checksum for ' + name + '.')
  })
  // A layout migration requires an explicit installer change. In update mode
  // only the firmware is fetched, so pin the supported on-device table too.
  if (m.files[1].size !== 3072 || m.files[1].sha256 !== 'bb8fbe742a843f446db351b0d67a4a8b08c9d0951195de0d8bc491cc1d6ab27c' ||
      m.files[1].deviceDigest !== '5a0a5ef250ebbb3c5de46de2d438dfff') throw Error('Unsupported partition table.')
  return m
}
export function selectedFiles(m, mode, fs) {
  checkManifest(m)
  if (mode === 'update') return [m.files[3]]
  if (mode !== 'install') throw Error('Invalid install mode.')
  return m.files.slice(0, fs ? 5 : 4)
}
export async function checkBytes(f, data) {
  if (!(data instanceof Uint8Array) || data.length !== f.size) throw Error(f.name + ' is incomplete. No files were written.')
  const hash = await crypto.subtle.digest('SHA-256', data)
  const hex = Array.from(new Uint8Array(hash), b => b.toString(16).padStart(2, '0')).join('')
  if (hex !== f.sha256) throw Error(f.name + ' failed SHA-256 verification. No files were written.')
  if ((f.name === 'firmware.bin' || f.name === 'bootloader.bin') &&
      (data.length < 32 || data[0] !== 0xe9 || data[12] !== 0 || data[13] !== 0))
    throw Error('This image is not for the classic ESP32.')
  if (f.name === 'partitions.bin') {
    const view = new DataView(data.buffer, data.byteOffset, data.byteLength)
    const entries = [[0x9000,0x5000],[0xe000,0x2000],[0x10000,0x1d0000],[0x1e0000,0x200000],[0x3e0000,0x20000]]
    if (data.length < 176 || entries.some(([start, size],i) =>
      view.getUint16(32*i,true) !== 0x50aa || view.getUint32(32*i+4,true) !== start ||
      view.getUint32(32*i+8,true) !== size) || view.getUint16(160,true) !== 0xebeb)
      throw Error('Incompatible partition table.')
  }
  return data
}
export async function inspectDevice(loader) {
  await loader.main()
  if (loader.chip?.CHIP_NAME !== 'ESP32' || loader.secureDownloadMode || !loader.IS_STUB)
    throw Error('Unsupported chip or protected download mode. Use a classic ESP32 CYD.')
  if (await loader.detectFlashSize() !== '4MB')
    throw Error('Expected a 4 MB flash chip. Check your CYD model and USB cable.')
  // Refuse devices already provisioned for secure boot or flash encryption.
  const flags = await loader.chip.readEfuse(loader, 6)
  const config = await loader.chip.readEfuse(loader, 0)
  if (!Number.isInteger(flags) || !Number.isInteger(config) || (flags & (3 << 4)) || (config & (127 << 20)))
    throw Error('This flasher requires an unprotected development board. No flash was written.')
}
export async function install(loader, manifest, mode, fs, load, progress) {
  const files = selectedFiles(manifest, mode, fs)
  if (mode === 'update') {
    const table = manifest.files[1]
    if ((await loader.flashMd5sum(table.offset, table.size)).toLowerCase() !== table.deviceDigest)
      throw Error('The partition table differs. Back up your data and use Full install for a compatible CYD.')
  }
  const images = []
  for (const f of files) {
    progress('Checking ' + f.name, 0)
    images.push({address:f.offset, data:await checkBytes(f, await load(f))})
  }
  // All payloads have passed SHA-256 before the first write. The ROM/stub
  // MD5 operation below is only an additional transmission-error check.
  const total = files.reduce((n,f) => n + f.size, 0)
  let complete = 0
  for (const [i,f] of files.entries()) {
    await loader.writeFlash({fileArray:[images[i]], flashSize:'keep', flashFreq:'keep',
      flashMode:'keep', eraseAll:false, compress:true,
      reportProgress:(_,written,size) => progress('Writing ' + f.name, 99 * (complete + f.size * (size ? written/size : 0)) / total)})
    complete += f.size
    progress('Verifying ' + f.name, 99 * complete / total)
    if ((await loader.flashMd5sum(f.offset,f.size)).toLowerCase() !== f.deviceDigest)
      throw Error('Verification failed on the board for ' + f.name + '. Reconnect and retry before using it.')
  }
  progress('All files verified', 100)
}
