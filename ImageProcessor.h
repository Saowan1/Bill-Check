#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ReceiptOCR {

void checkOpenCV();

struct ImageRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

enum class ProcessMode {
    AdaptiveThreshold = 0,
    EnhancedGray = 1,
    OriginalColor = 2
};

struct DecodedImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> bmpBytes;
};

bool decodeReceiptImage(
    const std::uint8_t* rawBytes,
    std::size_t rawSize,
    DecodedImage& outImage);

bool clampAndValidateRoi(
    int x1, int y1, int x2, int y2,
    int imgWidth, int imgHeight,
    int minSize,
    ImageRect& outRect);

bool processReceiptImage(
    const std::uint8_t* rawBytes,
    std::size_t rawSize,
    const ImageRect& roi,
    ProcessMode mode,
    std::vector<std::uint8_t>& outPngBytes,
    int& outWidth,
    int& outHeight);

}
