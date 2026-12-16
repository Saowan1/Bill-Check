#pragma once
#include "ReceiptCategory.h"
namespace ReceiptOCR {
 public ref class ReceiptClassifier abstract sealed {
 public:
    static ReceiptCategory Classify(System::String^ storeName, System::String^ rawText);
 };
}
