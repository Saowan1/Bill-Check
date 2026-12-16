#include "ImageProcessor.h"
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
namespace ReceiptOCR {
 void checkOpenCV() {
    cv::Mat input(8,8,CV_8UC3,cv::Scalar::all(255)), gray;
    cv::cvtColor(input,gray,cv::COLOR_BGR2GRAY);
    CV_Assert(cv::countNonZero(gray)==64);
 }
}
