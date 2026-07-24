// compare.cpp
// Compara dos imagenes VQIM (misma resolucion y canales) y calcula MSE/PSNR.
// Uso: compare <img_a.vqim> <img_b.vqim>

#include <iostream>
#include <cmath>
#include "common.hpp"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Uso: " << argv[0] << " <img_a> <img_b>\n";
        return 1;
    }
    Image a = loadImageAuto(argv[1]);
    Image b = loadImageAuto(argv[2]);
    if (a.width != b.width || a.height != b.height || a.channels != b.channels) {
        std::cerr << "Las imagenes no tienen las mismas dimensiones/canales.\n";
        return 1;
    }
    double sumSq = 0.0;
    for (size_t i = 0; i < a.data.size(); ++i) {
        double d = (double)a.data[i] - (double)b.data[i];
        sumSq += d * d;
    }
    double mse = sumSq / (double)a.data.size();
    double psnr = mse > 0 ? 10.0 * std::log10(255.0 * 255.0 / mse) : 99.99;
    std::cout << "MSE:  " << mse << "\nPSNR: " << psnr << " dB\n";
    return 0;
}
