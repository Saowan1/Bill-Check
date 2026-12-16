#include "ImageProcessor.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

namespace ReceiptOCR {

void checkOpenCV() {
    cv::Mat input(8, 8, CV_8UC3, cv::Scalar::all(255)), gray;
    cv::cvtColor(input, gray, cv::COLOR_BGR2GRAY);
    CV_Assert(cv::countNonZero(gray) == 64);
}

static cv::Mat decodeColorMat(const std::uint8_t* rawBytes, std::size_t rawSize) {
    if (!rawBytes || rawSize == 0 ||
        rawSize > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return cv::Mat();
    }
    cv::Mat buffer(1, static_cast<int>(rawSize), CV_8UC1,
                   const_cast<std::uint8_t*>(rawBytes));
    return cv::imdecode(buffer, cv::IMREAD_COLOR);
}

// Edge-preserving denoise + background illumination normalization + soft watermark suppression.
// Preserves sharp Thai vowels, tone marks, and decimal points while flattening slip watermarks.
static cv::Mat buildCleanReceiptGray(const cv::Mat& croppedBgr) {
    cv::Mat gray;
    cv::cvtColor(croppedBgr, gray, cv::COLOR_BGR2GRAY);
    const int minSide = std::min(gray.cols, gray.rows);

    cv::Mat smooth;
    if (minSide >= 5) {
        cv::bilateralFilter(gray, smooth, 5, 28.0, 28.0);
    } else {
        smooth = gray;
    }

    cv::Mat normalized;
    if (minSide >= 15) {
        int bgSize = std::clamp(minSide / 8, 15, 31);
        if (bgSize > minSide) {
            bgSize = minSide;
        }
        if (bgSize % 2 == 0) {
            bgSize = (bgSize > 3) ? (bgSize - 1) : 3;
        }
        cv::Mat kernel = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(bgSize, bgSize));
        cv::Mat background;
        cv::morphologyEx(smooth, background, cv::MORPH_CLOSE, kernel);
        cv::max(background, 1, background);
        cv::divide(smooth, background, normalized, 255.0);
    } else {
        normalized = smooth;
    }

    cv::Mat lut(1, 256, CV_8UC1);
    uchar* p = lut.ptr<uchar>();
    for (int v = 0; v < 256; ++v) {
        if (v >= 224) {
            p[v] = 255;
        } else if (v >= 192) {
            double t = static_cast<double>(v - 192) / 32.0;
            int mapped = static_cast<int>(std::lround(180.0 + t * 75.0));
            p[v] = static_cast<uchar>(std::clamp(mapped, 0, 255));
        } else {
            int mapped = static_cast<int>(std::lround(v * 0.94));
            p[v] = static_cast<uchar>(std::clamp(mapped, 0, 255));
        }
    }

    cv::Mat cleanGray;
    cv::LUT(normalized, lut, cleanGray);
    return cleanGray;
}

// Removes isolated background noise speckles while preserving small punctuation (.)
// and Thai vowels/tone marks located near text strokes.
static cv::Mat removeIsolatedSpeckles(const cv::Mat& binaryWhiteBg) {
    cv::Mat fg = 255 - binaryWhiteBg;
    cv::Mat labels, stats, centroids;
    const int numLabels = cv::connectedComponentsWithStats(fg, labels, stats, centroids, 8, CV_32S);
    if (numLabels <= 1) {
        return binaryWhiteBg;
    }

    const int imgArea = binaryWhiteBg.cols * binaryWhiteBg.rows;
    const int maxAnchorArea = std::max(64, (imgArea * 4) / 10);

    struct Box { int x1, y1, x2, y2; };
    std::vector<Box> anchors;
    anchors.reserve(static_cast<std::size_t>(numLabels));

    for (int i = 1; i < numLabels; ++i) {
        const int area = stats.at<int>(i, cv::CC_STAT_AREA);
        const int w = stats.at<int>(i, cv::CC_STAT_WIDTH);
        const int h = stats.at<int>(i, cv::CC_STAT_HEIGHT);
        if ((area >= 12 || (h >= 7 && area >= 8)) && area <= maxAnchorArea) {
            const int x = stats.at<int>(i, cv::CC_STAT_LEFT);
            const int y = stats.at<int>(i, cv::CC_STAT_TOP);
            anchors.push_back(Box{ x, y, x + w, y + h });
        }
    }

    std::vector<std::uint8_t> keep(static_cast<std::size_t>(numLabels), 1);
    keep[0] = 0;

    constexpr int padX = 16;
    constexpr int padY = 18;
    for (int i = 1; i < numLabels; ++i) {
        const int area = stats.at<int>(i, cv::CC_STAT_AREA);
        if (area <= 1) {
            keep[static_cast<std::size_t>(i)] = 0;
            continue;
        }
        if (area <= 6) {
            const int x1 = stats.at<int>(i, cv::CC_STAT_LEFT);
            const int y1 = stats.at<int>(i, cv::CC_STAT_TOP);
            const int x2 = x1 + stats.at<int>(i, cv::CC_STAT_WIDTH);
            const int y2 = y1 + stats.at<int>(i, cv::CC_STAT_HEIGHT);
            bool nearText = false;
            for (const Box& a : anchors) {
                if (x2 >= a.x1 - padX && x1 <= a.x2 + padX &&
                    y2 >= a.y1 - padY && y1 <= a.y2 + padY) {
                    nearText = true;
                    break;
                }
            }
            if (!nearText) {
                keep[static_cast<std::size_t>(i)] = 0;
            }
        }
    }

    cv::Mat cleaned(binaryWhiteBg.size(), CV_8UC1, cv::Scalar(255));
    for (int r = 0; r < labels.rows; ++r) {
        const int* lblRow = labels.ptr<int>(r);
        uchar* outRow = cleaned.ptr<uchar>(r);
        for (int c = 0; c < labels.cols; ++c) {
            if (keep[static_cast<std::size_t>(lblRow[c])]) {
                outRow[c] = 0;
            }
        }
    }
    return cleaned;
}

bool decodeReceiptImage(
    const std::uint8_t* rawBytes,
    std::size_t rawSize,
    DecodedImage& outImage) {
    outImage = DecodedImage{};
    try {
        cv::Mat img = decodeColorMat(rawBytes, rawSize);
        if (img.empty()) {
            return false;
        }
        if (!cv::imencode(".bmp", img, outImage.bmpBytes)) {
            return false;
        }
        outImage.width = img.cols;
        outImage.height = img.rows;
        return true;
    } catch (...) {
        outImage = DecodedImage{};
        return false;
    }
}

bool clampAndValidateRoi(
    int x1, int y1, int x2, int y2,
    int imgWidth, int imgHeight,
    int minSize,
    ImageRect& outRect) {
    outRect = ImageRect{};
    if (imgWidth <= 0 || imgHeight <= 0) {
        return false;
    }
    const int minDim = std::max(1, minSize);
    const int left = std::clamp(std::min(x1, x2), 0, imgWidth);
    const int right = std::clamp(std::max(x1, x2), 0, imgWidth);
    const int top = std::clamp(std::min(y1, y2), 0, imgHeight);
    const int bottom = std::clamp(std::max(y1, y2), 0, imgHeight);
    const int w = right - left;
    const int h = bottom - top;
    if (w < minDim || h < minDim) {
        return false;
    }
    outRect.x = left;
    outRect.y = top;
    outRect.width = w;
    outRect.height = h;
    return true;
}

bool processReceiptImage(
    const std::uint8_t* rawBytes,
    std::size_t rawSize,
    const ImageRect& roi,
    ProcessMode mode,
    std::vector<std::uint8_t>& outPngBytes,
    int& outWidth,
    int& outHeight) {
    outPngBytes.clear();
    outWidth = 0;
    outHeight = 0;
    try {
        cv::Mat src = decodeColorMat(rawBytes, rawSize);
        if (src.empty()) {
            return false;
        }

        ImageRect safeRoi{ 0, 0, src.cols, src.rows };
        if (roi.width > 0 && roi.height > 0) {
            if (!clampAndValidateRoi(
                    roi.x, roi.y,
                    roi.x + roi.width, roi.y + roi.height,
                    src.cols, src.rows, 1, safeRoi)) {
                return false;
            }
        }

        cv::Mat cropped = src(cv::Rect(safeRoi.x, safeRoi.y, safeRoi.width, safeRoi.height));
        cv::Mat result;

        if (mode == ProcessMode::OriginalColor) {
            result = cropped;
        } else {
            cv::Mat cleanGray = buildCleanReceiptGray(cropped);
            if (mode == ProcessMode::EnhancedGray) {
                result = cleanGray;
            } else {
                const int minSide = std::min(cleanGray.cols, cleanGray.rows);
                if (minSide >= 3) {
                    int blockSize = std::clamp(minSide / 10, 21, 35);
                    if (blockSize > minSide) {
                        blockSize = minSide;
                    }
                    if (blockSize % 2 == 0) {
                        blockSize = (blockSize > 3) ? (blockSize - 1) : 3;
                    }
                    if (blockSize < 3) {
                        blockSize = 3;
                    }
                    cv::Mat binary;
                    cv::adaptiveThreshold(
                        cleanGray, binary, 255,
                        cv::ADAPTIVE_THRESH_GAUSSIAN_C,
                        cv::THRESH_BINARY,
                        blockSize, 16.0);
                    result = removeIsolatedSpeckles(binary);
                } else {
                    cv::threshold(cleanGray, result, 0, 255, cv::THRESH_BINARY | cv::THRESH_OTSU);
                }
            }
        }

        if (!cv::imencode(".png", result, outPngBytes)) {
            outPngBytes.clear();
            return false;
        }
        outWidth = result.cols;
        outHeight = result.rows;
        return true;
    } catch (...) {
        outPngBytes.clear();
        outWidth = 0;
        outHeight = 0;
        return false;
    }
}

}
