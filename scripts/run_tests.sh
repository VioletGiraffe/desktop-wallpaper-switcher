#!/bin/sh

# Builds and runs the tests. Exit code: 1 when the build or a test fails, 2 when the environment is incomplete.
# The Qt kit comes from environment.sh.
# Arguments, all optional, in this order:
#   debug           the debug configuration instead of release
#   build           only build; nobuild only runs what is already built, for a CI job that runs the tests in a step of its own
#   anything else   goes to the test executable, e.g. a Catch2 test spec

set -u

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
CONFIG=release
if [ "${1:-}" = debug ]; then
	CONFIG=debug
	shift
fi

BUILD=1
RUN=1
if [ "${1:-}" = build ]; then
	RUN=""
	shift
elif [ "${1:-}" = nobuild ]; then
	BUILD=""
	shift
fi

cd "${SCRIPT_DIR}/.." || exit 2

if [ -n "${BUILD}" ]; then
	. "${SCRIPT_DIR}/environment.sh"
	"${QMAKE}" -r Tests.pro CONFIG+="${CONFIG}" || exit 1
	make -j"$(getconf _NPROCESSORS_ONLN)" || exit 1
fi
[ -n "${RUN}" ] || exit 0

TESTS="bin/${CONFIG}/WallpaperSwitcherTests"
if [ ! -x "${TESTS}" ]; then
	echo "The ${CONFIG} tests are not built." >&2
	exit 2
fi
# --warn NoTests: a filter that matches nothing exits 0 otherwise, so a broken one would pass silently
"${TESTS}" "$@" --warn NoTests || exit 1
