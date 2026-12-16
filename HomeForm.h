#pragma once
#include "BaseForm.h"
namespace ReceiptOCR {
 public ref class HomeForm : BaseForm {
 public:
    HomeForm() {
        Heading("ภาพรวมค่าใช้จ่าย","สรุปข้อมูลจากใบเสร็จที่บันทึกไว้");
        array<String^>^ titles={"จำนวนใบเสร็จ","ยอดเดือนนี้ (บาท)","ยอดสะสม (บาท)"};
        for(int i=0;i<3;i++){
            auto p=Card(38+i*264,158,248,135);
            Caption(p,titles[i],18,16,215,35,11,false);
            Caption(p,"—",18,52,210,60,23,true)->ForeColor=Accent();
        }
        auto area=Card(38,317,776,232);
        Caption(area,"เริ่มอ่านใบเสร็จ",24,20,660,48,16,true);
        Caption(area,"เลือกรูป JPG หรือ PNG แล้วลากกรอบรอบข้อความที่ต้องการอ่าน",24,73,730,44,11,false);
        Primary(area,"+  เพิ่มใบเสร็จ",24,145,190)->Click+=gcnew EventHandler(this,&HomeForm::AddReceipt);
        Caption(this,"เวอร์ชันตั้งต้น • ยังไม่เชื่อมฐานข้อมูล",38,566,730,40,10,false)->ForeColor=Color::SlateGray;
    }
 private:
    void AddReceipt(Object^,EventArgs^) { Go(Page::Upload); }
 };
}
