# What Ziran downloads or builds for itself lies in build/tools of this SDK, in the one
# version that it needs. A script sets `root` to the SDK and then reads this file.
case ${BUILD_DIR:=build} in
    /*) tools=$BUILD_DIR/tools ;;
    *) tools=$root/$BUILD_DIR/tools ;;
esac

# keep_in FOLDER: change this folder alone. Another build that needs it waits here.
keep_in() {
    kept=$1
    mkdir -p "$kept" && exec 9<"$kept" && flock 9 || { echo "cannot write to $kept" >&2; exit 1; }
}

# Set `work` to an empty folder that is gone at the end.
start_work() {
    work=$kept/unfinished
    rm -rf "$work"
    trap 'rm -rf "$work"' EXIT
    trap 'exit 1' HUP INT TERM
    mkdir "$work"
}

# For a script that goes on with something else.
end_work() {
    rm -rf "$work"
    trap - EXIT HUP INT TERM
}

# is_kept NAME KEY: whether NAME was made from what KEY stands for.
is_kept() {
    [ -e "$kept/$1" ] && [ "$(cat "$kept/$1.from" 2>/dev/null)" = "$2" ]
}

# keep MADE NAME KEY: put a finished file or folder in the place of the old one.
keep() {
    rm -rf "$kept/$2.from" "${kept:?}/$2"
    mv "$1" "$kept/$2"
    printf '%s\n' "$3" >"$kept/$2.from"
}

has_digest() {
    case ${#2} in 128) sum=sha512sum ;; *) sum=sha256sum ;; esac
    [ -f "$1" ] && printf '%s  %s\n' "$2" "$1" | $sum -c - >/dev/null 2>&1
}

# fetch URL FILE DIGEST: download FILE, unless it is there already.
fetch() {
    has_digest "$2" "$3" && return
    rm -f "$2.new"
    curl -fsSL --retry 3 --retry-all-errors "$1" -o "$2.new" ||
        { echo "cannot download $1" >&2; exit 1; }
    has_digest "$2.new" "$3" || { echo "wrong checksum: $1" >&2; exit 1; }
    mv -f "$2.new" "$2"
}
