#!/usr/bin/env python3
"""
prepare_dataset.py

Prepara el dataset EuroSAT para el pipeline VQ:
  1. Convierte cada imagen (jpg/png/tif) a formato VQIM (el formato binario
     propio que leen trainer/encoder/decoder).
  2. Genera dos listas de ficheros (manifests) con un split reproducible
     85% / 15%, listas para el analisis posterior (entrenar con una parte,
     medir efectividad con la otra).

Este script vive separado del codigo C++ a proposito: es un paso de
"adaptador de formato" (JPEG -> VQIM), no parte del algoritmo de compresion.
Si mañana cambias de dataset o de sensor, se toca este script y nada mas.

Requiere: pip install pillow

Uso:
  python3 prepare_dataset.py <carpeta_eurosat> <carpeta_salida> [--train-ratio 0.85] [--seed 42]

Estructura esperada de <carpeta_eurosat> (la del dataset EuroSAT original):
  carpeta_eurosat/
    AnnualCrop/*.jpg
    Forest/*.jpg
    ...

Salida en <carpeta_salida>:
  images/*.vqim       (todas las imagenes convertidas)
  train_list.txt       (85% de las rutas, una por linea)
  test_list.txt        (15% restante)
"""

import argparse
import random
import struct
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    raise SystemExit("Falta Pillow. Instala con: pip install pillow --break-system-packages")

VALID_EXT = {".jpg", ".jpeg", ".png", ".tif", ".tiff"}


def save_vqim(path: Path, img: Image.Image) -> None:
    """Guarda una imagen PIL en el formato binario propio VQIM."""
    img = img.convert("RGB")  # fuerza 3 canales (EuroSAT RGB)
    w, h = img.size
    channels = 3
    data = img.tobytes()  # ya viene fila por fila, canales intercalados (R,G,B,R,G,B,...)
    with open(path, "wb") as f:
        f.write(b"VQIM")
        f.write(struct.pack("<III", w, h, channels))
        f.write(data)


def main():
    ap = argparse.ArgumentParser(description="Prepara EuroSAT para el pipeline VQ (VQIM + split train/test)")
    ap.add_argument("input_dir", type=Path, help="Carpeta raiz del dataset EuroSAT")
    ap.add_argument("output_dir", type=Path, help="Carpeta de salida")
    ap.add_argument("--train-ratio", type=float, default=0.85, help="Proporcion para entrenamiento (por defecto 0.85)")
    ap.add_argument("--seed", type=int, default=42, help="Semilla para el split reproducible")
    args = ap.parse_args()

    images_out = args.output_dir / "images"
    images_out.mkdir(parents=True, exist_ok=True)

    source_paths = sorted(p for p in args.input_dir.rglob("*") if p.suffix.lower() in VALID_EXT)
    if not source_paths:
        raise SystemExit(f"No se encontraron imagenes en {args.input_dir}")

    print(f"Encontradas {len(source_paths)} imagenes en '{args.input_dir}'")

    converted_paths = []
    skipped = 0
    for i, src in enumerate(source_paths):
        try:
            img = Image.open(src)
        except Exception as e:
            print(f"  Aviso: no se pudo abrir '{src}' ({e}), se omite")
            skipped += 1
            continue

        if img.size != (64, 64):
            print(f"  Aviso: '{src}' es {img.size}, se esperaba (64, 64), se omite")
            skipped += 1
            continue

        # nombre unico y legible: <clase>_<indice>.vqim (la clase es el nombre
        # de la carpeta padre en la estructura tipica de EuroSAT)
        out_name = f"{src.parent.name}_{src.stem}.vqim"
        out_path = images_out / out_name
        save_vqim(out_path, img)
        converted_paths.append(out_path)

        if (i + 1) % 1000 == 0:
            print(f"  ... {i + 1}/{len(source_paths)} procesadas")

    print(f"\nConvertidas: {len(converted_paths)}  |  Omitidas: {skipped}")

    # --- Split reproducible 85/15 ---
    rng = random.Random(args.seed)
    shuffled = converted_paths.copy()
    rng.shuffle(shuffled)

    split_idx = int(len(shuffled) * args.train_ratio)
    train_paths = shuffled[:split_idx]
    test_paths = shuffled[split_idx:]

    train_list = args.output_dir / "train_list.txt"
    test_list = args.output_dir / "test_list.txt"

    with open(train_list, "w") as f:
        f.write("\n".join(str(p.resolve()) for p in train_paths) + "\n")
    with open(test_list, "w") as f:
        f.write("\n".join(str(p.resolve()) for p in test_paths) + "\n")

    print(f"\nSplit ({args.train_ratio:.0%} / {1-args.train_ratio:.0%}, semilla={args.seed}):")
    print(f"  entrenamiento: {len(train_paths)} imagenes -> {train_list}")
    print(f"  prueba:        {len(test_paths)} imagenes -> {test_list}")
    print(f"\nPara entrenar el codebook con la lista completa de entrenamiento:")
    print(f"  ./trainer 256 codebook.vqcb $(cat {train_list})")


if __name__ == "__main__":
    main()
