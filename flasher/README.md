# SPIDEY OS USB flasher

[Open the installer](https://n00rzday1-ship-it.github.io/SPIDEY-OS/) · [Download the latest standalone installer](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest/download/SPIDEY-Flash.html) · [Installation guide](../README.md#flash-your-cyd)

The supported board is the classic 4 MB ESP32 CYD with an ILI9341 panel. Use desktop Chrome or Edge. Web Serial requires a secure context, such as HTTPS or localhost, and a user-selected port. The installer only starts writing after a separate confirmation. It never requests a full-chip erase. A full install can make previous data inaccessible. Replacing LittleFS overwrites the filesystem. Back up before installing.

## How updates work

After both main builds pass, the release job assembles the firmware, APK, checksums and standalone installer. A separate job publishes the five verified images and a compact manifest together on the dedicated [flash-channel branch](https://github.com/n00rzday1-ship-it/SPIDEY-OS/tree/flash-channel). Only firmware data comes from the channel. The web page and pinned serial library ship together. Changes to the site code itself require a separate site deployment.

GitHub Pages serves the installer from the root of the `gh-pages` branch. That branch holds the built page, `demo.mp4`, `.nojekyll` and the bundled fallback images. Keep the video and `.nojekyll` in place when replacing the hosted build.

The hosted installer checks the channel on load or refresh. If it cannot read a compatible manifest, it identifies the bundled build. If the channel changes during a download, verification can fail. Refresh and compare the displayed build to GitHub Releases. The standalone file contains a fixed release, makes no automatic network requests and does not update itself.

## Safety checks and limits

- Only the expected target, offsets and sizes are accepted. A known V2 partition table is required. Changing the layout requires reviewing the installer and publishing a compatible site.
- All selected files must match their SHA-256 checksums before writing. The bootloader and firmware headers identify the classic ESP32. The loader checks each written region with the ESP32 stub's MD5 command to detect transfer errors.
- Checksums provide integrity relative to the published manifest. They cannot authenticate a compromised repository or release publisher. Protect write access to main, flash-channel and deployment credentials. Compare the standalone file to SHA256SUMS.txt before opening it.
- USB data stays in the browser. The installer rejects detected secure boot or flash encryption flags and unsupported flash sizes. It cannot identify the LCD controller. Never interrupt power during an install.

## Reproduce and test

Use Node.js 22 and the files from one GitHub release. Put the five binaries, manifest.json and SHA256SUMS.txt in a directory named release-assets. From the repository root run the following commands.

```sh
npm ci --prefix flasher --ignore-scripts --no-audit --no-fund
node flasher/build.mjs release-assets dist/channel channel
node flasher/build.mjs release-assets dist/offline offline
node flasher/build.mjs release-assets dist/site hosted
node flasher/test.mjs dist/channel dist/offline/SPIDEY-Flash.html
python -m http.server 8080 --directory dist/site
```

Visit http://localhost:8080 in a supported browser. Tests simulate serial operations using the release bytes. Hardware validation still requires a physical CYD. The site bundles esptool-js, its dependencies and Manrope. Open **Licenses** in the footer for attribution.
