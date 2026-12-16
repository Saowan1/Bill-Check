#pragma once
#include "BaseForm.h"
#include "ReceiptRepository.h"

namespace ReceiptOCR {
 public ref class ReceiptDetailForm : Form {
    ReceiptData^ original;
    PictureBox^ preview;
    TextBox^ store;
    TextBox^ amount;
    DateTimePicker^ purchased;
    ComboBox^ category;
    Label^ warning;

    void SaveChanges(Object^,EventArgs^) {
        Decimal total;
        auto numeric=Globalization::NumberStyles::AllowDecimalPoint;
        if(String::IsNullOrWhiteSpace(store->Text)) {
            warning->Text="กรุณากรอกชื่อร้าน"; store->Focus(); return;
        }
        if(!Decimal::TryParse(amount->Text->Trim(),numeric,Globalization::CultureInfo::InvariantCulture,total) ||
           total<Decimal::Zero || Decimal::Round(total,2)!=total) {
            warning->Text="กรอกยอดบาท เช่น 1250.50 ไม่ต้องใส่เครื่องหมายคั่นหลักพัน";
            amount->Focus(); return;
        }
        // Only the four editable fields change. Cancel never mutates a row.
        auto updated=gcnew ReceiptData();
        updated->Id=original->Id;
        updated->StoreName=store->Text->Trim();
        updated->Total=total;
        updated->Category=(ReceiptCategory)(category->SelectedIndex+1);
        updated->PurchaseDate=purchased->Value.Date.Add(original->PurchaseDate.TimeOfDay);
        updated->RawText=original->RawText;
        updated->Items=original->Items;
        updated->ImagePath=original->ImagePath;
        try {
            ReceiptRepository::Update(updated);
            DialogResult=Windows::Forms::DialogResult::OK;
        } catch(Exception^ e) {
            MessageBox::Show(this,e->Message,"บันทึกไม่สำเร็จ",MessageBoxButtons::OK,MessageBoxIcon::Error);
        }
    }

    void LoadPicture(Panel^ container) {
        preview=gcnew PictureBox();
        preview->Dock=DockStyle::Fill;
        preview->SizeMode=PictureBoxSizeMode::Zoom;
        container->Controls->Add(preview);
        try {
            auto image=Image::FromFile(ReceiptRepository::ResolveImagePath(original->ImagePath));
            try { preview->Image=gcnew Bitmap(image); }
            finally { delete image; }
        } catch(Exception^) {
            auto msg=BaseForm::Caption(preview,"ไม่พบภาพหรือเปิดภาพไม่ได้",0,0,340,48,11,false);
            msg->Dock=DockStyle::Fill;
            msg->TextAlign=ContentAlignment::MiddleCenter;
            msg->ForeColor=Color::SlateGray;
        }
    }

    void AddTabs() {
        auto tabs=gcnew TabControl();
        tabs->SetBounds(402,264,428,217);
        Controls->Add(tabs);
        auto products=gcnew TabPage("รายการสินค้า ("+original->Items->Count.ToString()+")");
        auto ocr=gcnew TabPage("ข้อความ OCR");
        tabs->TabPages->Add(products);
        tabs->TabPages->Add(ocr);
        auto raw=gcnew TextBox();
        raw->Multiline=true;
        raw->ReadOnly=true;
        raw->ScrollBars=ScrollBars::Vertical;
        raw->Dock=DockStyle::Fill;
        raw->BackColor=Color::White;
        raw->Text=String::IsNullOrEmpty(original->RawText) ? "ไม่มีข้อความ OCR" :
            original->RawText->Replace("\r\n","\n")->Replace("\n",Environment::NewLine);
        ocr->Controls->Add(raw);
        if(!original->Items->Count) {
            auto empty=BaseForm::Caption(products,"ไม่มีรายการสินค้า",0,0,350,42,10,false);
            empty->Dock=DockStyle::Fill;
            empty->ForeColor=Color::SlateGray;
            empty->TextAlign=ContentAlignment::MiddleCenter;
            return;
        }
        auto items=gcnew ListView();
        items->Dock=DockStyle::Fill;
        items->View=Windows::Forms::View::Details;
        items->FullRowSelect=true;
        items->BorderStyle=BorderStyle::None;
        items->Columns->Add("สินค้า",134);
        items->Columns->Add("จำนวน",67,HorizontalAlignment::Right);
        items->Columns->Add("ต่อหน่วย",92,HorizontalAlignment::Right);
        items->Columns->Add("รวม",94,HorizontalAlignment::Right);
        for each(ReceiptItem^ item in original->Items) {
            auto row=items->Items->Add(item->ProductName);
            row->SubItems->Add(item->Quantity.ToString());
            row->SubItems->Add(item->UnitPrice.ToString("N2"));
            row->SubItems->Add(item->Amount.ToString("N2"));
        }
        products->Controls->Add(items);
    }

 public:
    ReceiptDetailForm(ReceiptData^ receipt,bool edit) {
        original=receipt;
        ClientSize=Drawing::Size(856,574);
        FormBorderStyle=Windows::Forms::FormBorderStyle::FixedDialog;
        MaximizeBox=false; MinimizeBox=false; ShowInTaskbar=false;
        StartPosition=FormStartPosition::CenterParent;
        Font=gcnew Drawing::Font("Leelawadee UI",10);
        BackColor=Color::FromArgb(243,247,249);
        ForeColor=Color::FromArgb(22,43,61);
        Text=edit?"แก้ไขใบเสร็จ":"รายละเอียดใบเสร็จ";
        BaseForm::Caption(this,Text+"  #"+receipt->Id.ToString(),23,10,774,46,17,true);
        auto paper=gcnew Panel();
        paper->SetBounds(24,69,353,481);
        paper->BackColor=Color::White;
        paper->Padding=Windows::Forms::Padding(10);
        Controls->Add(paper);
        LoadPicture(paper);

        BaseForm::Caption(this,"ชื่อร้าน",402,61,410,27,10,true);
        store=gcnew TextBox();
        store->Name="StoreName"; store->SetBounds(402,90,428,30);
        store->Text=receipt->StoreName; store->ReadOnly=!edit;
        Controls->Add(store);
        BaseForm::Caption(this,"วันที่ซื้อ",402,123,190,26,10,true);
        purchased=gcnew DateTimePicker();
        purchased->Name="PurchaseDate"; purchased->SetBounds(402,151,201,30);
        purchased->Format=DateTimePickerFormat::Custom;
        purchased->CustomFormat="dd/MM/yyyy";
        purchased->Value=receipt->PurchaseDate;
        purchased->Enabled=edit;
        Controls->Add(purchased);
        BaseForm::Caption(this,"ยอดสุทธิ (บาท)",620,123,204,26,10,true);
        amount=gcnew TextBox();
        amount->Name="Total"; amount->SetBounds(620,151,210,30);
        amount->Text=receipt->Total.ToString("F2",Globalization::CultureInfo::InvariantCulture);
        amount->ReadOnly=!edit;
        Controls->Add(amount);
        BaseForm::Caption(this,"ประเภท",402,184,410,26,10,true);
        category=gcnew ComboBox();
        category->Name="Category"; category->DropDownStyle=ComboBoxStyle::DropDownList;
        category->SetBounds(402,212,428,32);
        for(int i=1;i<=10;i++) category->Items->Add(CategoryLabels::Thai((ReceiptCategory)i));
        category->SelectedIndex=(int)receipt->Category-1;
        category->Enabled=edit;
        Controls->Add(category);
        AddTabs();
        warning=BaseForm::Caption(this,"",402,481,430,29,9,false);
        warning->ForeColor=Color::Firebrick;
        auto close=BaseForm::Primary(this,edit?"ยกเลิก":"ปิด",edit?535:692,511,138);
        close->Height=39; close->DialogResult=Windows::Forms::DialogResult::Cancel;
        CancelButton=close;
        if(edit) {
            close->BackColor=Color::White; close->ForeColor=BaseForm::Accent();
            auto save=BaseForm::Primary(this,"บันทึก",692,511,138);
            save->Height=39;
            save->Click+=gcnew EventHandler(this,&ReceiptDetailForm::SaveChanges);
            AcceptButton=save;
        }
    }
    ~ReceiptDetailForm() { if(preview) delete preview->Image; }
 };
}
