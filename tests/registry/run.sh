#!/bin/sh
# Registry end-to-end verification for shared installed applications.
#
# Two native consumers observe the same installed ZX app through an upgrade.
set -eu
cd "$(dirname "$0")/../.."

registry=$(mktemp -d /tmp/ziran-registry-e2e.XXXXXX)
trap 'chmod -R u+rwx "$registry"; rm -rf "$registry"' EXIT
export ZIRAN_APPS_ROOT="$registry/apps"

make -s build/ziran-compile build/ziran-run
mkdir -p build/registry
./build/ziran-compile build tests/registry/probe/probe.ts -o build/registry/probe-v1.zx
./build/ziran-compile build tests/registry/probe/probe-v2.ts -o build/registry/probe-v2.zx
./build/ziran-compile build tests/registry/probe/probe-conflict.ts -o build/registry/probe-conflict.zx
./build/ziran-compile build tests/registry/probe/probe-v3.ts -o build/registry/probe-v3.zx
./build/ziran-compile build tests/registry/consumer-a.ts --target native -o build/registry/consumer-a
./build/ziran-compile build tests/registry/consumer-b.ts --target native -o build/registry/consumer-b
./build/ziran-compile build tests/registry/consumer-badapi.ts --target native -o build/registry/consumer-badapi

expect() {
    description=$1
    shift
    for wanted in "$@"; do
        if ! grep -qF "$wanted" "$registry/out"; then
            echo "FAIL: $description (missing: $wanted)" >&2
            cat "$registry/out" >&2
            exit 1
        fi
    done
}

echo "== install probe sequence 1 =="
tools/install-app tests/registry/probe build/registry/probe-v1.zx
for consumer in a b; do
    "build/registry/consumer-$consumer" >"$registry/out" 2>&1
    expect "consumer $consumer before upgrade" \
        "consumer-$consumer probe api=1" \
        "consumer-$consumer probe version={\"version\":1}" \
        "consumer-$consumer probe api-2=undefined"
done

echo "== upgrade probe to sequence 2 =="
tools/install-app tests/registry/probe/ziran-v2.toml build/registry/probe-v2.zx
build/registry/consumer-a >"$registry/out" 2>&1
expect "consumer A after the upgrade" \
    'consumer-a probe api=1' \
    'consumer-a probe version={"version":2}'
build/registry/consumer-b >"$registry/out" 2>&1
expect "consumer B after the upgrade" \
    'consumer-b probe api=1' \
    'consumer-b probe version={"version":2}'

echo "== rejection legs =="
if tools/install-app tests/registry/probe build/registry/probe-v1.zx >"$registry/out" 2>&1; then
    echo "FAIL: the downgrade was accepted" >&2
    cat "$registry/out" >&2
    exit 1
fi
grep -q 'downgrade rejected' "$registry/out"
if tools/install-app tests/registry/probe/ziran-conflict.toml build/registry/probe-conflict.zx \
    >"$registry/out" 2>&1; then
    echo "FAIL: the conflicting installation was accepted" >&2
    cat "$registry/out" >&2
    exit 1
fi
grep -q 'conflict' "$registry/out"
build/registry/consumer-a >"$registry/out" 2>&1
expect "consumer A after the rejected installs" \
    'consumer-a probe api=1' \
    'consumer-a probe version={"version":2}'

echo "== strict manifest rejections =="
for bad in ziran-bad-dup ziran-bad-unknown ziran-bad-missing ziran-bad-inline \
    ziran-bad-id ziran-bad-path ziran-bad-reserved; do
    if tools/install-app "tests/registry/probe/$bad.toml" build/registry/probe-v1.zx \
        >"$registry/out" 2>&1; then
        echo "FAIL: the invalid manifest $bad was accepted" >&2
        cat "$registry/out" >&2
        exit 1
    fi
done

echo "== runtime identity validation =="
tools/install-app tests/registry/badapi
build/registry/consumer-badapi >"$registry/out" 2>&1
expect "the installation that declares another API" \
    'consumer-badapi identity=undefined'

echo "== concurrent install race =="
race="$registry/race"
mkdir -p "$race/apps"
ZIRAN_APPS_ROOT="$race/apps" \
    tools/install-app tests/registry/probe/ziran-v2.toml build/registry/probe-v2.zx \
    >"$registry/out" 2>&1 &
race_first=$!
ZIRAN_APPS_ROOT="$race/apps" \
    tools/install-app tests/registry/probe/ziran-v3.toml build/registry/probe-v3.zx \
    >>"$registry/out" 2>&1 &
race_second=$!
wait "$race_first" || true
wait "$race_second" || true
grep -q 'installed: probe api 1 sequence 3' "$registry/out"
ZIRAN_APPS_ROOT="$race/apps" build/registry/consumer-a >"$registry/out" 2>&1
expect "the concurrent install race" \
    'consumer-a probe api=1' \
    'consumer-a probe version={"version":3}'

echo "== installer lock contention =="
lock="$ZIRAN_APPS_ROOT/probe/.install.lock"
mkdir "$lock"
if tools/install-app tests/registry/probe/ziran-v3.toml build/registry/probe-v3.zx \
    >"$registry/out" 2>&1; then
    echo "FAIL: the install succeeded while the lock was held" >&2
    cat "$registry/out" >&2
    exit 1
fi
grep -q 'another installer is holding' "$registry/out"
rmdir "$lock"
build/registry/consumer-a >"$registry/out" 2>&1
expect "the installation after the contention check" \
    'consumer-a probe api=1' \
    'consumer-a probe version={"version":2}'

echo "registry end-to-end passed"
