#!/usr/bin/env bash
# evaluate.sh — Analisis de efectividad sobre el conjunto de test.
# Version adaptada a estructura plana (sin carpeta tools/).
#
# Uso:
#   ./evaluate.sh <codebook.vqcb> <test_list.txt> <umbral_mse>

set -euo pipefail

if [ $# -ne 3 ]; then
    echo "Uso: $0 <codebook.vqcb> <test_list.txt> <umbral_mse>"
    exit 1
fi

CODEBOOK="$1"
TEST_LIST="$2"
THRESHOLD="$3"

WORKDIR="eval_tmp"
mkdir -p "$WORKDIR"
RESULTS="$WORKDIR/results.txt"
: > "$RESULTS"

echo "Evaluando sobre $(wc -l < "$TEST_LIST") imagenes de '$TEST_LIST'..."
echo ""

while IFS= read -r imgpath; do
    [ -z "$imgpath" ] && continue
    name=$(basename "$imgpath" .vqim)
    vqz="$WORKDIR/$name.vqz"
    rec="$WORKDIR/$name.rec.vqim"

    enc_log=$(./encoder "$CODEBOOK" "$imgpath" "$vqz" "$THRESHOLD")
    ./decoder "$CODEBOOK" "$vqz" "$rec" > /dev/null
    cmp_log=$(./compare "$imgpath" "$rec")

    ratio=$(echo "$enc_log" | grep "ratio de compresion" | grep -oE '[0-9.]+' | head -1)
    escape_pct=$(echo "$enc_log" | grep "bloques en escape" | grep -oE '\([0-9.]+%\)' | tr -d '(%)')
    psnr=$(echo "$cmp_log" | grep "^PSNR" | grep -oE '[0-9.]+')

    echo "  $name  ratio=${ratio}:1  escape=${escape_pct}%  PSNR=${psnr}dB"
    echo "$ratio $psnr $escape_pct" >> "$RESULTS"
done < "$TEST_LIST"

echo ""
echo "=== Resumen sobre $(wc -l < "$RESULTS") imagenes ==="
awk '{r+=$1; p+=$2; e+=$3; n++}
     END{
        printf "Ratio de compresion medio: %.2f:1\n", r/n
        printf "PSNR medio:                %.2f dB\n", p/n
        printf "Bloques en escape medio:   %.2f%%\n", e/n
     }' "$RESULTS"
