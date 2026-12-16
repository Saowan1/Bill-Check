#include "ReceiptClassifier.h"

using namespace System;
using namespace System::Text;
using namespace System::Text::RegularExpressions;

namespace ReceiptOCR {
    namespace {
        int Score(String^ text, array<String^>^ keywords) {
            int score = 0;
            for each (String^ keyword in keywords) {
                // Thai words can adjoin other Thai text. English terms need token boundaries.
                String^ escaped = Regex::Escape(keyword);
                String^ pattern = keyword[0] <= 127 ? "(?<![a-z0-9])" + escaped + "(?![a-z0-9])" : escaped;
                if (Regex::IsMatch(text, pattern, RegexOptions::IgnoreCase | RegexOptions::CultureInvariant))
                    ++score;
            }
            return score;
        }
    }

    ReceiptCategory ReceiptClassifier::Classify(String^ storeName, String^ rawText) {
        String^ text = String::Concat(storeName, "\n", rawText)->Normalize(NormalizationForm::FormC);
        array<ReceiptCategory>^ categories = {
            ReceiptCategory::FoodDrink, ReceiptCategory::Grocery, ReceiptCategory::Transportation,
            ReceiptCategory::Fuel, ReceiptCategory::Healthcare, ReceiptCategory::Shopping,
            ReceiptCategory::Utilities, ReceiptCategory::Education, ReceiptCategory::Entertainment
        };
        array<array<String^>^>^ keywords = {
            gcnew array<String^>{"ร้านอาหาร", "กาแฟ", "เบเกอรี่", "restaurant", "cafe", "coffee", "bakery"},
            gcnew array<String^>{"ซูเปอร์มาร์เก็ต", "ร้านสะดวกซื้อ", "โลตัส", "บิ๊กซี", "supermarket", "grocery", "7-eleven"},
            gcnew array<String^>{"ค่าโดยสาร", "รถไฟฟ้า", "ค่าทางด่วน", "แท็กซี่", "fare", "taxi", "bts", "mrt"},
            gcnew array<String^>{"น้ำมันเชื้อเพลิง", "แก๊สโซฮอล์", "ดีเซล", "เบนซิน", "gasohol", "diesel", "gasoline", "fuel"},
            gcnew array<String^>{"โรงพยาบาล", "คลินิก", "ร้านขายยา", "hospital", "clinic", "pharmacy"},
            gcnew array<String^>{"เสื้อผ้า", "รองเท้า", "เครื่องสำอาง", "clothing", "shoes", "cosmetics"},
            gcnew array<String^>{"ค่าไฟฟ้า", "ค่าน้ำประปา", "ค่าอินเทอร์เน็ต", "electricity", "water bill", "internet bill"},
            gcnew array<String^>{"ค่าเล่าเรียน", "ค่าเทอม", "โรงเรียน", "มหาวิทยาลัย", "tuition", "school", "university"},
            gcnew array<String^>{"โรงภาพยนตร์", "คอนเสิร์ต", "สวนสนุก", "cinema", "concert", "amusement park", "major cineplex"}
        };

        int highest = 0;
        ReceiptCategory best = ReceiptCategory::Other;
        for (int index = 0; index < categories->Length; ++index) {
            int score = Score(text, keywords[index]);
            if (score > highest) {
                highest = score;
                best = categories[index];
            } else if (score == highest) {
                best = ReceiptCategory::Other;
            }
        }
        return best;
    }
}
