#!/usr/bin/env python3
"""
convert_to_vqim.py

Convierte TODAS las imagenes de una carpeta (recursivamente) a formato VQIM,
SIN hacer ningun split train/test. Pensado para cuando tu ya tienes las
carpetas train/ y test/ separadas a mano (a diferencia de prepare_dataset.py,
que asume un dataset sin separar y hace el split el solo).

Uso tipico (una carpeta ya es train, otra ya es test):

  python3 convert_to_vqim.py "../fotos ejemplo/train" ./train_vqim
  python3 convert_to_vqim.py "../fotos ejemplo/test"  ./test_vqim

Cada llamada genera:
  <salida>/*.vqim      -- imagenes convertidas
  <salida>/list.txt     -- lista de rutas absolutas, una por linea,
                            lista para pasarsela al trainer o recorrerla
                            en el analisis (bash: $(cat list.txt))
"""

import argparse
import struct
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    raise SystemExit("Falta Pillow. Instala con: pip3 install pillow --break-system-packages")

VALID_EXT = {".jpg", ".jpeg", ".png", ".tif", ".tiff"}


def save_vqim(path: Path, img: Image.Image) -> None:
    img = img.convert("RGB")
    w, h = img.size
    with open(path, "wb") as f:
        f.write(b"VQIM")
        f.write(struct.pack("<III", w, h, 3))
        f.write(img.tobytes())


def main():
    ap = argparse.ArgumentParser(description="Convierte una carpeta de imagenes a VQIM (sin split)")
    ap.add_argument("input_dir", type=Path, help="Carpeta con las imagenes de origen (jpg/png/tif)")
    ap.add_argument("output_dir", type=Path, help="Carpeta de salida")
    ap.add_argument("--expect-size", type=int, nargs=2, default=[64, 64],
                     help="Tamaño esperado W H (por defecto 64 64); las que no coincidan se omiten")
    args = ap.parse_args()

    args.output_dir.mkdir(parents=True, exist_ok=True)
    expected = tuple(args.expect_size)

    source_paths = sorted(p for p in args.input_dir.rglob("*") if p.suffix.lower() in VALID_EXT)
    if not source_paths:
        raise SystemExit(f"No se encontraron imagenes en {args.input_dir}")

    print(f"Encontradas {len(source_paths)} imagenes en '{args.input_dir}'")

    converted = []
    skipped = 0
    for src in source_paths:
        try:
            img = Image.open(src)
        except Exception as e:
            print(f"  Aviso: no se pudo abrir '{src}' ({e}), se omite")
            skipped += 1
            continue
        if img.size != expected:
            print(f"  Aviso: '{src}' es {img.size}, se esperaba {expected}, se omite")
            skipped += 1
            continue
        out_path = args.output_dir / (src.stem + ".vqim")
        save_vqim(out_path, img)
        converted.append(out_path)

    list_path = args.output_dir / "list.txt"
    with open(list_path, "w") as f:
        f.write("\n".join(str(p.resolve()) for p in converted) + "\n")

    print(f"\nConvertidas: {len(converted)}  |  Omitidas: {skipped}")
    print(f"Lista guardada en: {list_path}")


if __name__ == "__main__":
    main()
