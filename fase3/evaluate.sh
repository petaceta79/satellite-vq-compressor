#!/usr/bin/env bash
# evaluate.sh — Analisis de efectividad sobre el conjunto de test.
#
# Uso:
#   ./evaluate.sh <codebook.vqcb> <test_list.txt> <nivel8> <nivel4> <umbral_mse>

set -euo pipefail

if [ $# -ne 5 ]; then
    echo "Uso: $0 <codebook.vqcb> <test_list.txt> <nivel8> <nivel4> <umbral_mse>"
    exit 1
fi

CODEBOOK="$1"
TEST_LIST="$2"
PARAM1="$3"
PARAM2="$4"
THRESHOLD="$5"

WORKDIR="eval_tmp"
mkdir -p "$WORKDIR"

# Archivo auxiliar para calcular medias
RESULTS="$WORKDIR/results.txt"
: > "$RESULTS"

# Registro completo para posteriores analisis
LOGFILE="$WORKDIR/registro.csv"
echo "imagen,ratio,escape,psnr" > "$LOGFILE"

echo "Evaluando sobre $(wc -l < "$TEST_LIST") imagenes de '$TEST_LIST'..."
echo

while IFS= read -r imgpath; do
    [ -z "$imgpath" ] && continue

    name=$(basename "$imgpath" .vqim)

    vqz="$WORKDIR/$name.vqz"
    rec="$WORKDIR/$name.rec.vqim"

    enc_log=$(./encoder "$CODEBOOK" "$imgpath" "$vqz" "$PARAM1" "$PARAM2" "$THRESHOLD")
    ./decoder "$CODEBOOK" "$vqz" "$rec" > /dev/null
    cmp_log=$(./compare "$imgpath" "$rec")

    # Extraer metricas
    ratio=$(echo "$enc_log" | sed -n 's/.*ratio de compresion: \([0-9.]*\):1/\1/p')
    escape=$(echo "$enc_log" | grep "en escape" | grep -oE '[0-9]+$')
    psnr=$(echo "$cmp_log" | grep "^PSNR" | grep -oE '[0-9.]+' | head -1)

    echo "  $name  ratio=${ratio}:1  escape=${escape}  PSNR=${psnr}dB"

    # Guardar para calcular medias
    echo "$ratio $psnr $escape" >> "$RESULTS"

    # Guardar registro completo
    echo "$name,$ratio,$escape,$psnr" >> "$LOGFILE"

done < "$TEST_LIST"

echo
echo "=== Resumen sobre $(wc -l < "$RESULTS") imagenes ==="

awk '
{
    r += $1
    p += $2
    e += $3
    n++
}
END{
    if(n==0){
        print "No se proceso ninguna imagen."
        exit
    }

    printf "Ratio de compresion medio: %.4f:1\n", r/n
    printf "PSNR medio:                %.4f dB\n", p/n
    printf "Bloques en escape medios:  %.2f\n", e/n
}
' "$RESULTS"

echo
echo "Registro detallado guardado en: $LOGFILE"