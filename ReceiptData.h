#pragma once
#include "ReceiptCategory.h"
namespace ReceiptOCR {
 public ref class ReceiptItem {
 public:
    System::String^ ProductName;
    System::Decimal Quantity, UnitPrice, Amount;
 };
 public ref class ReceiptData {
 public:
    int Id;
    System::String^ StoreName;
    System::DateTime PurchaseDate;
    System::Decimal Total;
    ReceiptCategory Category;
    System::String^ RawText;
    System::String^ ImagePath;
    System::Collections::Generic::List<ReceiptItem^>^ Items;
    ReceiptData() {
        Category = ReceiptCategory::Other;
        Items = gcnew System::Collections::Generic::List<ReceiptItem^>();
        RawText = System::String::Empty;
    }
 };
 public ref class ReceiptSummary {
 public:
    int Count;
    System::Decimal Total, MonthTotal;
    System::Collections::Generic::Dictionary<ReceiptCategory,System::Decimal>^ ByCategory;
    ReceiptSummary() {
        ByCategory = gcnew System::Collections::Generic::Dictionary<ReceiptCategory,System::Decimal>();
    }
 };
}
