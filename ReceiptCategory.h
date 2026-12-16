#pragma once
namespace ReceiptOCR {
 public enum class ReceiptCategory {
    FoodDrink = 1,
    Grocery = 2,
    Transportation = 3,
    Fuel = 4,
    Healthcare = 5,
    Shopping = 6,
    Utilities = 7,
    Education = 8,
    Entertainment = 9,
    Other = 10
 };
 public ref class CategoryLabels abstract sealed {
 public:
    static System::String^ Thai(ReceiptCategory category) {
        switch(category) {
            case ReceiptCategory::FoodDrink: return "อาหารและเครื่องดื่ม";
            case ReceiptCategory::Grocery: return "ของใช้และซูเปอร์มาร์เก็ต";
            case ReceiptCategory::Transportation: return "การเดินทาง";
            case ReceiptCategory::Fuel: return "น้ำมันเชื้อเพลิง";
            case ReceiptCategory::Healthcare: return "สุขภาพและการแพทย์";
            case ReceiptCategory::Shopping: return "ช้อปปิ้ง";
            case ReceiptCategory::Utilities: return "ค่าสาธารณูปโภค";
            case ReceiptCategory::Education: return "การศึกษา";
            case ReceiptCategory::Entertainment: return "ความบันเทิง";
            case ReceiptCategory::Other: return "อื่น ๆ";
            default: throw gcnew System::ArgumentOutOfRangeException("category");
        }
    }
 };
}
