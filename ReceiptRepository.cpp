#include "ReceiptRepository.h"
#include <vcclr.h>
#include <winsqlite/winsqlite3.h>

using namespace System;
using namespace System::IO;
using namespace System::Globalization;
using namespace System::Collections::Generic;

namespace ReceiptOCR {
namespace {
    // Keep opaque SQLite types out of CLR metadata. Only native code owns handles.
#pragma managed(push, off)
    struct Connection {
        sqlite3* handle = nullptr;
        Connection() = default;
        Connection(const Connection&) = delete;
        ~Connection() { sqlite3_close(handle); } // also rolls back incomplete writes
        int Open(const wchar_t* file) { return sqlite3_open16(file,&handle); }
        int Timeout() { return sqlite3_busy_timeout(handle,4000); }
        int Execute(const char* sql) { return sqlite3_exec(handle,sql,nullptr,nullptr,nullptr); }
        sqlite3_int64 NewId() { return sqlite3_last_insert_rowid(handle); }
        const wchar_t* Error() {
            return handle ? (const wchar_t*)sqlite3_errmsg16(handle) : L"Cannot open SQLite";
        }
    };
    struct Statement {
        sqlite3_stmt* stmt = nullptr;
        Statement() = default;
        Statement(const Statement&) = delete;
        ~Statement() { sqlite3_finalize(stmt); }
        int Prepare(Connection& db,const char* sql) {
            return sqlite3_prepare_v2(db.handle,sql,-1,&stmt,nullptr);
        }
        int BindInt(int i,sqlite3_int64 n) { return sqlite3_bind_int64(stmt,i,n); }
        int BindText(int i,const wchar_t* text,int length) {
            return sqlite3_bind_text16(stmt,i,text,length*2,SQLITE_TRANSIENT);
        }
        int Step() { return sqlite3_step(stmt); }
        sqlite3_int64 Int(int col) { return sqlite3_column_int64(stmt,col); }
        const wchar_t* Value(int col) { return (const wchar_t*)sqlite3_column_text16(stmt,col); }
        int Length(int col) { return sqlite3_column_bytes16(stmt,col)/2; }
    };
#pragma managed(pop)

    struct Database : Connection {
        void Check(int rc) {
            if(rc!=SQLITE_OK) throw gcnew InvalidOperationException(gcnew String(Error()));
        }
        Database(String^ folder) {
            if(String::IsNullOrEmpty(folder)) throw gcnew InvalidOperationException("Initialize SQLite first");
            String^ file = Path::Combine(folder,"receipts.db");
            pin_ptr<const wchar_t> path = PtrToStringChars(file);
            Check(Open(path));
            Check(Timeout());
            Run("PRAGMA foreign_keys=ON");
        }
        void Run(const char* sql) { Check(Execute(sql)); }
    };

    struct Query : Statement {
        Database& db;
        Query(Database& session, const char* sql) : db(session) {
            db.Check(Prepare(db,sql));
        }
        void Number(int index, sqlite3_int64 value) { db.Check(BindInt(index,value)); }
        void Text(int index, String^ value) {
            if(!value) value = String::Empty;
            pin_ptr<const wchar_t> chars = PtrToStringChars(value);
            db.Check(BindText(index,chars,value->Length));
        }
        bool Next() {
            int rc = Step();
            if(rc == SQLITE_ROW) return true;
            if(rc != SQLITE_DONE) db.Check(rc);
            return false;
        }
        String^ Read(int col) {
            auto text = Value(col);
            return text ? gcnew String(text,0,Length(col)) : String::Empty;
        }
    };

    Int64 Satang(Decimal value) {
        if(value < Decimal::Zero || Decimal::Round(value,2)!=value)
            throw gcnew ArgumentException("จำนวนเงินต้องไม่ติดลบและมีทศนิยมไม่เกิน 2 ตำแหน่ง");
        return Decimal::ToInt64(value * Decimal(100));
    }
    Decimal Baht(Int64 value) { return Decimal(value) / Decimal(100); }
    String^ Stamp(DateTime date) {
        return date.ToString("yyyy-MM-dd HH:mm:ss.fffffff",CultureInfo::InvariantCulture);
    }
    void RequireCategory(ReceiptCategory value) {
        if(!Enum::IsDefined(ReceiptCategory::typeid,value))
            throw gcnew ArgumentException("ประเภทใบเสร็จไม่ถูกต้อง");
    }
    String^ StoredImage(Database& db, int id) {
        Query q(db,"SELECT image_path FROM receipts WHERE id=?");
        q.Number(1,id);
        if(!q.Next()) throw gcnew InvalidOperationException("ไม่พบใบเสร็จ");
        return q.Read(0);
    }
}

void ReceiptRepository::Initialize() {
    if(!root) root = Path::Combine(Environment::GetFolderPath(
        Environment::SpecialFolder::LocalApplicationData),"ReceiptOCR");
    Directory::CreateDirectory(Path::Combine(root,"images"));
    Database db(root);
    db.Run("BEGIN IMMEDIATE;"
        "CREATE TABLE IF NOT EXISTS categories(id INTEGER PRIMARY KEY, name TEXT NOT NULL);"
        "CREATE TABLE IF NOT EXISTS receipts("
        "id INTEGER PRIMARY KEY AUTOINCREMENT, store_name TEXT NOT NULL, purchase_date TEXT NOT NULL,"
        "total_satang INTEGER NOT NULL CHECK(total_satang>=0), category_id INTEGER NOT NULL REFERENCES categories(id),"
        "raw_text TEXT NOT NULL, image_path TEXT NOT NULL UNIQUE);"
        "CREATE TABLE IF NOT EXISTS receipt_items("
        "receipt_id INTEGER NOT NULL REFERENCES receipts(id) ON DELETE CASCADE, position INTEGER NOT NULL,"
        "product_name TEXT NOT NULL, quantity TEXT NOT NULL, unit_satang INTEGER NOT NULL,"
        "amount_satang INTEGER NOT NULL, PRIMARY KEY(receipt_id,position));"
        "CREATE INDEX IF NOT EXISTS receipt_dates ON receipts(purchase_date);"
        "CREATE INDEX IF NOT EXISTS receipt_categories ON receipts(category_id);");
    for(int i=1;i<=10;i++) {
        Query q(db,"INSERT OR IGNORE INTO categories(id,name) VALUES(?,?)");
        q.Number(1,i);
        q.Text(2,CategoryLabels::Thai((ReceiptCategory)i));
        q.Next();
    }
    db.Run("COMMIT");
}

String^ ReceiptRepository::ResolveImagePath(String^ relativePath) {
    Guid key;
    if(!relativePath || !Guid::TryParseExact(Path::GetFileNameWithoutExtension(relativePath),"N",key) ||
       relativePath!=Path::Combine("images",key.ToString("N")+".png"))
        throw gcnew InvalidDataException("พาธรูปไม่ถูกต้อง");
    return Path::Combine(root,relativePath);
}

void ReceiptRepository::Save(ReceiptData^ data, String^ imagePath) { Write(data,imagePath,false); }
void ReceiptRepository::Update(ReceiptData^ data) { Write(data,nullptr,true); }

void ReceiptRepository::Write(ReceiptData^ data, String^ imagePath, bool editing) {
    if(!data || String::IsNullOrWhiteSpace(data->StoreName) || !data->Items ||
       data->PurchaseDate==DateTime::MinValue || (editing ? data->Id<=0 : data->Id!=0))
        throw gcnew ArgumentException("ตรวจสอบรหัส ชื่อร้าน วันที่ และรายการสินค้า");
    RequireCategory(data->Category);
    Int64 total = Satang(data->Total);
    Database db(root);
    db.Run("BEGIN IMMEDIATE");
    int id = data->Id;
    String^ relative = editing ? StoredImage(db,id) : Path::Combine("images",Guid::NewGuid().ToString("N")+".png");
    String^ dest = ResolveImagePath(relative);
    bool copied = false;
    try {
        Query q(db, editing ?
            "UPDATE receipts SET store_name=?,purchase_date=?,total_satang=?,category_id=?,raw_text=? WHERE id=?" :
            "INSERT INTO receipts(store_name,purchase_date,total_satang,category_id,raw_text,image_path) VALUES(?,?,?,?,?,?)");
        q.Text(1,data->StoreName->Trim());
        q.Text(2,Stamp(data->PurchaseDate));
        q.Number(3,total);
        q.Number(4,(int)data->Category);
        q.Text(5,data->RawText);
        if(editing) q.Number(6,id); else q.Text(6,relative);
        q.Next();
        if(editing) {
            Query clear(db,"DELETE FROM receipt_items WHERE receipt_id=?");
            clear.Number(1,id);
            clear.Next();
        } else id = Convert::ToInt32(db.NewId());
        int position = 0;
        for each(ReceiptItem^ item in data->Items) {
            if(!item || String::IsNullOrWhiteSpace(item->ProductName) || item->Quantity<=Decimal::Zero)
                throw gcnew ArgumentException("ตรวจสอบชื่อและจำนวนสินค้า");
            Query row(db,"INSERT INTO receipt_items(receipt_id,position,product_name,quantity,unit_satang,amount_satang) VALUES(?,?,?,?,?,?)");
            row.Number(1,id);
            row.Number(2,position++);
            row.Text(3,item->ProductName);
            row.Text(4,item->Quantity.ToString(CultureInfo::InvariantCulture));
            row.Number(5,Satang(item->UnitPrice));
            row.Number(6,Satang(item->Amount));
            row.Next();
        }
        if(!editing) {
            File::Copy(imagePath,dest,false);
            copied = true;
        }
        db.Run("COMMIT");
    } catch(...) {
        if(copied) File::Delete(dest);
        throw;
    }
    data->Id = id;
    data->ImagePath = relative;
}

void ReceiptRepository::Delete(int id) {
    Database db(root);
    db.Run("BEGIN IMMEDIATE");
    String^ image = ResolveImagePath(StoredImage(db,id));
    Query q(db,"DELETE FROM receipts WHERE id=?");
    q.Number(1,id);
    q.Next();
    db.Run("COMMIT");
    try { File::Delete(image); }
    catch(Exception^ e) { throw gcnew IOException("ลบข้อมูลแล้ว แต่ลบสำเนาภาพไม่ได้",e); }
}
List<ReceiptData^>^ ReceiptRepository::GetAll() {
    return Search("", Nullable<ReceiptCategory>(), Nullable<DateTime>(), Nullable<DateTime>());
}

List<ReceiptData^>^ ReceiptRepository::Search(String^ keyword, Nullable<ReceiptCategory> category,
    Nullable<DateTime> fromDay, Nullable<DateTime> throughDay) {
    if(category.HasValue) RequireCategory(category.Value);
    DateTime start = fromDay.GetValueOrDefault(DateTime::MinValue).Date;
    DateTime end = throughDay.GetValueOrDefault(DateTime::MaxValue).Date;
    if(end < start) throw gcnew ArgumentException("วันสิ้นสุดต้องไม่ก่อนวันเริ่มต้น");
    Database db(root);
    Query q(db,
        "SELECT r.id,store_name,purchase_date,total_satang,category_id,raw_text,image_path,"
        "i.receipt_id,i.product_name,i.quantity,i.unit_satang,i.amount_satang "
        "FROM receipts r LEFT JOIN receipt_items i ON i.receipt_id=r.id "
        "WHERE purchase_date BETWEEN ?1 AND ?2 AND (?3=0 OR category_id=?3) "
        "AND (?4='' OR instr(lower(store_name),lower(?4)) OR instr(lower(raw_text),lower(?4)) "
        "OR EXISTS(SELECT 1 FROM receipt_items x WHERE x.receipt_id=r.id AND instr(lower(x.product_name),lower(?4)))) "
        "ORDER BY purchase_date DESC,r.id DESC,i.position");
    q.Text(1,Stamp(start));
    q.Text(2,Stamp(end.AddTicks(TimeSpan::TicksPerDay-1)));
    q.Number(3,category.HasValue ? (int)category.Value : 0);
    q.Text(4,keyword ? keyword->Trim() : "");
    auto result = gcnew List<ReceiptData^>();
    ReceiptData^ data = nullptr;
    while(q.Next()) {
        if(!data || data->Id!=q.Int(0)) {
            data = gcnew ReceiptData();
            data->Id = (int)q.Int(0);
            data->StoreName = q.Read(1);
            data->PurchaseDate = DateTime::ParseExact(q.Read(2),"yyyy-MM-dd HH:mm:ss.fffffff",CultureInfo::InvariantCulture);
            data->Total = Baht(q.Int(3));
            data->Category = (ReceiptCategory)(int)q.Int(4);
            data->RawText = q.Read(5);
            data->ImagePath = q.Read(6);
            result->Add(data);
        }
        if(q.Int(7)) {
            auto item = gcnew ReceiptItem();
            item->ProductName = q.Read(8);
            item->Quantity = Decimal::Parse(q.Read(9),CultureInfo::InvariantCulture);
            item->UnitPrice = Baht(q.Int(10));
            item->Amount = Baht(q.Int(11));
            data->Items->Add(item);
        }
    }
    return result;
}

ReceiptSummary^ ReceiptRepository::GetSummary() { return GetSummaryForMonth(DateTime::Today); }

static ReceiptSummary^ ReadSummary(Database& db, DateTime month) {
    Query q(db,"SELECT category_id,count(*),sum(total_satang),"
        "sum(CASE WHEN substr(purchase_date,1,7)=? THEN total_satang ELSE 0 END) "
        "FROM receipts GROUP BY category_id");
    q.Text(1,month.ToString("yyyy-MM",CultureInfo::InvariantCulture));
    auto summary = gcnew ReceiptSummary();
    for(int i=1;i<=10;i++) summary->ByCategory[(ReceiptCategory)i] = Decimal::Zero;
    while(q.Next()) {
        summary->Count += (int)q.Int(1);
        summary->Total += Baht(q.Int(2));
        summary->MonthTotal += Baht(q.Int(3));
        summary->ByCategory[(ReceiptCategory)(int)q.Int(0)] = Baht(q.Int(2));
    }
    return summary;
}

ReceiptSummary^ ReceiptRepository::GetSummaryForMonth(DateTime month) {
    Database db(root);
    return ReadSummary(db,month);
}

DashboardData^ ReceiptRepository::GetDashboard(DateTime today) {
    // Read all three views from a single snapshot, without item rows or OCR text.
    auto view = gcnew DashboardData();
    view->Today = today.Date;
    view->Daily = gcnew array<Decimal>(7);
    view->Recent = gcnew List<RecentReceipt^>();
    Database db(root);
    db.Run("BEGIN");
    view->Summary = ReadSummary(db,view->Today);
    auto first = view->Today.AddDays(-6);
    Query days(db,"SELECT substr(purchase_date,1,10),sum(total_satang) FROM receipts "
                  "WHERE purchase_date>=? AND purchase_date<? GROUP BY 1");
    days.Text(1,Stamp(first));
    days.Text(2,Stamp(view->Today.AddDays(1)));
    while(days.Next()) {
        auto day = DateTime::ParseExact(days.Read(0),"yyyy-MM-dd",CultureInfo::InvariantCulture);
        view->Daily[day.Subtract(first).Days] = Baht(days.Int(1));
    }
    Query recent(db,"SELECT purchase_date,store_name,category_id,total_satang FROM receipts "
                    "ORDER BY purchase_date DESC,id DESC LIMIT 5");
    while(recent.Next()) {
        auto line = gcnew RecentReceipt();
        line->Purchased = DateTime::ParseExact(recent.Read(0),"yyyy-MM-dd HH:mm:ss.fffffff",CultureInfo::InvariantCulture);
        line->Store = recent.Read(1);
        line->Category = (ReceiptCategory)(int)recent.Int(2);
        line->Amount = Baht(recent.Int(3));
        view->Recent->Add(line);
    }
    db.Run("COMMIT");
    return view;
}

// Called only by MainForm::Smoke, using a unique, disposable test database.
void ReceiptRepository::TestStorage(ReceiptData^ sample, String^ png) {
    auto oldRoot = root;
    String^ temp = Path::Combine(Path::GetTempPath(),"BillCheck-"+Guid::NewGuid().ToString("N"));
    root = temp;
    try {
        Initialize();
        sample->RawText = "บิล O'Brien 100%";
        Save(sample,png);
        auto copy = ResolveImagePath(sample->ImagePath);
        Initialize(); // reopening an existing database must preserve rows
        auto rows = GetAll();
        if(rows->Count!=1 || rows[0]->StoreName!=sample->StoreName || rows[0]->RawText!=sample->RawText ||
           rows[0]->Items->Count!=1 || rows[0]->Items[0]->ProductName!="สินค้า" ||
           rows[0]->Category!=ReceiptCategory::Grocery || !File::Exists(copy))
            throw gcnew Exception("SQLite reopen");
        auto other = gcnew ReceiptData();
        other->StoreName = "อีกร้าน";
        other->PurchaseDate = sample->PurchaseDate.AddMonths(-1);
        other->Total = Baht(1);
        try { Save(other,Path::Combine(temp,"missing.png")); throw gcnew Exception("Missing image accepted"); }
        catch(FileNotFoundException^) {}
        if(other->Id!=0 || GetSummary()->Count!=1) throw gcnew Exception("Image rollback");
        Save(other,png);
        auto sum = GetSummaryForMonth(sample->PurchaseDate);
        if(sum->Count!=2 || sum->MonthTotal!=sample->Total || sum->Total!=Baht(125051) ||
           sum->ByCategory->Count!=10 || sum->ByCategory[ReceiptCategory::Other]!=Baht(1))
            throw gcnew Exception("SQLite summary");
        auto day = Nullable<DateTime>(sample->PurchaseDate);
        auto group = Nullable<ReceiptCategory>(ReceiptCategory::Grocery);
        if(Search("สินค้า",group,day,day)->Count!=1 || Search("อีกร้าน",group,day,day)->Count!=0 ||
           Search("O'Brien",group,day,day)->Count!=1)
            throw gcnew Exception("SQLite filters");
        auto edit = rows[0];
        edit->Total = Baht(155);
        edit->Items[0]->Quantity = Decimal::Zero;
        try { Update(edit); throw gcnew Exception("Invalid quantity accepted"); }
        catch(ArgumentException^) {}
        if(GetAll()[0]->Total!=sample->Total || GetAll()[0]->Items->Count!=1)
            throw gcnew Exception("SQLite rollback");
        edit->Items[0]->Quantity = Baht(150);
        edit->Category = ReceiptCategory::Fuel;
        Update(edit);
        if(GetAll()[0]->Items[0]->Quantity!=Baht(150) || GetSummary()->ByCategory[ReceiptCategory::Fuel]!=Baht(155))
            throw gcnew Exception("SQLite update");
        Delete(sample->Id);
        Delete(other->Id);
        if(GetSummary()->Count || File::Exists(copy) || !File::Exists(png))
            throw gcnew Exception("SQLite delete");
        auto date = DateTime(2026,1,3);
        auto blank = GetDashboard(date);
        if(blank->Summary->Count || blank->Recent->Count || blank->Daily[6]!=Decimal::Zero)
            throw gcnew Exception("Empty dashboard");
        // Dec 27 through Jan 4, plus a second receipt late on Jan 3.
        for(int i=-7;i<=2;i++) {
            auto row = gcnew ReceiptData();
            row->StoreName = "ร้านทดสอบ";
            row->PurchaseDate = date.AddDays(i==2 ? 0 : i).AddHours(i==2 ? 23 : 8);
            row->Total = Baht(101);
            row->Category = (ReceiptCategory)(i+8);
            Save(row,png);
        }
        auto dash = GetDashboard(date);
        if(dash->Summary->Count!=10 || dash->Summary->Total!=Baht(1010) ||
           dash->Summary->MonthTotal!=Baht(505) || dash->Recent->Count!=5 ||
           dash->Recent[0]->Purchased.Date!=date.AddDays(1) || dash->Recent[1]->Purchased.Hour!=23 ||
           dash->Daily[0]!=Baht(101) || dash->Daily[6]!=Baht(202))
            throw gcnew Exception("Dashboard date boundaries");
        for(int i=1;i<=10;i++)
            if(dash->Summary->ByCategory[(ReceiptCategory)i]!=Baht(101))
                throw gcnew Exception("Dashboard categories");
    } finally {
        root = oldRoot;
        if(Directory::Exists(temp) && Path::GetDirectoryName(temp)==Path::GetTempPath()->TrimEnd('\\') &&
           Path::GetFileName(temp)->StartsWith("BillCheck-"))
            Directory::Delete(temp,true);
    }
}
}
