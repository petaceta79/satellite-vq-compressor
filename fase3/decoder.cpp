// decoder.cpp
// FASE 3: reconstruye una imagen comprimida con el esquema quadtree. No
// necesita los umbrales (esos ya decidieron la estructura del arbol al
// comprimir); solo necesita recorrer el arbol leyendo los mismos bits de
// subdivision/escape que escribio el encoder, en el mismo orden.
//
// Uso:
//   decoder <codebook_base.vqcb> <entrada.vqz> <salida>

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <array>
#include "config.hpp"
#include "common.hpp"
#include "vq.hpp"
#include "codebook.hpp"
#include "huffman.hpp"
#include "escape.hpp"
#include "offset_codec.hpp"
#include "multilevel.hpp"

struct DecodeStats {
    uint64_t compressedByLevel[vqconfig::NUM_LEVELS] = {};
    uint64_t escapedLeaf = 0;
};

static void decodeNode(BitReader& reader,
                        std::array<LevelData, vqconfig::NUM_LEVELS>& levels,
                        Image& img,
                        uint32_t x0, uint32_t y0, int level,
                        int32_t& lastOffset,
                        DecodeStats& stats) {
    uint32_t ws = vqconfig::WINDOW_SIZES[level];
    uint32_t bx = x0 / ws, by = y0 / ws;
    bool isLeafLevel = (level == vqconfig::NUM_LEVELS - 1);

    if (!isLeafLevel) {
        uint32_t bit = reader.readBits(SUBDIVIDE_FLAG_BITS);
        if (bit == NO_SUBDIVIDIR) {
            int32_t delta = readRice(reader, vqconfig::OFFSET_RICE_K);
            lastOffset += delta;
            int idx = decodeSymbol(levels[level].tree, reader);
            Vec block = denormalizeBlock(levels[level].cb.centroids[idx], lastOffset);
            writeBlockFromVector(img, bx, by, ws, block);
            stats.compressedByLevel[level]++;
        } else {
            uint32_t half = ws / 2;
            decodeNode(reader, levels, img, x0,      y0,      level+1, lastOffset, stats);
            decodeNode(reader, levels, img, x0+half, y0,      level+1, lastOffset, stats);
            decodeNode(reader, levels, img, x0,      y0+half, level+1, lastOffset, stats);
            decodeNode(reader, levels, img, x0+half, y0+half, level+1, lastOffset, stats);
        }
    } else {
        uint32_t flag = reader.readBits(ESCAPE_FLAG_BITS);
        if (flag == FLAG_COMPRIMIDO) {
            int32_t delta = readRice(reader, vqconfig::OFFSET_RICE_K);
            lastOffset += delta;
            int idx = decodeSymbol(levels[level].tree, reader);
            Vec block = denormalizeBlock(levels[level].cb.centroids[idx], lastOffset);
            writeBlockFromVector(img, bx, by, ws, block);
            stats.compressedByLevel[level]++;
        } else {
            uint32_t dim = vectorDim(ws, vqconfig::CHANNELS);
            Vec block = readRawBlock(reader, dim);
            writeBlockFromVector(img, bx, by, ws, block);
            stats.escapedLeaf++;
        }
    }
}

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "Uso: " << argv[0] << " <codebook_base.vqcb> <entrada.vqz> <salida>\n";
        return 1;
    }

    try {
        std::string cbBase = argv[1];
        std::string inPath = argv[2];
        std::string outPath = argv[3];

        auto levels = loadAllLevels(cbBase);

        std::ifstream f(inPath, std::ios::binary);
        if (!f) throw std::runtime_error("No se pudo abrir el fichero comprimido: " + inPath);
        char magic[4];
        f.read(magic, 4);
        if (std::string(magic, 4) != "VQE3")
            throw std::runtime_error("Formato invalido (se esperaba VQE3): " + inPath);

        uint32_t origWidth  = readU32(f);
        uint32_t origHeight = readU32(f);
        uint32_t channels   = readU32(f);
        if (channels != vqconfig::CHANNELS)
            throw std::runtime_error("El fichero comprimido no coincide con config.hpp (canales).");

        std::vector<uint8_t> payload((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        BitReader reader(payload);

        uint32_t rootSize = vqconfig::WINDOW_SIZES[0];
        uint32_t paddedWidth  = ((origWidth  + rootSize - 1) / rootSize) * rootSize;
        uint32_t paddedHeight = ((origHeight + rootSize - 1) / rootSize) * rootSize;

        Image img;
        img.allocate(paddedWidth, paddedHeight, channels);

        int32_t lastOffset = 0;
        DecodeStats stats;
        uint32_t tilesX = paddedWidth / rootSize;
        uint32_t tilesY = paddedHeight / rootSize;
        for (uint32_t ty = 0; ty < tilesY; ++ty)
            for (uint32_t tx = 0; tx < tilesX; ++tx)
                decodeNode(reader, levels, img, tx * rootSize, ty * rootSize, /*level=*/0, lastOffset, stats);

        // Recortar de vuelta a las dimensiones originales (se descarta el
        // relleno de borde añadido por el encoder, si lo hubo).
        Image cropped;
        cropped.allocate(origWidth, origHeight, channels);
        for (uint32_t y = 0; y < origHeight; ++y)
            for (uint32_t x = 0; x < origWidth; ++x)
                for (uint32_t c = 0; c < channels; ++c)
                    cropped.at(x, y, c) = img.at(x, y, c);

        if (outPath.size() >= 4 && (outPath.substr(outPath.size()-4) == ".pgm" || outPath.substr(outPath.size()-4) == ".ppm"))
            savePNM(outPath, cropped);
        else
            saveImageVQIM(outPath, cropped);

        std::cout << "Descomprimido '" << inPath << "' -> '" << outPath << "'\n"
                  << "  dimensiones: " << origWidth << "x" << origHeight << ", " << channels << " canal(es)\n";
        for (int i = 0; i < vqconfig::NUM_LEVELS; ++i)
            std::cout << "  comprimidos en " << vqconfig::WINDOW_SIZES[i] << "x" << vqconfig::WINDOW_SIZES[i]
                      << ": " << stats.compressedByLevel[i] << "\n";
        std::cout << "  en escape: " << stats.escapedLeaf << "\n";

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
