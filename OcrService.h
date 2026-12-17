#pragma once

namespace ReceiptOCR {
    public enum class SlipClassification { NotSlip, NeedsReview, LikelySlip };

    public ref class OcrResult sealed {
    internal:
        bool NameConflict;
        bool DateConflict;
        bool TotalConflict;
    public:
        property SlipClassification SlipStatus { SlipClassification get(); }
        System::String^ RawText;
        System::String^ StoreName;
        System::Nullable<System::DateTime> PurchaseDate;
        System::Nullable<System::Decimal> Total;
    };

    public ref class OcrService abstract sealed {
    public:
        static OcrResult^ ReadPng(System::String^ imagePath);
        static OcrResult^ Parse(System::String^ rawText);
    };
}
