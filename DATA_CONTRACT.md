# Bill Check | ข้อตกลงรับส่งข้อมูล WC-001 v2

ใช้ namespace ReceiptOCR และ include ไฟล์กลาง ห้ามคัดลอกคลาสหรือสร้าง ID ใหม่ในฟอร์ม หากจะเปลี่ยนสัญญาให้ตกลงกับเจ้าของทั้งสองฝั่งก่อน

## ทางเดินของข้อมูล

| เจ้าของ | ข้อมูลเข้าและออก | ข้อกำหนด |
|---|---|---|
| 2 • UploadForm | JPG/PNG → property String^ ProcessedImagePath | เขียน PNG ใน Temp ชื่อ GUID ใหม่ทุกครั้ง ตั้งพาธเต็มเมื่อเขียนสำเร็จแล้วเรียก Go(Page::Analyze) เท่านั้น |
| 1 • MainForm | ProcessedImagePath → AnalyzeForm(String^ imagePath) | พาธว่างเปิดหน้าเปล่าได้ พาธเดิมใช้ฟอร์มเดิม พาธใหม่แทนฟอร์มเก่าและล้างไฟล์ชั่วคราวเก่า |
| 3 • AnalyzeForm | PNG → ReceiptData^ Result | อ่านภาพแล้วปล่อยล็อก ให้ตรวจและแก้ไขก่อนเรียก RequestSave(data) |
| 1 • MainForm | event EventHandler^ SaveRequested → OnSaveRequested | อ่าน Result จากหน้าปัจจุบัน ส่งคู่กับพาธ PNG ที่ MainForm ถืออยู่ไปยัง Save |
| 1 • ReceiptRepository | Save(ReceiptData^ data, String^ imagePath), GetAll(), GetSummary() | เป็นโครง API ยังไม่มี SQLite ทั้งสามเมธอดโยน NotImplementedException |

การย้อนกลับหรือสลับ Sidebar ไม่บันทึกข้อมูล ห้ามลบไฟล์ต้นฉบับ หากเขียน PNG ไม่สำเร็จให้อยู่หน้า Upload การเลือกภาพใหม่แล้วกดวิเคราะห์จะแทนข้อมูลที่ยังไม่บันทึก

## ข้อมูลกลางจาก ReceiptData.h

| ฟิลด์ | ชนิดและความหมาย |
|---|---|
| Id | int เริ่ม 0 รอฐานข้อมูลออกเลขจริง |
| StoreName | String^ ตัดช่องว่างแล้วต้องมีชื่อ |
| PurchaseDate | DateTime ค.ศ. เวลาท้องถิ่น ถ้ารู้เฉพาะวันใช้ 00:00 ถ้าไม่รู้วันให้ผู้ใช้กรอก |
| Total | Decimal บาท ยอดสุทธิไม่ติดลบ ละเอียดไม่เกินสตางค์ ค่า 0 ใช้เฉพาะเมื่อยืนยันว่าฟรี |
| Category | ReceiptCategory หนึ่งหมวดต่อใบ ค่าเริ่มต้น Other |
| RawText | String^ เก็บข้อความ OCR ดิบโดยไม่แก้ตามช่องที่ผู้ใช้แก้ |
| ImagePath | String^ ว่างได้ก่อนบันทึก หลังบันทึกให้เก็บพาธสัมพัทธ์ของสำเนาถาวร ห้ามใช้พาธ Temp เป็นประวัติ |
| Items | List<ReceiptItem^>^ เริ่มเป็นลิสต์ว่าง แต่ละรายการมี ProductName (String^) และ Quantity, UnitPrice, Amount (Decimal) ไม่สร้างรายการเมื่ออ่านไม่ออก |

## หมวดกลางจาก ReceiptCategory.h

| ID ถาวร | enum | ชื่อจาก CategoryLabels::Thai |
|---|---|---|
| 1 | FoodDrink | อาหารและเครื่องดื่ม |
| 2 | Grocery | ของใช้และซูเปอร์มาร์เก็ต |
| 3 | Transportation | การเดินทาง |
| 4 | Fuel | น้ำมันเชื้อเพลิง |
| 5 | Healthcare | สุขภาพและการแพทย์ |
| 6 | Shopping | ช้อปปิ้ง |
| 7 | Utilities | ค่าสาธารณูปโภค |
| 8 | Education | การศึกษา |
| 9 | Entertainment | ความบันเทิง |
| 10 | Other | อื่น ๆ |

**คนที่ 3** ในรุ่นนี้ Classify ยังคืน Other เสมอ งานต่อไปให้รวมคะแนนคำสำคัญจากชื่อร้านและข้อความดิบ เลือกคะแนนสูงสุดที่มากกว่า 0 หากเสมอหรือไม่มีคำตรงให้คืน Other ตั้ง SelectedCategory ครั้งเดียวหลัง OCR ของแต่ละรูป ผู้ใช้แก้ใน ComboBox ได้ ห้ามจำแนกซ้ำเมื่อกดบันทึก

```cpp
// หลังอ่านรูปใหม่ ภายใน AnalyzeForm
SelectedCategory = ReceiptClassifier::Classify(data->StoreName, data->RawText);

// เมื่อผู้ใช้ตรวจชื่อร้าน วันที่ และยอดครบ แล้วกดยืนยัน
try {
    RequestSave(data);
} catch (System::Exception^ e) {
    MessageBox::Show(e->Message);
}
```

RequestSave ใช้หมวดที่เลือก กำหนด Result แล้วส่ง event แบบ synchronous หากตัวรับโยน exception ให้แสดงข้อผิดพลาดและลองใหม่ได้ ห้ามแจ้งสำเร็จก่อนตัวรับทำงานจบ เมื่อสำเร็จฟอร์มเดิมจะป้องกันการส่งซ้ำ รอบนี้ยังไม่มีปุ่มบันทึกจริง

**คนที่ 1** Save คืน void เมื่อสำเร็จ ต้องคัดลอกภาพถาวร เก็บ category_id ตามเลขด้านบนและยอดเป็นสตางค์ จากนั้นรีเฟรช History และ Home โดย GetAll คืน List<ReceiptData^>^ ส่วน GetSummary คืน ReceiptSummary^ มี Count (int), Total, MonthTotal (Decimal บาท) และ ByCategory (Dictionary<ReceiptCategory, Decimal> ยอดสะสมทุกเดือน หมวดที่ไม่มีให้แสดง 0)

## ตรวจรับ

ใช้ --test ตาม README ทดสอบใบจำลองวันที่ 18 ธันวาคม 2026 ยอด 1,250.50 บาท มีหนึ่งรายการ เริ่มจากข้อความว่างได้ Other แล้วเลือก Grocery ตรวจว่าตัวรับได้ ID 2 พร้อมรูปและข้อมูลครบหนึ่งครั้งแม้ลองส่งซ้ำ เป็นการทดสอบสัญญาระหว่างฟอร์ม ไม่ได้ทดสอบ OCR, การให้คะแนนคำสำคัญ หรือ SQLite
