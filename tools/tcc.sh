#!/bin/sh
# Runs TCC as the C compiler of a build: make TCC=1. It compiles fastest, and its programs
# run slowest. A tcc on PATH is used if it has thread-local variables and atomic
# operations, which 0.9.27 has not. Otherwise this builds one pinned version once in the
# build folder of the SDK, with cc.
commit=ec246b34fea6d0ff5851f954194a9cfa392067ce
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd) || exit

fail() {
  echo "tcc: $1. Install a newer TCC (https://repo.or.cz/tinycc.git), or build with TCC=0." >&2
  exit 1
}

suitable() {
  printf '#include <stdatomic.h>\n_Thread_local int a;\nint b = __ATOMIC_RELAXED;\n' |
    "$1" -c -o /dev/null - >/dev/null 2>&1
}

. "$root/tools/kept.sh"
folder=$tools/tcc/installed
tool=$folder/bin/tcc
# TCC finds its own files by the folder that it was built for.
wanted="$commit $folder"
made=
if [ -x "$tool" ]; then
  read -r made <"$folder.from"
fi
if [ "$made" != "$wanted" ]; then
  installed=$(command -v tcc) || installed=
  if [ -n "$installed" ] && suitable "$installed"; then
    tool=$installed
  else
    # One build at a time. The others wait and use its result.
    keep_in "$tools/tcc"
    if ! is_kept installed "$wanted"; then
      start_work
      echo "Building TCC $commit" >&2
      # Git checks the files against the commit.
      mkdir "$work/source" && git init -q --bare "$work/git" &&
        git -C "$work/git" fetch -q --depth 1 https://github.com/TinyCC/tinycc.git "$commit" &&
        git -C "$work/git" archive "$commit" | tar -x -C "$work/source" &&
        [ -f "$work/source/tcc.c" ] || fail "cannot download its source"
      printf '#!/bin/sh\nexec cc -w "$@"\n' >"$work/cc"
      chmod u+x "$work/cc"
      (
        cd "$work/source" && unset MAKEFLAGS MFLAGS MAKELEVEL &&
          ./configure --prefix="$folder" --cc="$work/cc" && make && make install DESTDIR="$work/new"
      ) >"$work/log" 2>&1 || { tail -n 5 "$work/log" >&2; fail "cannot build its source"; }
      keep "$work/new$folder" installed "$wanted" || fail "cannot write to $tools/tcc"
      end_work
    fi
    exec 9<&-
  fi
fi
# The options that a build gives GCC and Clang and that TCC does not know.
header=1
preprocess=
rule=
count=$#
while [ "$count" -gt 0 ]; do
  option=$1
  shift
  count=$((count - 1))
  case "$option" in
    # Build caches ask for the programs behind the driver. TCC is one program.
    -print-prog-name=*) echo "$tool"; exit ;;
    # These only make a file smaller, or keep comments for warnings.
    -Wl,--gc-sections | -CC) ;;
    -E) preprocess=1; set -- "$@" -E ;;
    -MF) rule=$1; set -- "$@" -MF ;;
    # The rule in a dependency file is named after the output.
    -MT) shift; count=$((count - 1)) ;;
    -iquote) set -- "$@" -I ;;
    # Preprocessed text already has the header.
    cpp-output) header=; set -- "$@" c ;;
    *) set -- "$@" "$option" ;;
  esac
done
if [ -n "$header" ]; then
  set -- -include "$root/src/platform/posix/tcc.h" "$@"
fi
# With -E it writes no dependency file, so a second run does.
if [ -n "$preprocess" ] && [ -n "$rule" ]; then
  "$tool" -w "$@" || exit
  count=$#
  while [ "$count" -gt 0 ]; do
    option=$1
    shift
    count=$((count - 1))
    case "$option" in
      -E | -MD) ;;
      -MF | -o) shift; count=$((count - 1)) ;;
      *) set -- "$@" "$option" ;;
    esac
  done
  exec "$tool" -w -M "$@" >"$rule"
fi
exec "$tool" -w "$@"
