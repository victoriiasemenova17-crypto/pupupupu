
// g++ -std=c++17 -O2 denoise.cpp -o denoise
//./denoise ./images ./out results.csv
#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <sstream>
#include <random>
#include <algorithm>
#include <filesystem>
#include <cmath>
#include <limits>

namespace fs = std::filesystem;

class Image {
private:
    std::string format;
    int w, h, maxValue;
    std::vector<std::vector<int>> data;

    static void skipComments(std::istream& in) {
        while (true) {
            while (std::isspace(in.peek())) in.get();
            if (in.peek() == '#') {
                std::string tmp;
                std::getline(in, tmp);
            } else break;
        }
    }

public:
    Image() : w(0), h(0), maxValue(255) {}

    bool loadFromFile(const std::string& path) {
        std::ifstream in(path);
        if (!in.is_open()) {
            std::cerr << "Couldn't open: " << path << std::endl;
            return false;
        }

        in >> format;
        if (format != "P2") {
            std::cerr << "Format error: " << format << " (expected P2)" << std::endl;
            return false;
        }

        skipComments(in);
        in >> w >> h;
        skipComments(in);
        in >> maxValue;

        if (w <= 0 || h <= 0) {
            std::cerr << "Incorrect image dimensions" << std::endl;
            return false;
        }

        data.assign(h, std::vector<int>(w, 0));
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                if (!(in >> data[y][x])) {
                    std::cerr << "Pixel reading error (" << x << "," << y << ")" << std::endl;
                    return false;
                }
                data[y][x] = std::clamp(data[y][x], 0, maxValue);
            }
        }

        std::cout << "Uploaded: " << path << " (" << w << "x" << h << ")\n";
        return true;
    }

    bool saveToFile(const std::string& path) const {
        std::ofstream out(path);
        if (!out.is_open()) {
            std::cerr << "Couldn't save: " << path << std::endl;
            return false;
        }

        out << "P2\n" << w << " " << h << "\n" << maxValue << "\n";
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                out << data[y][x] << " ";
            }
            out << "\n";
        }

        std::cout << "Saved: " << path << std::endl;
        return true;
    }

    void addSaltPepper(double noiseRatio) {
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<> rnd(0.0, 1.0);

        int noisePixels = 0;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                if (rnd(gen) < noiseRatio) {
                    data[y][x] = (rnd(gen) < 0.5) ? 0 : maxValue;
                    noisePixels++;
                }
            }
        }
        std::cout << "added noise of " << noisePixels
                  << " pixels (" << noiseRatio * 100 << "%)\n";
    }

    void medianFilter(int k = 3) {
        if (k % 2 == 0) k++;
        int offset = k / 2;
        std::vector<std::vector<int>> out = data;

        for (int y = offset; y < h - offset; ++y) {
            for (int x = offset; x < w - offset; ++x) {
                std::vector<int> window;
                for (int dy = -offset; dy <= offset; ++dy) {
                    for (int dx = -offset; dx <= offset; ++dx) {
                        window.push_back(data[y + dy][x + dx]);
                    }
                }
                std::sort(window.begin(), window.end());
                out[y][x] = window[window.size() / 2];
            }
        }

        data = out;
        std::cout << "The median filter is applied " << k << "x" << k << std::endl;
    }

    int getW() const { return w; }
    int getH() const { return h; }
    int get(int x, int y) const { return data[y][x]; }
    bool valid() const { return w > 0 && h > 0; }
};

double mse(const Image& a, const Image& b) {
    if (!a.valid() || !b.valid() || a.getW() != b.getW() || a.getH() != b.getH()) return -1;

    double err = 0.0;
    int n = a.getW() * a.getH();
    for (int y = 0; y < a.getH(); ++y)
        for (int x = 0; x < a.getW(); ++x) {
            double d = a.get(x, y) - b.get(x, y);
            err += d * d;
        }
    return err / n;
}

double psnr(const Image& a, const Image& b) {
    double err = mse(a, b);
    if (err <= 0) return 0;
    return 10.0 * log10(255.0 * 255.0 / err);
}

void processFolder(const std::string& inDir, const std::string& outDir, const std::string& csvPath) {
    fs::create_directories(outDir);
    std::ofstream csv(csvPath);
    csv << "Image,Noise,Filter,MSE,PSNR\n";

    for (const auto& entry : fs::directory_iterator(inDir)) {
        if (entry.path().extension() != ".pgm") continue;

        Image base;
        if (!base.loadFromFile(entry.path().string())) continue;

        std::string name = entry.path().stem().string();
        std::vector<double> noiseLevels = {0.02, 0.05, 0.1};
        std::vector<int> filterSizes = {3, 5, 7};

        for (double nLvl : noiseLevels) {
            Image noisy = base;
            noisy.addSaltPepper(nLvl);

            for (int fSize : filterSizes) {
                Image filtered = noisy;
                filtered.medianFilter(fSize);

                double m = mse(base, filtered);
                double p = psnr(base, filtered);

                std::string outName = outDir + "/" + name +
                                      "_n" + std::to_string(int(nLvl * 100)) +
                                      "_f" + std::to_string(fSize) + ".pgm";
                filtered.saveToFile(outName);

                csv << name << "," << nLvl << "," << fSize << "," << m << "," << p << "\n";
                std::cout << "MSE=" << m << "  PSNR=" << p << " dB\n";
            }
        }
    }

    csv.close();
    std::cout << "That's all :)"<< std::endl;
}

int main() {
    std::string inputDir = "images";
    std::string outputDir = "output";
    std::string csvFile = "results.csv";
    processFolder(inputDir, outputDir, csvFile);
    return 0;
}
