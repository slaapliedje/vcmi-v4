#!/bin/bash
# apolloos.sh: switch the V4SA between CoffinOS and ApolloOS from the PC, over rsh.
#   V4HOST=<address> apolloos.sh to-apollo   CoffinOS -> ApolloOS; the boot flags are set back to
#                                            CoffinOS as soon as ApolloOS is up, so a crash or a
#                                            power cycle always lands in CoffinOS
#   V4HOST=<address> apolloos.sh to-coffin   ApolloOS -> CoffinOS (soft reboot, works with a hung program)
#   V4HOST=<address> apolloos.sh which       prints Coffin or ApolloOS
# It writes RAM:v4-busy with $V4BUSY (default "apolloos.sh") and leaves it there: delete it when your
# tests are done. It refuses to start when RAM:v4-busy names someone else. Ask the other V4 users
# (sessions) before switching: their programs stop.
# Needs rdbread, flags-apolloos, flags-coffinos, boot-apolloos, to-coffinos from this drawer.
set -u
H=${V4HOST:?set V4HOST to the V4 address}
HERE=$(cd "$(dirname "$0")" && pwd)
BUSY=${V4BUSY:-apolloos.sh}
for f in rdbread flags-apolloos flags-coffinos boot-apolloos to-coffinos; do
	[ -f "$HERE/$f" ] || { echo "missing $HERE/$f (rdbread: build smoke/rdbread.c with the GCC 16 toolchain)" >&2; exit 1; }
done
r() { timeout -s KILL "${2:-20}" rsh -n "$H" "$1" 2>/dev/null | tr -d '\r'; }
put() { timeout -s KILL 60 scp -q "$1" "${H}:$2" 2>/dev/null; true; }   # scp's exit code lies here
which_os() { r 'GetEnv CURRENTOS' 8; }
wait_up() { # seconds to wait first
	sleep "$1"
	for i in $(seq 1 40); do
		local os; os=$(which_os)
		[ -n "$os" ] && { sleep 10; echo "$os"; return 0; }   # sshd/rshd need a few more seconds
		sleep 5
	done
	return 1
}
busy() {
	local cur; cur=$(r 'Type RAM:v4-busy' 8 | grep -v -i -E "object not found|can't open|failed")
	if [ -n "$cur" ] && [[ "$cur" != *"$BUSY"* ]]; then echo "V4 busy: $cur" >&2; exit 1; fi
	local t; t=$(mktemp); echo "$BUSY $(date +%T)" > "$t"; put "$t" RAM:v4-busy; rm -f "$t"
}
case "${1:-}" in
which) which_os ;;
to-apollo)
	[ "$(which_os)" = Coffin ] || { echo "not in CoffinOS" >&2; exit 1; }
	busy
	put "$HERE/flags-apolloos" RAM:flags-apolloos
	r 'Execute RAM:flags-apolloos' 90 > /dev/null
	put "$HERE/rdbread" RAM:rdbread; r 'Protect RAM:rdbread +e' > /dev/null
	f=$(r 'RAM:rdbread' | grep "DH0 ")
	[[ "$f" == *"BOOT bootpri 3"* ]] || { echo "boot flags not set ($f), not rebooting" >&2; exit 1; }
	put "$HERE/boot-apolloos" RAM:boot-apolloos
	r 'Run >NIL: <NIL: Execute RAM:boot-apolloos' 15 > /dev/null
	os=$(wait_up 25) || { echo "V4 did not come back" >&2; exit 1; }
	[ "$os" = ApolloOS ] || { echo "came up in $os" >&2; exit 1; }
	busy
	put "$HERE/flags-coffinos" RAM:flags-coffinos
	r 'Execute RAM:flags-coffinos' 90 > /dev/null
	echo "ApolloOS (boot flags already back on CoffinOS)"
	;;
to-coffin)
	put "$HERE/to-coffinos" RAM:to-coffinos
	r 'Run >NIL: <NIL: Execute RAM:to-coffinos' 15 > /dev/null
	os=$(wait_up 30) || { echo "V4 did not come back: power-cycle it" >&2; exit 1; }
	echo "$os"
	;;
*) sed -n '2,11p' "$0"; exit 2 ;;
esac
