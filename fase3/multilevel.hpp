// multilevel.hpp
// FASE 3: utilidades compartidas por encoder y decoder para trabajar con
// varios codebooks a la vez (uno por nivel del quadtree). Aislado en su
// propio fichero para que la convencion de nombres de fichero ("_wN" antes
// de la extension) viva en un unico sitio.

#pragma once
#include <array>
#include <string>
#include <stdexcept>
#include "config.hpp"
#include "codebook.hpp"
#include "huffman.hpp"

// "codebook.vqcb" + 4  ->  "codebook_w4.vqcb"
inline std::string makeLevelPath(const std::string& base, uint32_t windowSize) {
    size_t dot = base.find_last_of('.');
    std::string stem = (dot == std::string::npos) ? base : base.substr(0, dot);
    std::string ext  = (dot == std::string::npos) ? ""   : base.substr(dot);
    return stem + "_w" + std::to_string(windowSize) + ext;
}

struct LevelData {
    Codebook cb;
    HuffmanTree tree;
};

// Carga los NUM_LEVELS codebooks (uno por tamaño de vqconfig::WINDOW_SIZES)
// y construye el arbol de Huffman de cada uno. Valida que cada fichero
// coincida con lo que config.hpp espera para ese nivel.
inline std::array<LevelData, vqconfig::NUM_LEVELS> loadAllLevels(const std::string& base) {
    std::array<LevelData, vqconfig::NUM_LEVELS> levels;
    for (int i = 0; i < vqconfig::NUM_LEVELS; ++i) {
        std::string path = makeLevelPath(base, vqconfig::WINDOW_SIZES[i]);
        levels[i].cb = loadCodebook(path);
        if (levels[i].cb.windowSize != vqconfig::WINDOW_SIZES[i] ||
            levels[i].cb.channels   != vqconfig::CHANNELS)
            throw std::runtime_error("El codebook '" + path +
                                      "' no coincide con config.hpp (ventana/canales) para el nivel " +
                                      std::to_string(i) + ".");
        levels[i].tree = HuffmanTree::build(levels[i].cb.freqs);
    }
    return levels;
}

// Semantica de bit en los nodos INTERIORES del quadtree (niveles que aun
// pueden subdividirse). Es distinta de FLAG_ESCAPE/FLAG_COMPRIMIDO
// (escape.hpp), que solo se usa en el nivel hoja (el mas pequeño, donde ya
// no hay nada mas pequeño a lo que subdividir).
constexpr uint32_t NO_SUBDIVIDIR = 0;
constexpr uint32_t SUBDIVIDIR    = 1;
constexpr uint32_t SUBDIVIDE_FLAG_BITS = 1;
