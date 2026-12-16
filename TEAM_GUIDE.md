# Bill Check • ข้อตกลงทีม ฉบับ Sidebar

## ก่อนเริ่มงาน

ก่อนลงมือเปลี่ยนงาน ให้ AI อ่าน [WORK_CARD.md](WORK_CARD.md) ตรวจข้อมูลแบบอ่านอย่างเดียว แล้วแสดง Work Card ที่กรอกครบในแชตให้เจ้าของงานอ่านและหยุดรอยืนยัน ห้ามแก้ไฟล์หรือรันคำสั่งที่เปลี่ยนสถานะก่อนยืนยัน หากขยายขอบเขตให้เสนอฉบับแก้ไขและรอยืนยันใหม่

## แนวทางใช้งาน

อ่าน [DATA_CONTRACT.md](DATA_CONTRACT.md) ก่อนแก้ฟอร์ม ตรวจชื่อ event ชนิดข้อมูล และ ID หมวดกับโค้ดกลางก่อนส่งงาน

ใช้ไฟล์นี้เป็นข้ออ้างอิงร่วมกัน เปลี่ยนสัญญาระหว่างหน้าหลังตกลงกับผู้ส่งและผู้รับ แล้วแก้เอกสารพร้อมโค้ดใน PR เดียวกัน

## เจ้าของงาน

| คน / branch | ไฟล์ | หน้าที่ |
|---|---|---|
| 1 • feature/home | main.cpp, MainForm.h, BaseForm.h, HomeForm.h, HistoryForm.h, ReceiptData.h, ReceiptCategory.h, ReceiptRepository.h/.cpp, .sln, .vcxproj และเอกสารกลาง | คุมการเปลี่ยนหน้า ธีม ฐานข้อมูล สรุปยอด และรวมงาน |
| 2 • feature/upload | UploadForm.h, ImageProcessor.h/.cpp | นำเข้าภาพ เลือก ROI และปรับภาพ |
| 3 • feature/analyze | AnalyzeForm.h, OcrService.h/.cpp, ReceiptClassifier.h/.cpp | Tesseract ภาษาไทยและอังกฤษ แยกข้อมูล จำแนกประเภทและตรวจแก้ |

ใช้ namespace ReceiptOCR, C++17, .NET Framework 4.8 และ Release x64 ตาม README ไฟล์ ImageProcessor.cpp คอมไพล์แบบ native ส่วน OcrService.cpp ยังอยู่ในโหมด managed หากต้องเพิ่มไฟล์ .cpp หรือเปลี่ยนตัวเลือก build ให้ประสานคนที่ 1

## สิ่งที่โค้ดทำอยู่

- main.cpp เปิด MainForm หน้าต่างเดียว ขนาดพื้นที่เริ่มต้น 1100 × 720 และ Sidebar กว้าง 230 ทุกหน้าสืบทอด BaseForm ฝังใน host ด้วย Dock Fill พื้นที่เริ่มต้น 870 × 720 ใช้ Leelawadee UI 10 pt และ Heading, Card, Caption, Primary, Accent ร่วมกัน UI สร้างด้วยโค้ดใน .h
- BaseForm::Go(Page) ส่ง event Navigate ให้ MainForm::Switch เรียก Show และ BringToFront ใช้ Page::Home, Upload, Analyze, History หน้าเนื้อหาไม่เปิดฟอร์มอื่นเอง ไม่ใช้ DialogResult ส่งข้อมูลระหว่างหน้า กล่องเลือกไฟล์ยังใช้ OpenFileDialog ได้
- HomeForm(), UploadForm(), HistoryForm() สร้างครั้งเดียว ปุ่มเพิ่มใบเสร็จเรียก Go(Page::Upload) การสลับหน้าไม่สร้างหน้าเหล่านี้ใหม่
- UploadForm::LoadPreview(String^ path) โหลดสำเนาภาพ เมื่อกดไปหน้าวิเคราะห์จะเขียนภาพเต็มเป็น PNG ชื่อ GUID ใน Temp ตั้ง property String^ ProcessedImagePath เป็นพาธเต็มหลังเขียนสำเร็จ แล้วเรียก Go(Page::Analyze) เพียงเลือกรูปยังไม่เปลี่ยนพาธที่ส่ง
- MainForm ส่งพาธเข้า AnalyzeForm(String^ imagePath) เมื่อเข้าใหม่ครั้งแรกหรือพาธเปลี่ยน หากยังไม่มีไฟล์ให้แสดงสถานะว่าง พาธเดิมใช้หน้าเดิม ปุ่มกลับเรียก Go(Page::Upload) ปล่อยล็อกไฟล์ทันทีหลังคัดลอกภาพ MainForm ดูแลลบ PNG ชั่วคราวเดิมเมื่อเปลี่ยนพาธหรือปิดโปรแกรม ห้ามลบภาพต้นฉบับ
- AnalyzeForm มี ComboBox ให้เลือกหมวดเอง เมื่อคนที่ 3 ต่อปุ่มยืนยัน ให้เรียก RequestSave(data) เพื่อส่ง Result ผ่าน SaveRequested ไปยัง MainForm ตัวรับเชื่อมกับ Save แล้ว แต่ Save, GetAll และ GetSummary ยังโยน NotImplementedException จึงยังไม่มีการบันทึกจริง

## งานที่ต้องพัฒนาต่อ

1. คนที่ 2 แปลงตำแหน่ง MouseDown/Move/Up จาก PictureBox แบบ Zoom หักขอบว่างและสเกล รองรับลากย้อนทิศ จำกัด ROI ให้อยู่ในภาพ ปฏิเสธกรอบว่าง ให้เลือกทั้งภาพได้ ใช้ OpenCV ปรับภาพก่อนส่งเฉพาะผลที่แสดงในช่องหลังประมวลผล รักษา checkOpenCV() และ LoadPreview ไว้สำหรับการทดสอบ
2. คนที่ 3 อ่านเฉพาะ PNG ที่รับมา ใช้ Tesseract tha+eng วางโมเดลใน tessdata ข้าง exe เมื่อติดตั้งแล้ว แจ้งเวอร์ชันและ DLL ให้คนที่ 1 เก็บข้อความดิบไว้ ให้กรอกส่วนที่ขาด ห้ามเดาชื่อร้าน วันที่ หรือยอดเงิน
3. ReceiptData.h กำหนด StoreName และ RawText เป็น System::String^, PurchaseDate เป็น System::DateTime และ Total เป็น System::Decimal หน่วยบาท ตรวจชื่อร้านไม่ว่าง วันที่ถูกต้อง และยอดสุทธิไม่ติดลบทศนิยมไม่เกินสองตำแหน่งก่อนสร้าง Result
4. คนที่ 3 ต่อ ReceiptClassifier::Classify และปุ่มยืนยันตาม DATA_CONTRACT.md อย่าใช้การเปลี่ยนหน้าเป็นคำสั่งบันทึก ให้ MainForm เรียก Save ครั้งเดียวต่อการยืนยัน เก็บสำเนาภาพถาวรก่อนลบไฟล์ชั่วคราว หากล้มเหลวให้เก็บข้อมูลไว้ลองใหม่ เมื่อสำเร็จให้รีเฟรช Home และ History ที่มีอยู่
5. แผน SQLite ใช้ %LOCALAPPDATA%\ReceiptOCR\receipts.db และ images ภายในโฟลเดอร์เดียวกัน ตาราง receipts มี id INTEGER PRIMARY KEY, store_name TEXT, purchase_date TEXT, total_satang INTEGER, category_id INTEGER, raw_text TEXT, image_path TEXT เก็บพาธสัมพัทธ์และใช้ SQL แบบผูกพารามิเตอร์ เพิ่มตารางรายการสินค้าแยกตาม id ใบเสร็จ กรอง History และสรุป Home ตามหมวดที่ยืนยัน

## ทดสอบก่อนรวม

- คนที่ 1 ตรวจ Sidebar ทั้งสี่หน้าและย้อนกลับ หลังมีฐานข้อมูลให้ตรวจยกเลิกไม่เพิ่มรายการ บันทึกครั้งเดียวได้หนึ่งรายการ ปิดเปิดใหม่ยังเห็นรูปและยอด
- คนที่ 2 ทดลองรูปแนวตั้ง แนวนอน พาธภาษาไทย ลากย้อนทิศ ครอบเฉพาะยอด แล้วเทียบ PNG กับกรอบจริง
- คนที่ 3 ทดลองภาพเต็ม ภาพเฉพาะยอด ภาพเบลอและโมเดลหาย ตัวอย่างร้านตัวอย่าง วันที่ 18/12/2569 ยอดสุทธิ 1,250.50 รับเงินสด 1,500.00 ทอน 249.50 ต้องได้ปี 2026 และ Total 1250.50 เก็บเป็น 2026-12-18 และ 125050 สตางค์ ถ้าเห็นแค่ยอดให้เว้นชื่อและวันที่จนผู้ใช้กรอก
- ทุกคนเก็บภาพหน้าจอ วิธีทดสอบ ผลที่คาด ผลจริง ปัญหาและวิธีแก้สำหรับรายงาน ใช้ใบเสร็จที่ปิดข้อมูลส่วนตัวแล้ว
