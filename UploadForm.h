#pragma once
#include "BaseForm.h"
namespace ReceiptOCR {
 public ref class UploadForm : BaseForm {
    PictureBox^ preview;
 public:
    property String^ ProcessedImagePath;
    UploadForm(){
        Heading("เพิ่มใบเสร็จ","เลือกภาพเพื่อดูตัวอย่าง • ขั้นตอนเลือกกรอบและปรับภาพอยู่ระหว่างพัฒนา");
        auto p=Card(38,145,776,410);
        preview=gcnew PictureBox(); preview->Dock=DockStyle::Fill;
        preview->SizeMode=PictureBoxSizeMode::Zoom; p->Controls->Add(preview);
        Primary(this,"เลือกรูปภาพ",38,580,180)->Click+=gcnew EventHandler(this,&UploadForm::Pick);
        Primary(this,"ไปหน้าวิเคราะห์",614,580,200)->Click+=gcnew EventHandler(this,&UploadForm::Next);
    }
    void LoadPreview(String^ path){
        auto src=Image::FromFile(path);
        try {
            auto copy=gcnew Bitmap(src);
            auto old=preview->Image; preview->Image=copy; delete old;
        } finally { delete src; }
    }
    ~UploadForm(){ delete preview->Image; }
 private:
    void Pick(Object^, EventArgs^){
        OpenFileDialog d; d.Filter="Receipt image|*.jpg;*.jpeg;*.png";
        if(d.ShowDialog(this)!=Windows::Forms::DialogResult::OK) return;
        try { LoadPreview(d.FileName); }
        catch(Exception^){ MessageBox::Show("เปิดรูปภาพไม่ได้"); }
    }
    void Next(Object^,EventArgs^){
        if(!preview->Image){ MessageBox::Show("กรุณาเลือกรูปภาพก่อน"); return; }
        auto path=IO::Path::Combine(IO::Path::GetTempPath(),Guid::NewGuid().ToString()+".png");
        try { preview->Image->Save(path,Imaging::ImageFormat::Png); }
        catch(Exception^ e){ MessageBox::Show(e->Message); return; }
        ProcessedImagePath=path; Go(Page::Analyze);
    }
 };
}
