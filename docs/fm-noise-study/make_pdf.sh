#!/bin/sh
# docs/fm-noise-study.md as a PDF, beside this script. Needs pandoc and Chrome or
# Chromium (PANDOC=, CHROME=, CHROME_FLAGS=, as docs/user-guide-pdf.sh).
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
out="$here/fm-noise-study.pdf"
chrome="${CHROME:-$(command -v chromium google-chrome-stable google-chrome chrome | head -1)}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
"${PANDOC:-pandoc}" "$here/../fm-noise-study.md" -f gfm -t html5 --standalone --embed-resources \
    --metadata pagetitle="How much noise does an FM data session stand?" \
    --resource-path="$here/.." --css "$here/paper.css" -o "$tmp/paper.html"
"$chrome" --headless --disable-gpu ${CHROME_FLAGS:-} --no-pdf-header-footer --user-data-dir="$tmp/profile" \
    --print-to-pdf="$out" "file://$tmp/paper.html" 2>/dev/null
[ -s "$out" ] || { echo "make_pdf: Chrome wrote no PDF" >&2; exit 1; }  # Chrome exits 0 either way
echo "wrote $out"
