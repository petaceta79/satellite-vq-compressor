// encoder.cpp
// Fase online (a bordo): comprime una imagen usando un codebook ya entrenado.
// Los bloques que no se parecen lo suficiente a ningun centroide (segun el
// umbral de error) se transmiten en modo escape (ver escape.hpp).
//
// Uso:
//   encoder <codebook.vqcb> <entrada> <salida.vqz> <umbral_mse>
//
// <umbral_mse>: error cuadratico medio maximo por componente que se acepta
// antes de mandar un bloque a modo escape. Mas bajo -> mas fidelidad, mas
// bloques en escape, menos compresion. Mas alto -> mas compresion, menos
// fidelidad. Para desactivar el escape (forzar siempre compresion, como en
// el prototipo inicial), usa un umbral muy grande, ej. 1e9.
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
//              (0=escape+crudo, 1=comprimido+codigo Huffman)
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

        for (uint32_t y = 0; y < by; ++y) {
            for (uint32_t x = 0; x < bx; ++x) {
                Vec v = extractBlockVector(img, x, y, cb.windowSize);
                int idx = nearestCentroid(v, cb.centroids);
                double mse = blockMSE(v, cb.centroids[idx]);

                if (mse <= threshold) {
                    writer.writeBits(FLAG_COMPRIMIDO, ESCAPE_FLAG_BITS);
                    const HuffmanCode& code = tree.codes[idx];
                    writer.writeBits(code.bits, code.length);
                    sumSqErrorCompressed += mse * v.size();
                } else {
                    writer.writeBits(FLAG_ESCAPE, ESCAPE_FLAG_BITS);
                    writeRawBlock(writer, v);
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
