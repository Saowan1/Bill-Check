#pragma once
#include "ReceiptRepository.h"
#include "ReceiptClassifier.h"
#include "HomeForm.h"
#include "UploadForm.h"
#include "AnalyzeForm.h"
#include "HistoryForm.h"
namespace ReceiptOCR {
 public ref class MainForm : Form {
    Panel^ host;
    array<Button^>^ menu;
    UploadForm^ upload;
    AnalyzeForm^ analysis;
    HomeForm^ home;
    HistoryForm^ history;
    String^ path;
    Action<ReceiptData^,String^>^ saveReceipt;
    int sampleCount;
    bool isTest;
 public:
    MainForm(){
        saveReceipt = gcnew Action<ReceiptData^,String^>(&ReceiptRepository::Save);
        auto args = Environment::GetCommandLineArgs();
        isTest = args->Length >= 2 && args[1]=="--test";
        if(!isTest) {
            try { ReceiptRepository::Initialize(); }
            catch(Exception^ e) {
                MessageBox::Show("เปิดฐานข้อมูลไม่ได้ โปรดตรวจสอบสิทธิ์และพื้นที่จัดเก็บ\n" + e->Message);
            }
        }
        Text="Bill Check"; ClientSize=Drawing::Size(1100,720);
        MinimumSize=Drawing::Size(1116,759); StartPosition=FormStartPosition::CenterScreen;
        Font=gcnew Drawing::Font("Leelawadee UI",10);
        host=gcnew Panel(); host->Dock=DockStyle::Fill; Controls->Add(host);
        auto nav=gcnew Panel(); nav->Dock=DockStyle::Left; nav->Width=230;
        nav->BackColor=Color::FromArgb(20,39,56); nav->ForeColor=Color::White; Controls->Add(nav);
        BaseForm::Caption(nav,"Bill Check",24,31,200,49,21,true);
        BaseForm::Caption(nav,"RECEIPT OCR",27,79,185,28,9,true)->ForeColor=Color::Turquoise;
        menu=gcnew array<Button^>(4);
        array<String^>^ labels={"หน้าหลัก","เพิ่มใบเสร็จ","วิเคราะห์","ประวัติ"};
        for(int i=0;i<4;i++){
            auto b=BaseForm::Primary(nav,"    "+labels[i],14,150+i*59,202);
            menu[i]=b; b->Tag=i; b->TextAlign=ContentAlignment::MiddleLeft;
            b->Click+=gcnew EventHandler(this,&MainForm::SelectPage);
        }
        home=gcnew HomeForm(); upload=gcnew UploadForm(); history=gcnew HistoryForm();
        Attach(home); Attach(upload); Attach(history); Switch(Page::Home);
    }
    void Switch(Page target){
        if(target==Page::Home && !isTest) home->RefreshDashboard();
        BaseForm^ active=home;
        if(target==Page::Upload) active=upload;
        if(target==Page::History) {
            if(!isTest) history->RefreshHistory();
            active=history;
        }
        if(target==Page::Analyze){
            if(!analysis || path!=upload->ProcessedImagePath){
                auto next=gcnew AnalyzeForm(upload->ProcessedImagePath);
                next->SaveRequested += gcnew EventHandler(this,&MainForm::OnSaveRequested);
                delete analysis; Cleanup();
                path=upload->ProcessedImagePath; analysis=next; Attach(analysis);
            }
            active=analysis;
        }
        for(int i=0;i<4;i++) menu[i]->BackColor=i==(int)target?BaseForm::Accent():Color::FromArgb(20,39,56);
        for each(Control^ page in host->Controls)
            if(page!=active && page->Visible) page->Hide();
        active->Show(); active->BringToFront();
    }
    void Smoke(){
        for(int i=0;i<4;i++) {
            menu[i]->PerformClick();
            if(!host->Controls[0]->Visible || menu[i]->BackColor != BaseForm::Accent())
                throw gcnew Exception("sidebar");
        }
        if(host->Controls->Count!=4) throw gcnew Exception("navigation");
        auto sample=IO::Path::Combine(IO::Path::GetTempPath(),Guid::NewGuid().ToString()+".png");
        try {
            Bitmap bmp(75,90); bmp.Save(sample,Imaging::ImageFormat::Png);
            menu[(int)Page::Upload]->PerformClick();
            upload->LoadPreview(sample);
            for each(Control^ control in upload->Controls) {
                auto button = dynamic_cast<Button^>(control);
                if(button && button->Text == "ไปหน้าวิเคราะห์") button->PerformClick();
            }
            if(!path || path==sample || path!=upload->ProcessedImagePath ||
               !IO::File::Exists(path) || host->Controls[0]!=analysis || host->Controls->Count!=4) throw gcnew Exception("handoff");
            auto original = saveReceipt;
            try {
                saveReceipt = gcnew Action<ReceiptData^,String^>(this,&MainForm::CheckSample);
                auto data = gcnew ReceiptData();
                data->StoreName = " ร้านทดสอบ ";
                data->PurchaseDate = DateTime(2026,12,18);
                data->Total = Decimal(125050) / Decimal(100);
                data->RawText = "OCR";
                auto item = gcnew ReceiptItem();
                item->ProductName = "สินค้า";
                item->Quantity = Decimal::One;
                item->Amount = item->UnitPrice = data->Total;
                data->Items->Add(item);
                analysis->SelectedCategory = ReceiptClassifier::Classify("", "");
                if(analysis->SelectedCategory != ReceiptCategory::Other) throw gcnew Exception("fallback");
                analysis->SelectedCategory = ReceiptCategory::Grocery;
                analysis->RequestSave(data);
                try { analysis->RequestSave(data); } catch(InvalidOperationException^) {}
                if(sampleCount != 1) throw gcnew Exception("save count");
            } finally { saveReceipt = original; }
        } finally { IO::File::Delete(sample); }
    }
    ~MainForm(){ Cleanup(); }
 private:
    void OnSaveRequested(Object^ sender,EventArgs^) {
        if(sender != analysis || !analysis->Result || !IO::File::Exists(path))
            throw gcnew InvalidOperationException("ไม่พบข้อมูลหรือภาพที่ต้องการบันทึก");
        saveReceipt(analysis->Result,path);
    }
    void CheckSample(ReceiptData^ data,String^ imagePath) {
        sampleCount++;
        if(imagePath!=path || !IO::File::Exists(imagePath) || data->StoreName!="ร้านทดสอบ" ||
           data->Total!=Decimal(125050)/Decimal(100) || data->Category!=ReceiptCategory::Grocery ||
           data->Items->Count!=1 || data->Items[0]->Amount!=data->Total ||
           data->PurchaseDate!=DateTime(2026,12,18) || data->RawText!="OCR")
            throw gcnew Exception("receipt contract");
        ReceiptRepository::TestStorage(data,imagePath);
    }
    void Attach(BaseForm^ f){
        f->Navigate+=gcnew Action<Page>(this,&MainForm::Switch);
        host->Controls->Add(f);
    }
    void SelectPage(Object^ sender,EventArgs^){ Switch((Page)safe_cast<int>(safe_cast<Button^>(sender)->Tag)); }
    void Cleanup(){
        if(path && IO::Path::GetDirectoryName(path)==IO::Path::GetTempPath()->TrimEnd('\\')){
            Guid id;
            if(Guid::TryParse(IO::Path::GetFileNameWithoutExtension(path),id) && IO::Path::GetExtension(path)==".png"){
                try { IO::File::Delete(path); } catch(Exception^) {}
            }
        }
    }
 };
}
