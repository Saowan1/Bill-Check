#pragma once
#include "ReceiptData.h"

namespace ReceiptOCR {
 public ref class ReceiptRepository abstract sealed {
 private:
    static System::String^ root;
    static void Write(ReceiptData^ data, System::String^ imagePath, bool editing);
 internal:
    static void TestStorage(ReceiptData^ sample, System::String^ png);
 public:
    static void Initialize();
    static void Save(ReceiptData^ data, System::String^ imagePath);
    static void Update(ReceiptData^ data);
    static void Delete(int id);
    static System::String^ ResolveImagePath(System::String^ relativePath);
    static System::Collections::Generic::List<ReceiptData^>^ GetAll();
    static System::Collections::Generic::List<ReceiptData^>^ Search(
        System::String^ keyword, System::Nullable<ReceiptCategory> category,
        System::Nullable<System::DateTime> fromDay, System::Nullable<System::DateTime> throughDay);
    static ReceiptSummary^ GetSummary();
    static ReceiptSummary^ GetSummaryForMonth(System::DateTime month);
 };
}
