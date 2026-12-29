# SPDX-License-Identifier: MPL-2.0
# Source from bash in the link output directory. Never depend on ar order.
extract_ordered() {
    local lib=$1 dir=$2 name
    shift 2
    mkdir -p "$dir"
    aarch64-linux-gnu-ar t "$lib" >"$dir/members.txt"
    diff -u <(printf '%s\n' "$@" | LC_ALL=C sort) <(LC_ALL=C sort "$dir/members.txt")
    for name in "$@"; do
        aarch64-linux-gnu-ar p "$lib" "$name" >"$dir/$name"
        test -s "$dir/$name"
    done
}
ppc_members() {
    local parts=({PPC_MMU.cpp,glue.cpp,engine.c,blocks.c,translate.c,start-direct.cpp,tlsf.c,globals.c,support.c}.o)
    extract_ordered "$1" cpu "${parts[@]}"
    cpu=("${parts[@]/#/cpu/}")
    printf '%s\n' "${cpu[@]}" >cpu/order.txt
}
