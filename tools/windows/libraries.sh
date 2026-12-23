#!/bin/sh
# libraries.sh BUILD_DIRECTORY DLLTOOL: put what Windows programs need for windows,
# storage and the network into an SDK build folder. The DLLs go beside the
# compiler, their licences into licenses/, headers and import libraries into
# windows/. Runs in any POSIX shell with curl, unzip and sha256sum, such as the
# one in w64devkit.
set -eu

mkdir -p "$1"
build=$(cd "$1" && pwd)
dlltool=$2
tools=$(cd "$(dirname "$0")" && pwd)
pins=$tools/libraries.txt
cache=${XDG_CACHE_HOME:-$HOME/.cache}/ziran/windows-libraries
mkdir -p "$cache"

fail() {
    echo "Windows libraries: $1" >&2
    exit 1
}

# verify FILE NAME: compare a file with the pinned checksum of NAME.
verify() {
    wanted=$(awk -v name="$2" '$2 == name { print $1 }' "$pins")
    actual=$(sha256sum < "$1")
    [ "${actual%% *}" = "$wanted" ]
}

while read -r digest name address; do
    case "$digest" in \#* | '') continue ;; esac
    if [ -z "$address" ] || { [ -f "$cache/$name" ] && verify "$cache/$name" "$name"; }; then
        continue
    fi
    mkdir -p "$(dirname "$cache/$name")"
    partial=$cache/$name.$$
    curl -fsSL --retry 2 --connect-timeout 20 -o "$partial" "$address" || {
        rm -f "$partial"
        fail "cannot download $address"
    }
    verify "$partial" "$name" || {
        rm -f "$partial"
        fail "$address does not match its checksum in $pins"
    }
    mv -f "$partial" "$cache/$name"
done < "$pins"

work=$(mktemp -d "$build/windows-libraries.XXXXXX")
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
mkdir -p "$work/include" "$work/lib" "$build/licenses" "$build/windows"
cp -R "$cache/EGL" "$cache/GLES3" "$cache/KHR" "$work/include/"
unzip -q -o -j "$cache/angle-2.1.27548.zip" LICENSE \
    runtimes/win-x64/native/av_libglesv2.dll -d "$work"
unzip -q -o -j "$cache/sqlite-dll-win-x64-3520000.zip" -d "$work"
unzip -q -o -j "$cache/sqlite-amalgamation-3520000.zip" \
    sqlite-amalgamation-3520000/sqlite3.h -d "$work/include"
curl=curl-8.24.0_4-win64-mingw
mkdir "$work/include/curl"
unzip -q -o -j "$cache/$curl.zip" "$curl/include/curl/*.h" -d "$work/include/curl"
unzip -q -o -j "$cache/$curl.zip" "$curl/bin/libcurl-x64.dll" \
    "$curl/bin/libcurl-x64.def" -d "$work"
"$dlltool" -m i386:x86-64 -d "$tools/angle.def" -D av_libglesv2.dll \
    -l "$work/lib/libangle.a"
# The same functions, loaded at their first call: a program that draws on the CPU
# links these and runs without the DLL.
"$dlltool" -m i386:x86-64 -d "$tools/angle.def" -D av_libglesv2.dll \
    -y "$work/lib/libangle_delay.a"
"$dlltool" -m i386:x86-64 -d "$work/sqlite3.def" -D sqlite3.dll \
    -l "$work/lib/libsqlite3.a"
"$dlltool" -m i386:x86-64 -d "$work/libcurl-x64.def" -D libcurl-x64.dll \
    -l "$work/lib/libcurl.a"
# The DLL contains the libraries that curl uses.
unzip -p "$cache/$curl.zip" "$curl/COPYING.txt" > "$work/curl.txt"
for part in libressl/COPYING.txt nghttp2/COPYING.txt nghttp3/COPYING.txt \
    ngtcp2/COPYING.txt libssh2/COPYING.txt libpsl/COPYING.txt psl/LICENSE.txt \
    brotli/LICENSE.txt zlibng/LICENSE.md zstd/LICENSE.txt; do
    printf '\n\n%s\n\n' "== ${part%%/*} ==" >> "$work/curl.txt"
    unzip -p "$cache/$curl.zip" "$curl/dep/$part" >> "$work/curl.txt"
done
# SQLite is in the public domain. Its header opens with that statement.
sed -n '3,/^\*\*\*\*/{/^\*\*\*\*/d;s/^\*\* \{0,1\}//;p;}' "$work/include/sqlite3.h" \
    > "$work/sqlite3.txt"

rm -rf "$build/windows/include" "$build/windows/lib"
mv "$work/include" "$work/lib" "$build/windows/"
mv -f "$work/LICENSE" "$build/licenses/av_libglesv2.txt"
mv -f "$work/sqlite3.txt" "$build/licenses/sqlite3.txt"
mv -f "$work/curl.txt" "$build/licenses/libcurl-x64.txt"
for dll in av_libglesv2.dll sqlite3.dll libcurl-x64.dll; do
    verify "$work/$dll" "$dll" || fail "$dll does not match its checksum in $pins"
    mv -f "$work/$dll" "$build/$dll"
done
