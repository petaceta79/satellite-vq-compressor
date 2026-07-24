#!/usr/bin/env bash
# evaluate_time.sh
#
# Uso:
#   ./evaluate_time.sh <codebook.vqcb> <test_list.txt> <nivel8> <nivel4> <umbral>

set -euo pipefail


if [ $# -ne 5 ]; then
    echo "Uso: $0 <codebook.vqcb> <test_list.txt> <nivel8> <nivel4> <umbral>"
    exit 1
fi

CODEBOOK="$1"
TEST_LIST="$2"
PARAM1="$3"
PARAM2="$4"
THRESHOLD="$5"

WORKDIR="eval_time"
mkdir -p "$WORKDIR"

LOG="$WORKDIR/rendimiento.csv"

echo "imagen,tiempo_comp_ms,tiempo_desc_ms,tamano_original,tamano_comprimido,ratio,escape,psnr" > "$LOG"

echo "Procesando $(wc -l < "$TEST_LIST") imágenes..."
echo

while IFS= read -r imgpath; do

    [ -z "$imgpath" ] && continue

    name=$(basename "$imgpath" .vqim)

    vqz="$WORKDIR/$name.vqz"
    rec="$WORKDIR/$name.rec.vqim"

    ####################################
    # Compresión
    ####################################

    start=$(date +%s%N)

    enc_log=$(../encoder "$CODEBOOK" "$imgpath" "$vqz" "$PARAM1" "$PARAM2" "$THRESHOLD")

    end=$(date +%s%N)

    tiempo_comp=$(( (end-start)/1000000 ))

    ####################################
    # Descompresión
    ####################################

    start=$(date +%s%N)

    ../decoder "$CODEBOOK" "$vqz" "$rec" > /dev/null

    end=$(date +%s%N)

    tiempo_desc=$(( (end-start)/1000000 ))

    ####################################
    # Comparación
    ####################################

    cmp_log=$(../compare "$imgpath" "$rec")

    ####################################
    # Extraer métricas
    ####################################

    ratio=$(echo "$enc_log" | sed -n 's/.*ratio de compresion: \([0-9.]*\):1/\1/p')

    escape=$(echo "$enc_log" | grep "en escape" | grep -oE '[0-9]+$')

    psnr=$(echo "$cmp_log" | grep "^PSNR" | grep -oE '[0-9.]+' | head -1)

    tam_orig=$(stat -c%s "$imgpath")
    tam_comp=$(stat -c%s "$vqz")

    echo "$name,$tiempo_comp,$tiempo_desc,$tam_orig,$tam_comp,$ratio,$escape,$psnr" >> "$LOG"

    echo "$name"

done < "$TEST_LIST"

echo
echo "=== Resumen ==="

awk -F',' '
NR>1{
    tc+=$2
    td+=$3
    ro+=$4
    rc+=$5
    n++
}
END{
    if(n==0){
        print "No se procesó ninguna imagen."
        exit
    }

    printf("Tiempo medio de compresión:     %.3f ms\n", tc/n)
    printf("Tiempo medio de descompresión:  %.3f ms\n", td/n)
    printf("Tamaño original medio:          %.0f bytes\n", ro/n)
    printf("Tamaño comprimido medio:        %.0f bytes\n", rc/n)

    throughput = (ro/1048576.0)/(tc/1000.0)
    printf("Velocidad media de compresión:  %.2f MB/s\n", throughput)
}
' "$LOG"

echo
echo "Registro guardado en:"
echo "  $LOG"