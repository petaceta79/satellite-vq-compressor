// config.hpp
// PUNTO UNICO DE CONFIGURACION DE LA MISION.
//
// Para reutilizar este algoritmo en otro sensor / otra mision, esto es
// (en principio) lo UNICO que hay que tocar y recompilar. El resto del
// codigo (trainer, encoder, decoder, vq.hpp...) es generico y lee estas
// constantes, no tiene ningun valor de sensor "quemado" en el.
//
// Configuracion actual: prototipo sobre EuroSAT (imagenes RGB 64x64).

#pragma once
#include <cstdint>

namespace vqconfig {

// Numero de canales del sensor.
//   1 -> infrarrojo / escala de grises
//   3 -> RGB (EuroSAT, este prototipo)
//   N -> multiespectral (N bandas)
constexpr uint32_t CHANNELS = 3;

// Dimensiones esperadas de las imagenes de esta mision (informativo: se
// usa para avisos/validaciones, no para forzar nada).
constexpr uint32_t IMAGE_WIDTH  = 64;
constexpr uint32_t IMAGE_HEIGHT = 64;

// Profundidad de bits por muestra del sensor. EuroSAT (RGB de 8 bits) -> 8.
constexpr uint32_t BITS_PER_SAMPLE = 8;
constexpr uint32_t MAX_SAMPLE_VALUE = (1u << BITS_PER_SAMPLE) - 1; // 255 para 8 bits

// FASE 2: parametro k de la codificacion Rice para las diferencias de
// offset entre bloques comprimidos consecutivos.
constexpr uint8_t OFFSET_RICE_K = 4;

// ---------------------------------------------------------------
// FASE 3: niveles del quadtree.
//
// Sustituye al antiguo WINDOW_SIZE unico de las Fases 1 y 2. Ahora hay
// varios tamaños de ventana conviviendo en la misma imagen: se prueba
// primero el nivel 0 (el mas grande, la "raiz"); si el error supera su
// umbral, se subdivide en 4 cuadrantes y se prueba el nivel 1 en cada uno;
// y asi hasta el ultimo nivel (el mas pequeño, la "hoja"), donde si el
// error sigue sin caber en el umbral, el bloque va a modo escape (igual
// que en las Fases 1 y 2).
//
// REGLA OBLIGATORIA: cada tamaño debe ser exactamente la mitad del
// anterior, para que la subdivision en 4 cuadrantes sea siempre exacta
// (sin restos). Por defecto: 8x8 -> 4x4 -> 2x2.
//
// Para cambiar la profundidad o los tamaños (ej. añadir un nivel 16x16,
// o quedarse solo en 4x4->2x2), edita estas dos constantes juntas: el
// numero de niveles y el array deben tener siempre la misma longitud.
constexpr int NUM_LEVELS = 3;
constexpr uint32_t WINDOW_SIZES[NUM_LEVELS] = {8, 4, 2};

} // namespace vqconfig
