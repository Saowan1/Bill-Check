#include "ImageProcessor.h"
#include <algorithm>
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
        cv::Mat gray;
        cv::cvtColor(cropped, gray, cv::COLOR_BGR2GRAY);

        cv::Mat denoised;
        if (gray.cols >= 3 && gray.rows >= 3) {
            cv::GaussianBlur(gray, denoised, cv::Size(3, 3), 0.0);
        } else {
            denoised = gray;
        }

        cv::Mat enhanced;
        if (denoised.cols >= 16 && denoised.rows >= 16) {
            const int tileX = std::clamp(denoised.cols / 64, 2, 8);
            const int tileY = std::clamp(denoised.rows / 64, 2, 8);
            cv::Ptr<cv::CLAHE> clahe = cv::createCLAHE(2.0, cv::Size(tileX, tileY));
            clahe->apply(denoised, enhanced);
        } else {
            enhanced = denoised;
        }

        cv::Mat result;
        if (mode == ProcessMode::AdaptiveThreshold) {
            const int minSide = std::min(enhanced.cols, enhanced.rows);
            if (minSide >= 3) {
                int blockSize = std::clamp(minSide / 16, 15, 31);
                if (blockSize > minSide) {
                    blockSize = minSide;
                }
                if (blockSize % 2 == 0) {
                    blockSize = (blockSize > 3) ? (blockSize - 1) : 3;
                }
                if (blockSize < 3) {
                    blockSize = 3;
                }
                cv::adaptiveThreshold(
                    enhanced, result, 255,
                    cv::ADAPTIVE_THRESH_GAUSSIAN_C,
                    cv::THRESH_BINARY,
                    blockSize, 10.0);
            } else {
                cv::threshold(enhanced, result, 0, 255, cv::THRESH_BINARY | cv::THRESH_OTSU);
            }
        } else {
            if (enhanced.cols >= 3 && enhanced.rows >= 3) {
                cv::Mat smooth;
                cv::GaussianBlur(enhanced, smooth, cv::Size(0, 0), 1.2);
                cv::addWeighted(enhanced, 1.5, smooth, -0.5, 0.0, result);
            } else {
                result = enhanced;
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
