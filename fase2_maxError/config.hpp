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

// Lado de la ventana cuadrada (bloque) que se convierte en un vector.
// Vector resultante = WINDOW_SIZE * WINDOW_SIZE * CHANNELS componentes.
constexpr uint32_t WINDOW_SIZE = 2;

// Dimensiones esperadas de las imagenes de esta mision (informativo: se
// usa para avisos/validaciones, no para forzar nada — el codigo funciona
// igual con otras dimensiones si algun dia hiciera falta).
constexpr uint32_t IMAGE_WIDTH  = 64;
constexpr uint32_t IMAGE_HEIGHT = 64;

// Profundidad de bits por muestra del sensor. EuroSAT (RGB de 8 bits) -> 8.
// Sensores cientificos con mas rango dinamico (ej. infrarrojo de 12/16
// bits) cambiarian esto.
constexpr uint32_t BITS_PER_SAMPLE = 8;
constexpr uint32_t MAX_SAMPLE_VALUE = (1u << BITS_PER_SAMPLE) - 1; // 255 para 8 bits

// FASE 2: parametro k de la codificacion Rice para las diferencias de
// offset entre bloques comprimidos consecutivos. Un k mas bajo favorece
// diferencias muy pequeñas (cerca de 0) pero penaliza fuerte las grandes;
// un k mas alto reparte el coste de forma mas uniforme. 4 es un punto de
// partida razonable para datos de 8 bits; ajustar segun el corpus real.
constexpr uint8_t OFFSET_RICE_K = 4;

} // namespace vqconfig
