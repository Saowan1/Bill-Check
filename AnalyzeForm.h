#pragma once
#include "BaseForm.h"
#include "OcrService.h"
#include "ReceiptClassifier.h"
#include "ReceiptData.h"

namespace ReceiptOCR {
 using namespace System::ComponentModel;
 using namespace System::Globalization;

 public ref class AnalyzeForm : BaseForm {
    PictureBox^ preview;
    Label^ status;
    Label^ slipStatus;
    TextBox^ rawText;
    TextBox^ store;
    TextBox^ date;
    TextBox^ total;
    ComboBox^ categories;
    Button^ confirm;
    String^ imagePath;
    String^ originalText = String::Empty;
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
    AnalyzeForm(String^ imagePath) {
        this->imagePath = imagePath;
        Heading("วิเคราะห์ใบเสร็จ", "ตรวจผลการอ่านและแก้ข้อมูลก่อนยืนยัน");

        auto imageCard = Card(38, 145, 375, 465);
        preview = gcnew PictureBox();
        preview->Dock = DockStyle::Fill;
        preview->SizeMode = PictureBoxSizeMode::Zoom;
        imageCard->Controls->Add(preview);
        String^ imageMessage = "ยังไม่ได้เลือกรูปภาพ";
        if (IO::File::Exists(imagePath)) {
            try {
                Image^ source = Image::FromFile(imagePath);
                try { preview->Image = gcnew Bitmap(source); }
                finally { delete source; }
            } catch (Exception^) {
                imageMessage = "เปิดภาพใบเสร็จไม่ได้";
            }
        }
        if (!preview->Image) Caption(preview, imageMessage, 75, 190, 250, 44, 11, false);

        auto details = Card(433, 145, 381, 465);
        slipStatus = Caption(details, "", 22, 400, 337, 24, 10, true);
        slipStatus->Visible = false;
        Caption(details, "ข้อความจาก OCR", 22, 14, 337, 24, 10, true);
        rawText = gcnew TextBox();
        rawText->ReadOnly = true;
        rawText->Multiline = true;
        rawText->ScrollBars = ScrollBars::Vertical;
        rawText->SetBounds(22, 41, 337, 124);
        details->Controls->Add(rawText);

        store = AddField(details, "ชื่อร้าน", 175);
        date = AddField(details, "วันที่ (ค.ศ. yyyy-MM-dd)", 231);
        total = AddField(details, "ยอดสุทธิ (บาท)", 287);
        Caption(details, "ประเภทใบเสร็จ", 22, 343, 337, 23, 10, true);
        categories = gcnew ComboBox();
        categories->DropDownStyle = ComboBoxStyle::DropDownList;
        categories->SetBounds(22, 367, 337, 32);
        for each (ReceiptCategory category in Enum::GetValues(ReceiptCategory::typeid))
            categories->Items->Add(CategoryLabels::Thai(category));
        details->Controls->Add(categories);
        SelectedCategory = ReceiptCategory::Other;

        status = Caption(details, preview->Image ? "กำลังเตรียมอ่านภาพ…" : imageMessage, 22, 404, 337, 52, 10, false);
        confirm = Primary(this, "ยืนยันข้อมูล", 622, 628, 192);
        confirm->Click += gcnew EventHandler(this, &AnalyzeForm::Confirm);
        Primary(this, "กลับไปเลือกรูป", 38, 628, 192)->Click += gcnew EventHandler(this, &AnalyzeForm::Back);
        EnableReview(false);
        if (preview->Image) Shown += gcnew EventHandler(this, &AnalyzeForm::StartOcr);
    }
    ~AnalyzeForm(){ delete preview->Image; }
 private:
    static TextBox^ AddField(Control^ panel, String^ label, int y) {
        Caption(panel, label, 22, y, 337, 23, 10, true);
        auto field = gcnew TextBox();
        field->SetBounds(22, y + 24, 337, 28);
        panel->Controls->Add(field);
        return field;
    }

    void EnableReview(bool enabled) {
        store->Enabled = enabled;
        date->Enabled = enabled;
        total->Enabled = enabled;
        categories->Enabled = enabled;
        confirm->Enabled = enabled;
    }

    void StartOcr(Object^, EventArgs^) {
        status->Text = "กำลังอ่านใบเสร็จ…";
        auto worker = gcnew BackgroundWorker();
        worker->DoWork += gcnew DoWorkEventHandler(&AnalyzeForm::ReadReceipt);
        worker->RunWorkerCompleted += gcnew RunWorkerCompletedEventHandler(this, &AnalyzeForm::ApplyOcr);
        worker->RunWorkerAsync(imagePath);
    }

    static void ReadReceipt(Object^, DoWorkEventArgs^ e) {
        e->Result = OcrService::ReadPng(safe_cast<String^>(e->Argument));
    }

    void ApplyOcr(Object^ sender, RunWorkerCompletedEventArgs^ e) {
        delete safe_cast<BackgroundWorker^>(sender);
        if (IsDisposed || submitted) return;
        if (e->Error) {
            status->Text = e->Error->Message + "\nกรอกข้อมูลเองได้";
        } else {
            auto read = safe_cast<OcrResult^>(e->Result);
            originalText = read->RawText;
            rawText->Text = originalText;
            store->Text = read->StoreName;
            if (read->PurchaseDate.HasValue)
                date->Text = read->PurchaseDate.Value.ToString("yyyy-MM-dd", CultureInfo::InvariantCulture);
            if (read->Total.HasValue)
                total->Text = read->Total.Value.ToString("0.00", CultureInfo::InvariantCulture);
            SelectedCategory = ReceiptClassifier::Classify(read->StoreName, originalText);
            switch (read->SlipStatus) {
            case SlipClassification::LikelySlip:
                slipStatus->Text = "น่าจะเป็นสลิป";
                slipStatus->ForeColor = Accent();
                break;
            case SlipClassification::NeedsReview:
                slipStatus->Text = "อาจเป็นสลิป ต้องตรวจ";
                slipStatus->ForeColor = Color::SaddleBrown;
                break;
            default:
                slipStatus->Text = "ไม่เข้าเกณฑ์สลิปโอนเงินหรือจ่ายบิล";
                slipStatus->ForeColor = Color::SlateGray;
                break;
            }
            if (!String::IsNullOrWhiteSpace(originalText)) {
                slipStatus->Visible = true;
                status->Top = 425;
                status->Height = 32;
            }
            status->Text = String::IsNullOrWhiteSpace(originalText)
                ? "อ่านข้อความจากภาพไม่ได้ กรุณากรอกข้อมูลเอง"
                : "ตรวจข้อมูลและกรอกช่องที่ยังว่าง";
        }
        EnableReview(true);
    }

    void Confirm(Object^, EventArgs^) {
        String^ storeName = store->Text->Trim();
        if (String::IsNullOrWhiteSpace(storeName)) {
            status->Text = "กรุณากรอกชื่อร้าน";
            store->Focus();
            return;
        }
        DateTime purchaseDate;
        if (!DateTime::TryParseExact(date->Text->Trim(), "yyyy-MM-dd", CultureInfo::InvariantCulture,
            DateTimeStyles::AssumeLocal, purchaseDate) || purchaseDate == DateTime::MinValue) {
            status->Text = "กรุณากรอกวันที่ ค.ศ. รูปแบบ yyyy-MM-dd";
            date->Focus();
            return;
        }
        Decimal amount;
        if (!Decimal::TryParse(total->Text->Trim(), NumberStyles::AllowDecimalPoint,
            CultureInfo::InvariantCulture, amount) || (Decimal::GetBits(amount)[3] >> 16) > 2) {
            status->Text = "กรุณากรอกยอดสุทธิ เช่น 1250.50 (ทศนิยมไม่เกิน 2 ตำแหน่ง)";
            total->Focus();
            return;
        }
        if (amount == Decimal::Zero && MessageBox::Show(this, "ยืนยันว่าใบเสร็จนี้ไม่มีค่าใช้จ่าย?",
            "ยืนยันยอด 0 บาท", MessageBoxButtons::YesNo, MessageBoxIcon::Question) != Windows::Forms::DialogResult::Yes) return;

        auto data = gcnew ReceiptData();
        data->StoreName = storeName;
        data->PurchaseDate = purchaseDate;
        data->Total = amount;
        data->RawText = originalText;
        try {
            RequestSave(data);
            status->Text = "บันทึกใบเสร็จสำเร็จ";
            EnableReview(false);
        } catch (Exception^ error) {
            status->Text = "บันทึกไม่สำเร็จ: " + error->Message;
        }
    }

    void Back(Object^, EventArgs^) { Go(Page::Upload); }
 };
}
