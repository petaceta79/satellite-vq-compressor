# vqcompress — Prototipo EuroSAT (VQ + Huffman + modo de escape)

Compresión con pérdida controlada basada en cuantización vectorial, con un
modo de escape para los bloques que no se parecen a ningún patrón del
codebook. Configurado para EuroSAT (imágenes RGB de 64×64).

## Filosofía de diseño: máxima modularidad

Cada pieza vive en su propio fichero, con una única responsabilidad, para
que reutilizar esto en otra misión sea sustituir una pieza, no reescribir
el sistema:

| Fichero | Responsabilidad |
|---|---|
| `config.hpp` | **Único punto de configuración.** Canales, tamaño de ventana, dimensiones esperadas, profundidad de bits. Cambiar de misión = editar esto y recompilar. |
| `common.hpp` | Formato de imagen (VQIM propio + lectura/escritura PGM/PPM) |
| `vq.hpp` | Extracción de bloques y clustering k-means — no sabe nada de Huffman ni de escape |
| `huffman.hpp` | Árbol de Huffman + `BitWriter`/`BitReader` — no sabe nada de imágenes |
| `codebook.hpp` | Formato del fichero de codebook (.vqcb) |
| `escape.hpp` | Modo de escape: flag de 1 bit + lectura/escritura de bloques en crudo — completamente aislado, se puede sustituir por otra estrategia sin tocar el resto |
| `trainer.cpp` | Programa: entrena el codebook (offline) |
| `encoder.cpp` | Programa: comprime una imagen (online, a bordo) |
| `decoder.cpp` | Programa: descomprime una imagen (online, en tierra) |
| `scripts/prepare_dataset.py` | Conversión del dataset original (JPEG) a VQIM + split 85/15 — vive en Python porque es un adaptador de formato, no parte del algoritmo |

## `config.hpp`: cambiar de misión sin tocar el resto del código

```cpp
constexpr uint32_t CHANNELS = 3;        // 1 = infrarrojo, 3 = RGB, N = multiespectral
constexpr uint32_t WINDOW_SIZE = 4;     // lado de la ventana cuadrada
constexpr uint32_t IMAGE_WIDTH  = 64;   // dimensiones esperadas (informativo)
constexpr uint32_t IMAGE_HEIGHT = 64;
constexpr uint32_t BITS_PER_SAMPLE = 8; // profundidad del sensor
```

`trainer`, `encoder` y `decoder` leen estas constantes en tiempo de
compilación — no se pasan por línea de comandos. Esto es intencional: evita
poder invocar el encoder con una configuración que no coincide con la del
codebook, algo crítico cuando el binario corre solo, sin supervisión, a
bordo de un satélite.

## Compilación

```bash
g++ -std=c++17 -O2 -Wall -o trainer trainer.cpp
g++ -std=c++17 -O2 -Wall -o encoder encoder.cpp
g++ -std=c++17 -O2 -Wall -o decoder decoder.cpp
g++ -std=c++17 -O2 -Wall -o tools/gen_test_image tools/gen_test_image.cpp
g++ -std=c++17 -O2 -Wall -o tools/compare tools/compare.cpp
```

## El modo de escape

Cada bloque se precede de **1 bit de flag**:
- `1` → comprimido: le sigue el código Huffman del centroide más parecido.
- `0` → escape: le siguen los valores en crudo del bloque, bit a bit, con
  el ancho nativo del sensor (`BITS_PER_SAMPLE`).

El escape es, literalmente, el código más corto posible (1 bit — no puede
haber nada más corto), tal como se pidió: minimiza el overhead de los
bloques que no comprimen bien sin depender de ninguna estimación de
frecuencia del entrenamiento. La decisión de escapar la toma el
**codificador**, comparando el MSE del bloque contra su centroide más
cercano frente a un umbral que se pasa por línea de comandos — el
entrenador no necesita saber nada de esto.

**Peor caso (ninguna redundancia, todo escapa):** el fichero comprimido
crece respecto al original, pero de forma mínima y acotada — solo
`nº_bloques / 8` bytes de overhead (más la cabecera fija de 32 bytes). Con
una imagen EuroSAT de 64×64 y ventana 4×4 (256 bloques), el peor caso son
64 bytes extra sobre 12 288 — un 0.5%. Verificado en las pruebas de este
prototipo.

## 1. Entrenador

```bash
./trainer <K> <salida.vqcb> <img1> [img2 ...]

# Ejemplo
./trainer 64 codebook.vqcb train_1.vqim train_2.vqim ...
```

Ya no recibe canales ni tamaño de ventana por argumento — los toma de
`config.hpp`. Solo pide `K` (tamaño del codebook) y la lista de imágenes.

## 2. Codificador

```bash
./encoder <codebook.vqcb> <entrada> <salida.vqz> <umbral_mse>
```

`umbral_mse`: error cuadrático medio máximo por componente que se acepta
antes de mandar un bloque a escape. Ejemplos de comportamiento observado en
las pruebas:

| Umbral | Bloques comprimidos | Ratio | Notas |
|---|---|---|---|
| Muy alto (ej. `1e9`) | ~100% | Máximo | Equivale a desactivar el escape |
| Intermedio (ajustar según el corpus) | mezcla | Variable | Compromiso calidad/tamaño |
| `0` | 0% (todo escapa) | Ligeramente < 1:1 | Caso límite, sin pérdida, overhead mínimo verificado |

Imprime estadísticas: bloques comprimidos vs. en escape, ratio de
compresión, MSE/PSNR (calculados solo sobre los bloques comprimidos, ya que
los de escape son exactos por definición).

## 3. Decodificador

```bash
./decoder <codebook.vqcb> <entrada.vqz> <salida>
```

Lee el flag de cada bloque y reconstruye en consecuencia. Informa cuántos
bloques venían en modo escape.

## Preparar el dataset EuroSAT

```bash
pip install pillow --break-system-packages
python3 scripts/prepare_dataset.py /ruta/a/EuroSAT/ ./dataset_preparado/
```

Esto convierte todas las imágenes a VQIM y genera `train_list.txt` (85%) y
`test_list.txt` (15%) con un split reproducible (semilla fija), listos para
el análisis de efectividad:

```bash
./trainer 256 codebook.vqcb $(cat dataset_preparado/train_list.txt)

# Para medir efectividad sobre el 15% de test, comprimir/descomprimir cada
# imagen de test_list.txt y agregar las metricas de ratio y PSNR reportadas
```

## Prueba rápida sin dataset real (imágenes sintéticas)

```bash
for i in 1 2 3 4 5 6 7 8; do ./tools/gen_test_image 64 64 3 $i train_$i.vqim; done
./tools/gen_test_image 64 64 3 999 test.vqim

./trainer 64 codebook.vqcb train_1.vqim train_2.vqim train_3.vqim train_4.vqim train_5.vqim train_6.vqim train_7.vqim train_8.vqim
./encoder codebook.vqcb test.vqim test.vqz 15
./decoder codebook.vqcb test.vqz test_reconstruida.vqim
./tools/compare test.vqim test_reconstruida.vqim
```

## Qué falta para las siguientes fases (fuera de este prototipo)

Ver `02_fases_desarrollo.txt`: normalización por offset (Fase 2) y esquema
multi-escala quadtree (Fase 3), ambas construidas sobre esta misma base sin
rehacer la arquitectura modular.
