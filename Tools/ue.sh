#!/usr/bin/env bash
# Mirrors the project to a Windows folder and runs Unreal's own tools on it.
#   Tools/ue.sh engine                      print the engine folder
#   Tools/ue.sh sync                        copy source, config, content and tools to Windows
#   Tools/ue.sh build [Target] [Config]     compile (default: SlipstrikeEditor Development)
#   Tools/ue.sh play [args ...]             run the game from the editor build, e.g. play -SlipTest
#   Tools/ue.sh test [part,part ...]        run the in-game tests, e.g. test driving,match -Width 1600
#                                           (parts: menus driving pad match effects speed sound shots_menus shots_play)
#   Tools/ue.sh test-game [part,part ...]   the same tests in the packaged game
#   Tools/ue.sh package [folder]            build the finished game (default: Slipstrike/Game next to the project)
#   Tools/ue.sh content [step ...]          import assets, build materials and the map (default: every step);
#                                           "content effects NS_Goal" rebuilds a single effect
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PROFILE="$(wslpath "$(cd /mnt/c && cmd.exe /c 'echo %USERPROFILE%' 2>/dev/null | tr -d '\r')")"
WIN="${SLIP_WIN:-$PROFILE/Slipstrike/Project}"

engine() {
	if [ -n "${SLIP_ENGINE:-}" ]; then echo "$SLIP_ENGINE"; return; fi
	local reg d
	reg="$(cd /mnt/c && powershell.exe -NoProfile -Command '(Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.9" -ErrorAction SilentlyContinue).InstalledDirectory' | tr -d '\r')"
	[ -n "$reg" ] && { wslpath "$reg"; return; }
	for d in "/mnt/c/Program Files/Epic Games" "/mnt/c/Epic Games" "$PROFILE/AppData/Local/Epic Games" "$PROFILE/Epic Games" "/mnt/c/Program Files (x86)/Epic Games" /mnt/c; do
		for e in "$d"/UE_5.9* "$d"/UnrealEngine*5.9* "$d"/Unreal*5.9*; do [ -f "$e/Engine/Build/BatchFiles/Build.bat" ] && { echo "$e"; return; }; done
	done
	d="$(timeout 90 find /mnt/c -maxdepth 6 -type f -path '*Engine/Build/Build.version' 2>/dev/null | head -1 || true)"
	[ -n "$d" ] && { echo "${d%/Engine/Build/Build.version}"; return; }
	echo "Unreal Engine 5.9 not found" >&2; return 1
}
sync_project() {
	mkdir -p "$WIN"
	rsync -a --delete "$ROOT/Source" "$ROOT/Config" "$ROOT/Tools" "$ROOT/Assets" "$WIN/"
	mkdir -p "$WIN/Build"; rsync -a "$ROOT/Build/Windows" "$WIN/Build/"
	cp "$ROOT/Slipstrike.uproject" "$WIN/"
}
case "${1:-}" in
engine) engine ;;
sync) sync_project; echo "$WIN" ;;
build)
	sync_project
	E="$(wslpath -w "$(engine)")"; P="$(wslpath -w "$WIN")\\Slipstrike.uproject"
	echo "engine: $E"; echo "project: $P"
	cd /mnt/c && powershell.exe -NoProfile -Command "& '$E\\Engine\\Build\\BatchFiles\\Build.bat' ${2:-SlipstrikeEditor} Win64 ${3:-Development} '-Project=$P' -WaitMutex -NoHotReload; exit \$LASTEXITCODE" 2>&1 | tr -d '\r'
	;;
content)
	shift; STEPS="$(IFS=,; echo "$*")"
	sync_project
	# The effects are generated from scratch; replacing them inside the editor crashes it, so the old files go first.
	if [[ "$STEPS" == *NS_* ]]; then for s in "$@"; do case "$s" in NS_*) rm -f "$WIN/Content/Effects/$s.uasset" ;; esac; done
	elif [[ -z "$STEPS" || ",$STEPS," == *,effects,* ]]; then rm -f "$WIN"/Content/Effects/NS_*.uasset; fi
	[ -z "$STEPS" ] || STEPS="'-SlipSteps=$STEPS'"
	E="$(wslpath -w "$(engine)")"; P="$(wslpath -w "$WIN")"
	cd /mnt/c && powershell.exe -NoProfile -Command "& '$E\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe' '$P\\Slipstrike.uproject' -run=pythonscript '-script=$P\\Tools\\unreal\\build_content.py' -unattended -nosplash -nop4 -AllowCommandletRendering $STEPS -stdout -FullStdOutLogOutput" 2>&1 | tr -d '\r' | tee "$WIN/Saved/content.log" || true
	mkdir -p "$ROOT/Content"; rsync -a --delete --exclude Collections --exclude Developers "$WIN/Content/" "$ROOT/Content/"
	grep -q 'SLIP finished with 0 problems' "$WIN/Saved/content.log" # the engine's own exit code also counts harmless warnings
	;;
play)
	shift; sync_project
	E="$(wslpath -w "$(engine)")"; P="$(wslpath -w "$WIN")"
	cd /mnt/c && powershell.exe -NoProfile -Command "\$p = Start-Process -PassThru -FilePath '$E\\Engine\\Binaries\\Win64\\UnrealEditor.exe' -ArgumentList '\"$P\\Slipstrike.uproject\"','-game','-windowed','-ResX=1600','-ResY=900','-nosplash','-log=Play.log','-abslog=\"$P\\Saved\\Play.log\"','$*'; \$p.WaitForExit(); exit \$p.ExitCode" 2>&1 | tr -d '\r'
	;;
test) # each part is a separate copy of the game, so they run at the same time
	shift; sync_project
	E="$(wslpath -w "$(engine)")"; P="$(wslpath -w "$WIN")"; STATUS=0
	(cd /mnt/c && powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$P\\Tools\\windows\\test_game.ps1" -Exe "$E\\Engine\\Binaries\\Win64\\UnrealEditor.exe" -Project "$P\\Slipstrike.uproject" -Saved "$P\\Saved" -Parts "${1:-menus,driving,match}" "${@:2}" 2>&1 | tr -d '\r') || STATUS=1
	# The sound part only records; whether the right sounds are there is checked here.
	if [[ ",${1:-}," == *,sound,* ]]; then python3 "$ROOT/Tools/check_sound.py" "$WIN/Saved/SlipTest/sound" || STATUS=1; fi
	exit $STATUS
	;;
test-game)
	shift; sync_project
	P="$(wslpath -w "$WIN")"; GAME="$(wslpath -w "$(dirname "$WIN")")\\Game\\Windows\\Slipstrike.exe"; STATUS=0
	(cd /mnt/c && powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$P\\Tools\\windows\\test_game.ps1" -Exe "$GAME" -Saved "$(wslpath -w "$PROFILE")\\AppData\\Local\\Slipstrike\\Saved" -Parts "${1:-menus,driving,pad,match}" "${@:2}" 2>&1 | tr -d '\r') || STATUS=1
	if [[ ",${1:-}," == *,sound,* ]]; then python3 "$ROOT/Tools/check_sound.py" "$PROFILE/AppData/Local/Slipstrike/Saved/SlipTest/sound" || STATUS=1; fi
	exit $STATUS
	;;
package)
	shift; sync_project
	E="$(wslpath -w "$(engine)")"; P="$(wslpath -w "$WIN")"; TO="${1:-$(dirname "$WIN")/Game}"; mkdir -p "$TO"
	(cd /mnt/c && powershell.exe -NoProfile -Command "& '$E\\Engine\\Build\\BatchFiles\\RunUAT.bat' BuildCookRun '-project=$P\\Slipstrike.uproject' -noP4 -platform=Win64 -clientconfig=Shipping -target=Slipstrike -build -cook -stage -pak -iostore -compressed -prereqs -nodebuginfo -archive '-archivedirectory=$(wslpath -w "$TO")' -utf8output -unattended; exit \$LASTEXITCODE" 2>&1 | tr -d '\r')
	mkdir -p "$TO/Windows/Licences"
	cp "$ROOT/Assets/Fonts/OFL.txt" "$TO/Windows/Licences/Barlow Condensed.txt"
	cp "$ROOT/README.md" "$TO/Windows/README.md"
	;;
*) sed -n '2,13p' "$0"; exit 1 ;;
esac
