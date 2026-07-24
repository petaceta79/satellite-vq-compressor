// encoder.cpp
// Fase online (a bordo): comprime una imagen usando un codebook ya entrenado.
// Los bloques que no se parecen lo suficiente a ningun centroide (segun el
// umbral de error) se transmiten en modo escape (ver escape.hpp).
//
// FASE 2: cada bloque que SI se comprime se normaliza antes de compararlo
// contra el codebook (ver offset_codec.hpp) — se separa su offset (brillo)
// de su forma. El offset se transmite en diferencial (DPCM) respecto al
// offset del bloque comprimido anterior, codificado con Rice. Los bloques
// en escape NO usan offset: transmiten sus valores absolutos tal cual,
// exactamente igual que en la Fase 1.
//
// Uso:
//   encoder <codebook.vqcb> <entrada> <salida.vqz> <umbral_mse>
//
// <umbral_mse>: error cuadratico medio maximo por componente (sobre el
// bloque YA NORMALIZADO, es decir, error de FORMA, no de brillo) que se
// acepta antes de mandar un bloque a modo escape.
//
// Formato del fichero comprimido (.vqz):
//   offset 0:  magic "VQEN"         (4 bytes)
//   offset 4:  origWidth  (uint32 LE)
//   offset 8:  origHeight (uint32 LE)
//   offset 12: channels   (uint32 LE)
//   offset 16: windowSize (uint32 LE)
//   offset 20: K          (uint32 LE)
//   offset 24: numBlocks  (uint64 LE)
//   offset 32: flujo de bits: por cada bloque, 1 bit de flag
//              (0=escape+crudo, 1=comprimido+offset Rice+codigo Huffman)
//
// Nota: esta version simple NO hace padding — si width/height no son
// multiplo de windowSize, el sobrante de los bordes se descarta.

#include <iostream>
#include <fstream>
#include <string>
#include <cmath>
#include "config.hpp"
#include "common.hpp"
#include "vq.hpp"
#include "codebook.hpp"
#include "huffman.hpp"
#include "escape.hpp"
#include "offset_codec.hpp"

int main(int argc, char** argv) {
    if (argc != 5) {
        std::cerr << "Uso: " << argv[0] << " <codebook.vqcb> <entrada> <salida.vqz> <umbral_mse>\n";
        return 1;
    }

    try {
        std::string cbPath = argv[1];
        std::string inPath = argv[2];
        std::string outPath = argv[3];
        double threshold = std::stod(argv[4]);

        Codebook cb = loadCodebook(cbPath);
        if (cb.channels != vqconfig::CHANNELS || cb.windowSize != vqconfig::WINDOW_SIZE)
            throw std::runtime_error("El codebook no coincide con config.hpp (canales/ventana). "
                                      "¿Se entreno con otra configuracion?");

        Image img = loadImageAuto(inPath);
        if (img.channels != cb.channels) {
            std::cerr << "Error: la imagen tiene " << img.channels
                      << " canales pero el codebook espera " << cb.channels << ".\n";
            return 1;
        }

        uint32_t bx, by;
        blockGrid(img, cb.windowSize, bx, by);
        if (bx == 0 || by == 0) {
            std::cerr << "Error: la imagen es mas pequena que la ventana.\n";
            return 1;
        }
        uint32_t usedWidth  = bx * cb.windowSize;
        uint32_t usedHeight = by * cb.windowSize;
        if (usedWidth != img.width || usedHeight != img.height) {
            std::cerr << "Aviso: se recorta a " << usedWidth << "x" << usedHeight
                      << " (sin padding en esta version).\n";
        }

        HuffmanTree tree = HuffmanTree::build(cb.freqs);

        BitWriter writer;
        uint64_t numBlocks = 0, numEscaped = 0;
        double sumSqErrorCompressed = 0.0; // solo de los bloques comprimidos (para PSNR)
        int32_t lastOffset = 0; // estado del DPCM, solo avanza en bloques comprimidos

        for (uint32_t y = 0; y < by; ++y) {
            for (uint32_t x = 0; x < bx; ++x) {
                Vec v = extractBlockVector(img, x, y, cb.windowSize);
                int32_t offset = computeOffset(v);
                Vec shape = normalizeBlock(v, offset);

                int idx = nearestCentroid(shape, cb.centroids);
                double mse = blockMSE(shape, cb.centroids[idx]);           // se mantiene, solo para las estadisticas de PSNR
                double maxErr = blockMaxError(shape, cb.centroids[idx]);    // NUEVO: este es el que decide ahora

                if (maxErr <= threshold) {
                    writer.writeBits(FLAG_COMPRIMIDO, ESCAPE_FLAG_BITS);
                    writeRice(writer, offset - lastOffset, vqconfig::OFFSET_RICE_K);
                    lastOffset = offset;
                    const HuffmanCode& code = tree.codes[idx];
                    writer.writeBits(code.bits, code.length);
                    sumSqErrorCompressed += mse * v.size();
                } else {
                    writer.writeBits(FLAG_ESCAPE, ESCAPE_FLAG_BITS);
                    writeRawBlock(writer, v); // valores absolutos, sin offset
                    numEscaped++;
                }
                numBlocks++;
            }
        }
        writer.flush();

        std::ofstream f(outPath, std::ios::binary);
        if (!f) throw std::runtime_error("No se pudo crear el fichero de salida: " + outPath);
        f.write("VQEN", 4);
        writeU32(f, usedWidth);
        writeU32(f, usedHeight);
        writeU32(f, cb.channels);
        writeU32(f, cb.windowSize);
        writeU32(f, cb.K);
        uint64_t nb = numBlocks;
        f.write(reinterpret_cast<const char*>(&nb), sizeof(nb));
        const auto& bytes = writer.data();
        f.write(reinterpret_cast<const char*>(bytes.data()), (std::streamsize)bytes.size());

        // --- Estadisticas ---
        size_t originalBytes = (size_t)usedWidth * usedHeight * cb.channels;
        size_t compressedBytes = 32 + bytes.size();
        double ratio = (double)originalBytes / (double)compressedBytes;
        uint64_t numCompressed = numBlocks - numEscaped;
        double mseGlobal = numCompressed > 0
            ? sumSqErrorCompressed / (double)(numCompressed * vectorDim(cb.windowSize, cb.channels))
            : 0.0;
        double psnr = mseGlobal > 0 ? 10.0 * std::log10(255.0 * 255.0 / mseGlobal) : 99.99;

        std::cout << "Comprimido '" << inPath << "' -> '" << outPath << "'\n"
                  << "  bloques totales:      " << numBlocks << "\n"
                  << "  bloques comprimidos:  " << numCompressed << " ("
                  << (100.0 * numCompressed / numBlocks) << "%)\n"
                  << "  bloques en escape:    " << numEscaped << " ("
                  << (100.0 * numEscaped / numBlocks) << "%)\n"
                  << "  tamano original:      " << originalBytes << " bytes\n"
                  << "  tamano comprimido:    " << compressedBytes << " bytes\n"
                  << "  ratio de compresion:  " << ratio << ":1\n"
                  << "  MSE (bloques comprimidos): " << mseGlobal << "\n"
                  << "  PSNR (bloques comprimidos): " << psnr << " dB\n";

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
