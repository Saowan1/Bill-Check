#pragma once
#include "BaseForm.h"
#include "ReceiptDetailForm.h"

namespace ReceiptOCR {
 public ref class HistoryForm : BaseForm {
    TextBox^ keyword;
    ComboBox^ category;
    DateTimePicker^ first;
    DateTimePicker^ last;
    Label^ count;
    Label^ total;
    Label^ message;
    Button^ exportButton;
    DataGridView^ table;
    Timer^ delay;
    Collections::Generic::List<ReceiptData^>^ results;

    static String^ Money(Decimal n) {
        return n.ToString("N2",Globalization::CultureInfo::InvariantCulture);
    }
    DateTimePicker^ DateFilter(Panel^ parent,String^ name,int x) {
        auto picker=gcnew DateTimePicker();
        picker->Name=name;
        picker->Format=DateTimePickerFormat::Custom;
        picker->CustomFormat="dd/MM/yyyy";
        picker->ShowCheckBox=true;
        picker->Checked=false;
        picker->SetBounds(x,46,137,30);
        parent->Controls->Add(picker);
        return picker;
    }
    void Column(String^ key,String^ caption,int width,bool action) {
        DataGridViewColumn^ column;
        if(action) {
            auto link=gcnew DataGridViewLinkColumn();
            link->Text=caption;
            link->UseColumnTextForLinkValue=true;
            link->TrackVisitedState=false;
            link->LinkBehavior=LinkBehavior::HoverUnderline;
            link->LinkColor=key=="delete"?Color::Firebrick:Accent();
            link->DefaultCellStyle->Alignment=DataGridViewContentAlignment::MiddleCenter;
            column=link;
        } else column=gcnew DataGridViewTextBoxColumn();
        column->Name=key;
        column->HeaderText=action?"":caption;
        column->SortMode=DataGridViewColumnSortMode::NotSortable;
        column->Width=width;
        if(key=="store") column->AutoSizeMode=DataGridViewAutoSizeColumnMode::Fill;
        if(key=="amount") {
            column->DefaultCellStyle->Alignment=DataGridViewContentAlignment::MiddleRight;
            column->HeaderCell->Style->Alignment=DataGridViewContentAlignment::MiddleRight;
        }
        table->Columns->Add(column);
    }
    void BuildTable() {
        table=gcnew DataGridView();
        table->Name="Receipts";
        table->SetBounds(28,242,814,450);
        table->Anchor=AnchorStyles::Top | AnchorStyles::Left | AnchorStyles::Right | AnchorStyles::Bottom;
        table->ReadOnly=true;
        table->AllowUserToAddRows=false;
        table->AllowUserToDeleteRows=false;
        table->AllowUserToResizeRows=false;
        table->AllowUserToResizeColumns=false;
        table->RowHeadersVisible=false;
        table->MultiSelect=false;
        table->SelectionMode=DataGridViewSelectionMode::FullRowSelect;
        table->BackgroundColor=Color::White;
        table->BorderStyle=BorderStyle::None;
        table->GridColor=Color::FromArgb(228,236,239);
        table->CellBorderStyle=DataGridViewCellBorderStyle::SingleHorizontal;
        table->ColumnHeadersBorderStyle=DataGridViewHeaderBorderStyle::None;
        table->EnableHeadersVisualStyles=false;
        table->ColumnHeadersHeightSizeMode=DataGridViewColumnHeadersHeightSizeMode::DisableResizing;
        table->ColumnHeadersHeight=43;
        table->ColumnHeadersDefaultCellStyle->BackColor=Color::FromArgb(226,238,239);
        table->ColumnHeadersDefaultCellStyle->ForeColor=ForeColor;
        table->ColumnHeadersDefaultCellStyle->Font=gcnew Drawing::Font(Font,FontStyle::Bold);
        table->ColumnHeadersDefaultCellStyle->Padding=Windows::Forms::Padding(7,0,7,0);
        table->RowTemplate->Height=45;
        table->DefaultCellStyle->Padding=Windows::Forms::Padding(7,0,7,0);
        table->DefaultCellStyle->ForeColor=ForeColor;
        table->DefaultCellStyle->SelectionBackColor=Color::FromArgb(225,247,240);
        table->DefaultCellStyle->SelectionForeColor=ForeColor;
        Column("date","วันที่ซื้อ",124,false);
        Column("store","ชื่อร้าน",140,false);
        Column("category","ประเภท",190,false);
        Column("amount","ยอดสุทธิ (บาท)",137,false);
        Column("view","ดู",48,true);
        Column("edit","แก้ไข",67,true);
        Column("delete","ลบ",53,true);
        table->CellContentClick+=gcnew DataGridViewCellEventHandler(this,&HistoryForm::ActionClick);
        Controls->Add(table);
        message=Caption(table,"",16,100,782,76,11,false);
        message->TextAlign=ContentAlignment::MiddleCenter;
        message->Anchor=AnchorStyles::Top | AnchorStyles::Left | AnchorStyles::Right;
        message->BackColor=Color::White;
    }
    void FiltersChanged(Object^,EventArgs^) {
        delay->Stop();
        table->Enabled=false;
        exportButton->Enabled=false;
        delay->Start();
    }
    void Apply(Object^,EventArgs^) { RefreshHistory(); }
    void Reset(Object^,EventArgs^) {
        keyword->Clear(); category->SelectedIndex=0;
        first->Checked=false; last->Checked=false;
        RefreshHistory();
    }
    void ActionClick(Object^,DataGridViewCellEventArgs^ e) {
        if(e->RowIndex<0 || e->ColumnIndex<0 || !table->Enabled) return;
        auto action=table->Columns[e->ColumnIndex]->Name;
        auto receipt=safe_cast<ReceiptData^>(table->Rows[e->RowIndex]->Tag);
        try {
            if(action=="delete") {
                auto answer=MessageBox::Show(this,
                    "ลบใบเสร็จ #"+receipt->Id.ToString()+" ของ "+receipt->StoreName+
                    " ยอด ฿"+Money(receipt->Total)+" พร้อมรายการสินค้าและสำเนารูปภาพหรือไม่?\nไม่สามารถย้อนกลับได้",
                    "ยืนยันการลบใบเสร็จ",MessageBoxButtons::YesNo,MessageBoxIcon::Warning,MessageBoxDefaultButton::Button2);
                if(answer!=Windows::Forms::DialogResult::Yes) return;
                ReceiptRepository::Delete(receipt->Id);
                RefreshHistory();
            } else if(action=="view" || action=="edit") {
                ReceiptDetailForm detail(receipt,action=="edit");
                if(detail.ShowDialog(this)==Windows::Forms::DialogResult::OK) RefreshHistory();
            }
        } catch(Exception^ error) {
            MessageBox::Show(this,error->Message,"จัดการใบเสร็จไม่สำเร็จ");
            RefreshHistory();
        }
    }
    static String^ CsvText(String^ value) {
        // Escape embedded quotes and prevent spreadsheet formula evaluation.
        String^ trimmed=value->TrimStart();
        String^ prefix="=+-@";
        if(trimmed->Length && prefix->IndexOf(trimmed[0])>=0) value="'"+value;
        return "\""+value->Replace("\"","\"\"")+"\"";
    }
    void WriteCsv(String^ file) {
        auto culture=Globalization::CultureInfo::InvariantCulture;
        IO::StreamWriter output(file,false,gcnew System::Text::UTF8Encoding(true));
        output.WriteLine("รหัส,วันที่ซื้อ (ค.ศ.),ชื่อร้าน,ประเภท,ยอดสุทธิ (บาท)");
        for each(ReceiptData^ receipt in results) {
            output.WriteLine(receipt->Id.ToString(culture)+","+
                receipt->PurchaseDate.ToString("yyyy-MM-dd HH:mm:ss",culture)+","+
                CsvText(receipt->StoreName)+","+CsvText(CategoryLabels::Thai(receipt->Category))+","+
                receipt->Total.ToString("F2",culture));
        }
    }
    void Export(Object^,EventArgs^) {
        if(!results || !results->Count) return;
        SaveFileDialog choose;
        choose.Filter="CSV (*.csv)|*.csv";
        choose.DefaultExt="csv";
        choose.FileName="BillCheck-"+DateTime::Today.ToString("yyyyMMdd",Globalization::CultureInfo::InvariantCulture)+".csv";
        if(choose.ShowDialog(this)!=Windows::Forms::DialogResult::OK) return;
        try {
            if(!String::Equals(IO::Path::GetExtension(choose.FileName),".csv",StringComparison::OrdinalIgnoreCase))
                throw gcnew ArgumentException("เลือกไฟล์นามสกุล .csv");
            WriteCsv(choose.FileName);
            MessageBox::Show(this,"ส่งออก "+results->Count.ToString()+" รายการแล้ว","Bill Check");
        } catch(Exception^ e) { MessageBox::Show(this,e->Message,"ส่งออกไม่ได้"); }
    }
 public:
    HistoryForm() {
        AutoScroll=false;
        Caption(this,"ประวัติใบเสร็จ",28,17,530,46,20,true);
        exportButton=Primary(this,"ส่งออก CSV",685,17,157);
        exportButton->Anchor=AnchorStyles::Top | AnchorStyles::Right;
        exportButton->Click+=gcnew EventHandler(this,&HistoryForm::Export);
        exportButton->Enabled=false;
        auto filter=Card(28,81,814,97);
        filter->Anchor=AnchorStyles::Top | AnchorStyles::Left | AnchorStyles::Right;
        Caption(filter,"ค้นหาร้าน สินค้า หรือ OCR",15,10,205,29,10,true);
        keyword=gcnew TextBox();
        keyword->Name="Keyword"; keyword->SetBounds(16,46,195,30);
        filter->Controls->Add(keyword);
        Caption(filter,"ประเภท",224,10,186,29,10,true);
        category=gcnew ComboBox();
        category->Name="Category";
        category->DropDownStyle=ComboBoxStyle::DropDownList;
        category->SetBounds(224,46,167,30);
        category->DropDownWidth=235;
        category->Items->Add("ทุกประเภท");
        for(int i=1;i<=10;i++) category->Items->Add(CategoryLabels::Thai((ReceiptCategory)i));
        category->SelectedIndex=0;
        filter->Controls->Add(category);
        Caption(filter,"ตั้งแต่วันที่",404,10,137,29,10,true);
        Caption(filter,"ถึงวันที่",554,10,137,29,10,true);
        first=DateFilter(filter,"FromDay",404);
        last=DateFilter(filter,"ThroughDay",554);
        auto clear=Primary(filter,"ล้างตัวกรอง",703,42,98);
        clear->Height=34;
        clear->BackColor=Color::FromArgb(225,245,239);
        clear->ForeColor=Accent();
        clear->Click+=gcnew EventHandler(this,&HistoryForm::Reset);
        count=Caption(this,"",28,189,305,44,12,true);
        total=Caption(this,"",340,189,502,44,14,true);
        total->Anchor=AnchorStyles::Top | AnchorStyles::Right;
        total->TextAlign=ContentAlignment::MiddleRight;
        total->ForeColor=Accent();
        BuildTable();
        delay=gcnew Timer();
        delay->Interval=280;
        delay->Tick+=gcnew EventHandler(this,&HistoryForm::Apply);
        auto changed=gcnew EventHandler(this,&HistoryForm::FiltersChanged);
        keyword->TextChanged+=changed;
        category->SelectedIndexChanged+=changed;
        first->ValueChanged+=changed;
        last->ValueChanged+=changed;
    }
    ~HistoryForm() { delete delay; }

    void RefreshHistory() {
        delay->Stop();
        table->Enabled=true;
        table->Rows->Clear();
        results=nullptr;
        exportButton->Enabled=false;
        message->Visible=true;
        message->ForeColor=Color::SlateGray;
        count->Text=""; total->Text="";
        try {
            Nullable<ReceiptCategory> selected;
            Nullable<DateTime> fromDate,toDate;
            if(category->SelectedIndex>0) selected=Nullable<ReceiptCategory>((ReceiptCategory)category->SelectedIndex);
            if(first->Checked) fromDate=Nullable<DateTime>(first->Value.Date);
            if(last->Checked) toDate=Nullable<DateTime>(last->Value.Date);
            results=ReceiptRepository::Search(keyword->Text,selected,fromDate,toDate);
            Decimal sum=Decimal::Zero;
            for each(ReceiptData^ item in results) {
                int index=table->Rows->Add(gcnew array<Object^>{
                    item->PurchaseDate.ToString("dd/MM/yyyy",Globalization::CultureInfo::CurrentCulture),
                    item->StoreName,CategoryLabels::Thai(item->Category),Money(item->Total)});
                table->Rows[index]->Tag=item;
                sum+=item->Total;
            }
            count->Text="พบ "+results->Count.ToString()+" รายการ";
            total->Text="ยอดรวม   ฿"+Money(sum);
            message->Text=keyword->TextLength || category->SelectedIndex || first->Checked || last->Checked ?
                "ไม่พบใบเสร็จที่ตรงกับตัวกรอง" : "ยังไม่มีใบเสร็จที่บันทึกไว้";
            message->Visible=results->Count==0;
            exportButton->Enabled=results->Count>0;
            table->ClearSelection();
        } catch(Exception^ e) {
            table->Rows->Clear();
            message->Text=e->Message;
            message->ForeColor=Color::Firebrick;
        }
    }
 };
}
