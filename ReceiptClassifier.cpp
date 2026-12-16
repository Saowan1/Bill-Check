#include "ReceiptClassifier.h"
namespace ReceiptOCR {
 ReceiptCategory ReceiptClassifier::Classify(System::String^ storeName, System::String^ rawText) {
    // Member 3: implement keyword scoring. No evidence or tied scores => Other.
    return ReceiptCategory::Other;
 }
}
