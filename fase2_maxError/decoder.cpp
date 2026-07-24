// decoder.cpp
// Fase online (en tierra): reconstruye la imagen a partir de un fichero .vqz
// y el mismo codebook usado para comprimir. Por cada bloque lee primero el
// flag de escape (ver escape.hpp) para saber si le sigue un codigo Huffman
// (con su offset Rice-DPCM, Fase 2) o los valores en crudo.
//
// Uso:
//   decoder <codebook.vqcb> <entrada.vqz> <salida>

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include "config.hpp"
#include "common.hpp"
#include "vq.hpp"
#include "codebook.hpp"
#include "huffman.hpp"
#include "escape.hpp"
#include "offset_codec.hpp"

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "Uso: " << argv[0] << " <codebook.vqcb> <entrada.vqz> <salida>\n";
        return 1;
    }

    try {
        std::string cbPath = argv[1];
        std::string inPath = argv[2];
        std::string outPath = argv[3];

        Codebook cb = loadCodebook(cbPath);
        if (cb.channels != vqconfig::CHANNELS || cb.windowSize != vqconfig::WINDOW_SIZE)
            throw std::runtime_error("El codebook no coincide con config.hpp (canales/ventana).");

        std::ifstream f(inPath, std::ios::binary);
        if (!f) throw std::runtime_error("No se pudo abrir el fichero comprimido: " + inPath);
        char magic[4];
        f.read(magic, 4);
        if (std::string(magic, 4) != "VQEN")
            throw std::runtime_error("Formato invalido (se esperaba VQEN): " + inPath);

        uint32_t width  = readU32(f);
        uint32_t height = readU32(f);
        uint32_t channels = readU32(f);
        uint32_t windowSize = readU32(f);
        uint32_t K = readU32(f);
        uint64_t numBlocks = 0;
        f.read(reinterpret_cast<char*>(&numBlocks), sizeof(numBlocks));

        if (channels != cb.channels || windowSize != cb.windowSize || K != cb.K)
            throw std::runtime_error("El codebook no coincide con el fichero comprimido.");

        std::vector<uint8_t> payload((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());

        HuffmanTree tree = HuffmanTree::build(cb.freqs);
        BitReader reader(payload);

        Image img;
        img.allocate(width, height, channels);

        uint32_t bx = width / windowSize;
        uint32_t by = height / windowSize;
        if ((uint64_t)bx * by != numBlocks)
            throw std::runtime_error("Inconsistencia: numBlocks no coincide con width/height/windowSize.");

        uint32_t dim = vectorDim(windowSize, channels);
        uint64_t numEscaped = 0;
        int32_t lastOffset = 0; // estado del DPCM, simetrico al del encoder

        for (uint32_t y = 0; y < by; ++y) {
            for (uint32_t x = 0; x < bx; ++x) {
                uint32_t flag = reader.readBits(ESCAPE_FLAG_BITS);
                Vec block;
                if (flag == FLAG_COMPRIMIDO) {
                    int32_t delta = readRice(reader, vqconfig::OFFSET_RICE_K);
                    lastOffset += delta;
                    int idx = decodeSymbol(tree, reader);
                    block = denormalizeBlock(cb.centroids[idx], lastOffset);
                } else {
                    block = readRawBlock(reader, dim);
                    numEscaped++;
                }
                writeBlockFromVector(img, x, y, windowSize, block);
            }
        }

        if (outPath.size() >= 4 && (outPath.substr(outPath.size()-4) == ".pgm" || outPath.substr(outPath.size()-4) == ".ppm"))
            savePNM(outPath, img);
        else
            saveImageVQIM(outPath, img);

        std::cout << "Descomprimido '" << inPath << "' -> '" << outPath << "'\n"
                  << "  dimensiones: " << width << "x" << height << ", " << channels << " canal(es)\n"
                  << "  bloques decodificados: " << numBlocks
                  << " (" << numEscaped << " en escape)\n";

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
