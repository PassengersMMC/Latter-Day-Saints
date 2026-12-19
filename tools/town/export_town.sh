#!/usr/bin/env bash
# Run the browser game's town builder headless (msedge via playwright-core) and export Chapmanville to
# SourceArt/Town/chapmanville.glb + chapmanville_data.json. Never writes into the browser repo.
#
#   BROWSER_REPO  the browser game checkout (default below)
#   PW            path of a playwright-core install (default: first one found in the npx cache)
#   tools/town/export_town.sh
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
PROJECT="$(cd "$HERE/../.." && pwd)"
BROWSER_REPO="${BROWSER_REPO:-C:/Users/Admin/.t3/scratch/2026-12-11-4-18-2026-glb-t3-e9825c86}"
if [ -z "${PW:-}" ]; then
  PW="$(ls -d ~/AppData/Local/npm-cache/_npx/*/node_modules/playwright-core 2>/dev/null | head -1)"
  [ -n "$PW" ] || { echo "no playwright-core found: npm install playwright-core in a temp dir and set PW=" >&2; exit 1; }
fi
TMP="${TMPDIR:-$(mktemp -d)}/town_export"; mkdir -p "$TMP"
cd "$BROWSER_REPO"
# a shim so the GLTFExporter bundle shares the game's own THREE instance (window.__app.THREE) instead of a second copy
node --input-type=module -e "
import * as T from 'three'; import fs from 'fs';
fs.writeFileSync('$TMP/three_shim.js', 'const T=window.__app.THREE;\n'+Object.keys(T).filter(k=>/^[A-Za-z_\$][\w\$]*\$/.test(k)&&k!=='default').map(k=>'export const '+k+'=T.'+k+';').join('\n'));"
cp "$HERE/exporter_entry.js" "$TMP/exp_entry.js"
node -e "
const T='$TMP';
require('esbuild').build({entryPoints:[T+'/exp_entry.js'],bundle:true,format:'iife',outfile:T+'/exporter.js',absWorkingDir:process.cwd(),nodePaths:[process.cwd()+'/node_modules'],
 plugins:[{name:'s',setup(b){b.onResolve({filter:/^three\$/},()=>({path:T+'/three_shim.js'}))}}]}).then(()=>console.log('exporter bundled'));"
PW="$PW" S="$TMP" OUT="$PROJECT/SourceArt/Town" node "$HERE/export_town.cjs"
ls -la "$PROJECT/SourceArt/Town"
