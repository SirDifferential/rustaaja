#!/bin/sh
# Exercise the extracted launcher from outside its directory, with spaces in both paths.
set -eu
work=$(mktemp -d "$PWD/bundle test.XXXXXX")
pid=
cleanup() {
    if [ -n "$pid" ]; then
        kill "$pid" 2>/dev/null || true
        wait "$pid" || true
    fi
    rm -rf -- "$work"
}
trap cleanup EXIT
cmake -E chdir "$work" cmake -E tar xzf "$1"
export XDG_STATE_HOME="$work/private-state" XDG_CONFIG_HOME="$work/config" XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=offscreen
mkdir -m 700 "$XDG_RUNTIME_DIR"
cd "$work"
test -s rustaaja/share/licenses/rustaaja/LICENSE
test -s rustaaja/share/licenses/rustaaja/THIRD_PARTY_NOTICES.txt
grep -q Hunspell rustaaja/share/licenses/rustaaja/THIRD_PARTY_NOTICES.txt
grep -Fx "# Rustaaja $2" rustaaja/RELEASE_NOTES.md
test "$(./rustaaja/bin/rustaaja-cli --version)" = "rustaaja-cli $2"
gui_version=$(./rustaaja/start --version)
test "${gui_version%% (*}" = "rustaaja $2"
./rustaaja/start --new "Test Book" &
pid=$!
for i in $(seq 1 100); do
    if [ -f "Test Book/book.toml" ]; then break; fi
    kill -0 "$pid"
    sleep 0.1
done
tr '\0' '\n' <"/proc/$pid/cmdline" | grep -Fx "$work/rustaaja/bin/rustaaja-cli"
./rustaaja/bin/rustaaja-cli --project "Test Book" validate

# Only the explicit standalone flag may crash the CLI.
for app in rustaaja rustaaja-cli; do
    binary_id=$(LC_ALL=C readelf -nW "rustaaja/bin/$app" | grep 'Build ID:')
    debug_id=$(LC_ALL=C readelf -nW "rustaaja/debug/$app.debug" 2>/dev/null | grep 'Build ID:')
    test -n "$binary_id" && test "$binary_id" = "$debug_id" || exit 1
    readelf -SW "rustaaja/debug/$app.debug" 2>/dev/null | grep -q '\.debug_line '
done
reports="$XDG_STATE_HOME/rustaaja/crashes"
test -z "$(find "$reports" -name '*.pending')"
status=0
./rustaaja/bin/rustaaja-cli --test-crash >out 2>err || status=$?
test "$status" = 101
test ! -s out
set -- "$reports"/*.pending
test "$#" = 1
test "$(stat -c %a "$1")" = 600
grep -Eq '^R1 CLI .* 0 0 [1-9][0-9]* cli/src/main.rs$' "$1"
if grep -F -e "$work" -e 'Intentional CLI' "$1"; then exit 1; fi
