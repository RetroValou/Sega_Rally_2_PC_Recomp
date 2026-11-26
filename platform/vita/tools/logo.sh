#!/bin/sh
# tools/logo.sh DIR OUT: the optional VPK images of DIR (platform/vita/logo, its README.md) as
# vita-pack-vpk's -a arguments on stdout; a summary on stderr. A missing file keeps the Vita's
# default. The Vita installs only 8-bit indexed PNGs of the exact size (else a failed install or a
# blank image), so a wrong file stops the build. bg.png / startup.png are shown through
# template.xml: DIR's own, or a minimal one written to OUT.
dir=$1 out=$2 found=
check() {   # file width height
    sig=$(od -An -tx1 -N8 "$1" | tr -d ' \n')
    [ "$sig" = "89504e470d0a1a0a" ] || { echo "[vita] $1: not a PNG file" >&2; exit 1; }
    w=$(od -An -tu1 -j16 -N4 "$1" | awk '{print $1*16777216+$2*65536+$3*256+$4}')
    h=$(od -An -tu1 -j20 -N4 "$1" | awk '{print $1*16777216+$2*65536+$3*256+$4}')
    dt=$(od -An -tu1 -j24 -N2 "$1" | awk '{print $1" "$2}')
    [ "$w" = "$2" ] && [ "$h" = "$3" ] || { echo "[vita] $1: ${w}x${h}, the Vita needs $2x$3" >&2; exit 1; }
    [ "$dt" = "8 3" ] || { echo "[vita] $1: not an 8-bit indexed PNG (256-colour palette); convert it: pngquant --force --output out.png 256 in.png" >&2; exit 1; }
}
args=
for e in "icon0.png 128 128 sce_sys/icon0.png" \
         "bg.png 840 500 sce_sys/livearea/contents/bg.png" \
         "startup.png 280 158 sce_sys/livearea/contents/startup.png" \
         "pic0.png 960 544 sce_sys/pic0.png"; do
    set -- $e
    [ -f "$dir/$1" ] || continue
    check "$dir/$1" "$2" "$3"
    args="$args -a $dir/$1=$4" found="$found $1"
done
if [ -f "$dir/template.xml" ]; then
    args="$args -a $dir/template.xml=sce_sys/livearea/contents/template.xml" found="$found template.xml"
elif [ -f "$dir/bg.png" ] || [ -f "$dir/startup.png" ]; then
    t=$out/livearea_template.xml
    {
        echo '<?xml version="1.0" encoding="utf-8"?>'
        echo '<livearea style="a1" format-ver="01.00" content-rev="1">'
        [ -f "$dir/bg.png" ] && printf '  <livearea-background>\n    <image>bg.png</image>\n  </livearea-background>\n'
        [ -f "$dir/startup.png" ] && printf '  <gate>\n    <startup-image>startup.png</startup-image>\n  </gate>\n'
        echo '</livearea>'
    } > "$t"
    args="$args -a $t=sce_sys/livearea/contents/template.xml" found="$found template.xml(generated)"
fi
echo "[vita] VPK images:${found:- none (the Vita's defaults)}" >&2
echo "$args"
