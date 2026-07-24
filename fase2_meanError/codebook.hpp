// codebook.hpp
// Formato del fichero de codebook (.vqcb), generado por el entrenador y
// consumido tanto por el codificador como por el decodificador.
//
//   offset 0:  magic "VQCB"        (4 bytes)
//   offset 4:  windowSize (uint32 LE)
//   offset 8:  channels   (uint32 LE)
//   offset 12: K          (uint32 LE)   numero de centroides
//   offset 16: K * vectorDim floats (float32 LE)   -- centroides
//   luego:     K * uint64 LE                        -- frecuencias de entrenamiento
//
// vectorDim = windowSize * windowSize * channels

#pragma once
#include <cstdint>
#include <vector>
#include <fstream>
#include <stdexcept>
#include <string>
#include "vq.hpp"

struct Codebook {
    uint32_t windowSize = 0;
    uint32_t channels = 0;
    uint32_t K = 0;
    std::vector<Vec> centroids;
    std::vector<uint64_t> freqs;
};

inline void saveCodebook(const std::string& path, const Codebook& cb) {
    std::ofstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("No se pudo crear el codebook: " + path);
    f.write("VQCB", 4);
    writeU32(f, cb.windowSize);
    writeU32(f, cb.channels);
    writeU32(f, cb.K);
    for (const auto& c : cb.centroids)
        f.write(reinterpret_cast<const char*>(c.data()), (std::streamsize)(c.size() * sizeof(float)));
    for (uint64_t fr : cb.freqs)
        f.write(reinterpret_cast<const char*>(&fr), sizeof(uint64_t));
    if (!f) throw std::runtime_error("Error al escribir el codebook: " + path);
}

inline Codebook loadCodebook(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("No se pudo abrir el codebook: " + path);
    char magic[4];
    f.read(magic, 4);
    if (std::string(magic, 4) != "VQCB")
        throw std::runtime_error("Formato de codebook invalido (se esperaba VQCB): " + path);
    Codebook cb;
    cb.windowSize = readU32(f);
    cb.channels   = readU32(f);
    cb.K          = readU32(f);
    uint32_t dim = vectorDim(cb.windowSize, cb.channels);
    cb.centroids.resize(cb.K, Vec(dim));
    for (auto& c : cb.centroids)
        f.read(reinterpret_cast<char*>(c.data()), (std::streamsize)(c.size() * sizeof(float)));
    cb.freqs.resize(cb.K);
    for (auto& fr : cb.freqs)
        f.read(reinterpret_cast<char*>(&fr), sizeof(uint64_t));
    if (!f) throw std::runtime_error("Fichero de codebook truncado: " + path);
    return cb;
}
