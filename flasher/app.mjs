import { channel, repo, checkManifest, selectedFiles, inspectDevice, install } from './core.mjs'
const $ = id => document.getElementById(id)
const log = message => {
  const li = document.createElement('li')
  li.textContent = message
  $('log').append(li)
  $('logBox').hidden = false
}
function theme(value) {
  document.documentElement.dataset.theme = value
  $('theme').setAttribute('aria-label', value === 'dark' ? 'Use light theme' : 'Use dark theme')
  $('theme').querySelector('use').setAttribute('href', value === 'dark' ? '#sun' : '#moon')
}
try { theme(localStorage.getItem('spidey-flash-theme') === 'light' ? 'light' : 'dark') } catch {}
$('theme').onclick = () => {
  const next = document.documentElement.dataset.theme === 'dark' ? 'light' : 'dark'
  theme(next)
  try { localStorage.setItem('spidey-flash-theme',next) } catch {}
}
$('licenses').onclick = () => $('licenseDialog').showModal()
$('closeLicense').onclick = () => $('licenseDialog').close()
function nav() {
  const current = ['guide','downloads'].find(id => $(id).getBoundingClientRect().top < innerHeight * .35) || 'top'
  for (const a of document.querySelectorAll('nav a')) a.classList.toggle('active',a.hash === '#' + current)
}
window.addEventListener('scroll', nav, {passive:true})
const radios = [...document.querySelectorAll('input[name="mode"]')]
const mode = () => radios.find(r => r.checked).value
const supported = !!(window.isSecureContext && navigator.serial?.requestPort && crypto.subtle && window.top === window)
let manifest, embedded = false, busy = false, device = null, writing = false, lost = false
function controls(locked) {
  busy = locked
  for (const r of [...radios,$('fs')]) r.disabled = locked
  $('connect').disabled = locked || !manifest
  $('disconnect').hidden = !device || locked
  $('reload').disabled = locked || !!device
  $('connect').querySelector('use').setAttribute('href', device ? '#bolt' : '#usb')
  $('connect').querySelector('span').textContent = writing ? 'Flashing…' : device ? 'Review and flash' : 'Connect device'
}
function status(label, text, state='') {
  $('status').textContent = label
  $('status').dataset.state = state
  $('message').textContent = text
  $('message').className = state === 'error' ? 'error' : ''
}
function idle() {
  status('Disconnected', 'Connect your CYD to the computer, then select its USB serial port. Connecting resets the board.')
}
function plan() {
  $('fs').closest('label').hidden = mode() !== 'install'
  if (!manifest) return
  const entries = selectedFiles(manifest, mode(), $('fs').checked)
  $('fileCount').textContent = 'Flash files (' + entries.length + ')'
  $('files').replaceChildren()
  for (const file of entries) {
    const row = document.createElement('div'), a = document.createElement('a'), addr = document.createElement('span'), hash = document.createElement('small')
    row.className = 'file'
    a.href = download(file.name)
    a.textContent = file.name
    addr.textContent = '0x' + file.offset.toString(16).toUpperCase()
    hash.textContent = 'SHA-256  ' + file.sha256
    row.append(a,addr,hash)
    $('files').append(row)
  }
}
for (const r of [...radios,$('fs')]) r.onchange = () => { if (mode() !== 'install') $('fs').checked = false; plan() }
const tag = () => 'v' + manifest.version + '-build.' + manifest.build
const download = name => repo + '/releases/download/' + tag() + '/' + name
async function request(url, max, timeout) {
  const signal = AbortSignal.timeout(timeout)
  const response = await fetch(url, {credentials:'omit', cache:'no-store', redirect:'error', signal})
  if (!response.ok || Number(response.headers.get('Content-Length')) > max) throw Error('Release file unavailable. Refresh the release or download the standalone flasher.')
  const reader = response.body.getReader()
  const bytes = new Uint8Array(max)
  let used = 0
  while (true) {
    const part = await reader.read()
    if (part.done) break
    if (used + part.value.length > max) { await reader.cancel(); throw Error('Unexpected release size.') }
    bytes.set(part.value,used)
    used += part.value.length
  }
  return bytes.subarray(0,used)
}
async function load(f) {
  if (!embedded) return request(channel + f.name + '?build=' + manifest.build, f.size, 45000)
  if (OFFLINE) return Uint8Array.from(atob(PAYLOADS[f.name]), c => c.charCodeAt(0))
  return request('./bundled/' + f.name, f.size, 15000)
}
async function refresh() {
  if (busy || device) return
  controls(true)
  $('fresh').textContent = 'Checking…'
  try {
    let next
    if (!OFFLINE) {
      try {
        const data = await request(channel + 'latest.json?t=' + Math.floor(Date.now()/60000), 8192, 7000)
        next = checkManifest(JSON.parse(new TextDecoder().decode(data)))
        if (next.build < (manifest?.build ?? BUNDLED.build)) throw Error('Release channel is behind this site.')
      } catch (e) {
        if (manifest && !embedded) { $('fresh').textContent = 'Refresh failed'; return }
      }
    }
    embedded = !next
    manifest = checkManifest(next || BUNDLED)
    $('version').textContent = 'v' + manifest.version + ' · Build ' + manifest.build
    $('fresh').textContent = OFFLINE ? 'Offline copy' : embedded ? 'Bundled copy' : 'Latest release'
    $('release').href = repo + '/releases/tag/' + tag()
    for (const a of document.querySelectorAll('[data-asset]')) a.href = download(a.dataset.asset)
    plan()
    idle()
    if (embedded && !OFFLINE) status('Disconnected', 'The latest release could not be checked. This page includes build ' + manifest.build + '. Retry the release check or connect to use this copy.')
  } catch (e) { manifest = null; status('Unavailable',e.message,'error') }
  finally { controls(false) }
}
async function closePort(reset) {
  const old = device
  device = null
  if (!old) return
  if (reset && !lost) { try { await old.loader.after('hard_reset') } catch { log('Press RESET on the board to restart.') } }
  try { await old.transport.disconnect() } catch { try { await old.port.close() } catch {} }
}
function progress(text, value) {
  if (lost) throw Error('USB disconnected. Reconnect the CYD and retry the installation.')
  $('activity').hidden = false
  $('phase').textContent = text
  $('percent').textContent = Math.floor(value) + '%'
  $('activity').querySelector('progress').value = value
  if (!text.startsWith('Writing')) log(text)
}
function review() {
  if (busy || !device) return
  const full = mode() === 'install'
  $('reviewText').textContent = 'SPIDEY OS ' + tag() + ' · ESP32 · 4 MB · ' + (full ? 'Full install' : 'Firmware update')
  $('reviewList').replaceChildren()
  for (const f of selectedFiles(manifest, mode(), $('fs').checked)) {
    const item = document.createElement('li')
    item.textContent = f.name + '   @ 0x' + f.offset.toString(16).toUpperCase()
    $('reviewList').append(item)
  }
  $('warning').textContent = (full ? 'This replaces boot files, partitions and firmware.' + ($('fs').checked ? ' All existing LittleFS data will be overwritten.' : ' Existing data may become inaccessible.') : 'Only the firmware partition will be written.') + ' Keep USB connected until verification finishes.'
  $('consent').checked = false
  $('write').disabled = true
  $('review').showModal()
}
$('consent').onchange = () => $('write').disabled = !$('consent').checked
$('cancel').onclick = () => $('review').close()
$('write').onclick = async () => {
  if (!device || busy || !$('consent').checked || !$('review').open) return
  $('review').close()
  writing = true
  controls(true)
  status('In progress', 'Leave the cable connected and this tab open until verification finishes.')
  try {
    await install(device.loader, manifest, mode(), $('fs').checked, load, progress)
    await closePort(true)
    status('Verified','Installation complete. Press RESET if the CYD does not restart, then connect your phone to SPIDEY_BikeOS.','ok')
  } catch (e) {
    const text = lost ? 'Connection lost. Reconnect the board and retry.' : e.message || 'Flashing failed. Check the cable and retry.'
    log(text)
    $('activity').hidden = true
    status('Stopped',text,'error')
    await closePort(false)
  } finally { writing = false; controls(false) }
}
$('connect').onclick = async () => {
  if (busy || !manifest) return
  if (!supported) {
    status('Web Serial unavailable','Open this page directly in desktop Chrome or Edge over HTTPS. You can also use the downloads below.','error')
    return
  }
  if (device) { review(); return }
  controls(true)
  $('activity').hidden = true
  $('log').replaceChildren()
  $('logBox').hidden = true
  lost = false
  try {
    const port = await navigator.serial.requestPort()
    status('Connecting', 'Checking the ESP32 model, protection flags and flash capacity…')
    log('USB port selected. Connecting to the bootloader.')
    const transport = new SERIAL.Transport(port, false)
    const loader = new SERIAL.ESPLoader({transport, baudrate:460800, romBaudrate:115200, debugLogging:false, terminal:{clean(){},write(){},writeLine(){}}})
    device = {port,transport,loader}
    await inspectDevice(loader)
    if (lost) throw Error('USB disconnected.')
    log('Classic ESP32 with 4 MB flash detected.')
    status('Connected','ESP32 · 4 MB detected. Check your display is ILI9341, then review the selected files.','ok')
  } catch (e) {
    if (e.name === 'NotFoundError' && !device) idle()
    else {
      const text = e.message || 'Connection failed. Check the USB cable and try again.'
      log(text)
      status('Connection failed',text + ' See Flashing help below.','error')
    }
    await closePort(true)
  } finally { controls(false) }
}
$('disconnect').onclick = async () => { if (busy) return; controls(true); await closePort(true); idle(); controls(false) }
navigator.serial?.addEventListener('disconnect', async e => {
  if (device && e.target === device.port) {
    lost = true
    if ($('review').open) $('review').close()
    if (!busy) { controls(true); await closePort(false); idle(); controls(false) }
  }
})
window.addEventListener('beforeunload', e => { if (writing) { e.preventDefault(); e.returnValue = '' } })
$('reload').onclick = refresh
$('reload').hidden = OFFLINE
refresh()
