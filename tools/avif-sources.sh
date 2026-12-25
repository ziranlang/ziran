# Match the decoder pair pinned by the AVIF module.
avif_commit=1aadfad932c98c069a1204261b1856f81f3bc199
avif_digest=ac93983be0cc7188ecfc654ecb77f886243edb3d3827fd45cca14c50b2d813e3
dav1d_commit=54706fc6bc0cdecab7e9593974a4039cc038fca7
dav1d_digest=9edb11a2108b375cc58370354e705feebc93430bb780130363815c1e1ac0c250
cache=${XDG_CACHE_HOME:-$HOME/.cache}/ziran/web-avif
mkdir -p "$cache"
cache=$(realpath "$cache")
extract_source() {
    repo=$1
    revision=$2
    digest=$3
    archive=$cache/$revision.tar.gz
    if [ ! -f "$archive" ]; then
        curl -fsSL -o "$work/source.tar.gz" "https://codeload.github.com/$repo/tar.gz/$revision"
        printf '%s  %s\n' "$digest" "$work/source.tar.gz" | sha256sum -c -
        mv "$work/source.tar.gz" "$archive"
    fi
    printf '%s  %s\n' "$digest" "$archive" | sha256sum -c -
    mkdir "$work/${repo##*/}"
    tar -xzf "$archive" --strip-components=1 -C "$work/${repo##*/}"
}

write_licenses() {
    {
        printf 'libavif\nhttps://github.com/AOMediaCodec/libavif/tree/%s\n\n' "$avif_commit"
        cat "$work/libavif/LICENSE"
        printf '\ndav1d\nhttps://github.com/videolan/dav1d/tree/%s\n\n' "$dav1d_commit"
        cat "$work/dav1d/COPYING"
    } > "$prefix/licenses.txt"
}
