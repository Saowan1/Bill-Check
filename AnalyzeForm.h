#pragma once
#include "BaseForm.h"
#include "ReceiptData.h"
namespace ReceiptOCR {
 public ref class AnalyzeForm : BaseForm {
    PictureBox^ preview;
    ComboBox^ categories;
    bool submitted;
    bool sending;
 public:
    property ReceiptData^ Result;
    event EventHandler^ SaveRequested;
    property ReceiptCategory SelectedCategory {
        ReceiptCategory get() { return (ReceiptCategory)(categories->SelectedIndex + 1); }
        void set(ReceiptCategory value) {
            if(!Enum::IsDefined(ReceiptCategory::typeid, value))
                throw gcnew ArgumentOutOfRangeException("value");
            categories->SelectedIndex = (int)value - 1;
        }
    }
    // Call only after a user confirms the reviewed data. Handler failures allow retry.
    void RequestSave(ReceiptData^ data) {
        if(submitted || sending) throw gcnew InvalidOperationException("รายการนี้ส่งแล้ว");
        if(!preview->Image || !data || String::IsNullOrWhiteSpace(data->StoreName) ||
           data->PurchaseDate == DateTime::MinValue || data->Total < Decimal::Zero ||
           Decimal::Round(data->Total,2) != data->Total || !data->Items)
            throw gcnew ArgumentException("ตรวจสอบภาพ ชื่อร้าน วันที่ ยอดสุทธิ และรายการสินค้า");
        data->StoreName = data->StoreName->Trim();
        data->Category = SelectedCategory;
        Result = data;
        sending = true;
        try {
            SaveRequested(this, EventArgs::Empty);
            submitted = true;
        } finally { sending = false; }
    }
    AnalyzeForm(String^ imagePath){
        Heading("วิเคราะห์ใบเสร็จ","ตรวจสอบภาพก่อนอ่านข้อมูล");
        auto p=Card(38,145,375,405);
        preview=gcnew PictureBox(); preview->Dock=DockStyle::Fill;
        preview->SizeMode=PictureBoxSizeMode::Zoom; p->Controls->Add(preview);
        if(IO::File::Exists(imagePath)){
            auto src=Image::FromFile(imagePath);
            try { preview->Image=gcnew Bitmap(src); } finally { delete src; }
        } else Caption(preview,"ยังไม่ได้เลือกรูปภาพ",95,170,260,44,11,false);
        auto r=Card(433,145,381,405);
        Caption(r,"ผลการอ่าน",22,20,320,45,15,true);
        Caption(r,"ยังไม่ได้เชื่อมต่อ Tesseract OCR",22,72,340,50,11,false);
        Caption(r,"ชื่อร้าน     —\n\nวันที่         —\n\nยอดสุทธิ   —",22,135,330,185,12,false);
        Caption(r,"ประเภทใบเสร็จ • เลือกเอง",22,309,340,32,10,true);
        categories = gcnew ComboBox();
        categories->DropDownStyle = ComboBoxStyle::DropDownList;
        categories->SetBounds(22,348,330,32);
        for(int i=1; i<=10; ++i)
            categories->Items->Add(CategoryLabels::Thai((ReceiptCategory)i));
        r->Controls->Add(categories);
        SelectedCategory = ReceiptCategory::Other;
        categories->Enabled = preview->Image != nullptr;
        Primary(this,"กลับไปเลือกรูป",38,580,192)->Click+=gcnew EventHandler(this,&AnalyzeForm::Back);
    }
    ~AnalyzeForm(){ delete preview->Image; }
 private:
    void Back(Object^,EventArgs^){ Go(Page::Upload); }
 };
}
