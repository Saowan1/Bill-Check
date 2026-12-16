#pragma once
#include "ReceiptData.h"
namespace ReceiptOCR {
 public ref class ReceiptRepository abstract sealed {
 public:
    static void Save(ReceiptData^ data, System::String^ imagePath) {
        throw gcnew System::NotImplementedException("ยังไม่ได้เชื่อมต่อ SQLite");
    }
    static System::Collections::Generic::List<ReceiptData^>^ GetAll() {
        throw gcnew System::NotImplementedException("ยังไม่ได้เชื่อมต่อ SQLite");
    }
    static ReceiptSummary^ GetSummary() {
        throw gcnew System::NotImplementedException("ยังไม่ได้เชื่อมต่อ SQLite");
    }
 };
}
