#pragma once
#include "BaseForm.h"
namespace ReceiptOCR {
 public ref class HistoryForm : BaseForm {
 public:
    HistoryForm(){
        Heading("ประวัติใบเสร็จ","รายการที่บันทึกและรายละเอียดค่าใช้จ่าย");
        auto p=Card(38,145,776,385);
        Caption(p,"วันที่",22,12,170,44,11,true);
        Caption(p,"ชื่อร้าน",230,12,270,44,11,true);
        Caption(p,"ยอดสุทธิ (บาท)",590,12,180,44,11,true);
        Caption(p,"ยังไม่เชื่อมฐานข้อมูล",276,170,320,55,12,false)->ForeColor=Color::SlateGray;
    }
 };
}
