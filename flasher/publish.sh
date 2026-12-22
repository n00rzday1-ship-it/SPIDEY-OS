#!/usr/bin/env bash
# From a trusted main build, publish just the release data in a single Git tree.
set -euo pipefail
[[ "$GITHUB_REF" == refs/heads/main && "$GITHUB_EVENT_NAME" != pull_request ]]
[[ "$(git rev-parse HEAD)" == "$GITHUB_SHA" ]]
node flasher/build.mjs release-assets "$RUNNER_TEMP/channel" channel
node -e 'const m=require("./release-assets/manifest.json"); if (m.commit !== process.env.GITHUB_SHA || "v"+m.version+"-build."+m.build !== process.env.TAG) process.exit(1)'
export GIT_INDEX_FILE="$RUNNER_TEMP/channel.index"
git read-tree --empty
for file in latest.json bootloader.bin partitions.bin boot_app0.bin firmware.bin littlefs.bin; do
  blob=$(git hash-object -w "$RUNNER_TEMP/channel/$file")
  git update-index --add --cacheinfo "100644,$blob,$file"
done
tree=$(git write-tree)
parent=()
if git ls-remote --exit-code origin refs/heads/flash-channel >/dev/null; then
  git fetch --no-tags --depth=1 origin refs/heads/flash-channel
  parent=(-p "$(git rev-parse FETCH_HEAD)")
fi
if [[ "$(gh api "repos/$GITHUB_REPOSITORY/git/ref/heads/main" --jq .object.sha)" != "$GITHUB_SHA" ]]; then
  echo "Main advanced. Skipping obsolete channel update."
  exit 0
fi
commit=$(git -c user.name='github-actions[bot]' -c user.email='41898282+github-actions[bot]@users.noreply.github.com' commit-tree "$tree" "${parent[@]}" -m "Publish CYD firmware for $TAG")
git push origin "$commit:refs/heads/flash-channel"
