# เริ่มแชตกับ Gemini หรือ Codex

## ก่อนเริ่มงาน

ก่อนลงมือเปลี่ยนงาน ให้ AI อ่าน [WORK_CARD.md](WORK_CARD.md) ตรวจข้อมูลแบบอ่านอย่างเดียว แล้วแสดง Work Card ที่กรอกครบในแชตให้เจ้าของงานอ่านและหยุดรอยืนยัน ห้ามแก้ไฟล์หรือรันคำสั่งที่เปลี่ยนสถานะก่อนยืนยัน หากขยายขอบเขตให้เสนอฉบับแก้ไขและรอยืนยันใหม่

## แนวทางใช้งาน

อ่าน [DATA_CONTRACT.md](DATA_CONTRACT.md) ก่อนแก้ฟอร์ม ตรวจชื่อ event ชนิดข้อมูล และ ID หมวดกับโค้ดกลางก่อนส่งงาน

เปิดโฟลเดอร์ Bill-Check ในเครื่องมือที่ใช้ ตรวจ branch ตาม [README](README.md) ถ้า AI อ่าน repository ไม่ได้ ให้แนบ DATA_CONTRACT.md, WORK_CARD.md, TEAM_GUIDE.md, README.md, กฎ AGENTS.md หรือ GEMINI.md และซอร์สที่เกี่ยวข้อง โดยเฉพาะ MainForm.h, BaseForm.h และ ReceiptData.h

## คัดลอกข้อความนี้แล้วเพิ่มบทบาทหนึ่งข้อ

> ก่อนแก้ไข ให้ส่ง Work Card ตาม WORK_CARD.md ในแชตแล้วหยุดรอฉันยืนยันก่อน อ่านกฎ AI, DATA_CONTRACT.md และ TEAM_GUIDE.md ฉบับ Sidebar ก่อนทำงาน ตรวจไฟล์จริงและ branch สรุปว่าจะรับและส่งข้อมูลอย่างไร แก้เฉพาะไฟล์ที่ฉันดูแล รักษา interface เดิม ใช้ BaseForm และ Go(Page::...) ให้ MainForm เปลี่ยนหน้า ทดสอบตาม README แล้วรายงานผลจริงและงานที่ยังค้าง ห้าม push เอง

- คนที่ 1 • feature/home — ฉันดูแลระบบกลาง Home, History และ SQLite ตรวจการสลับหน้าและใช้ SaveRequested ที่มีอยู่เพื่อเชื่อม SQLite, GetAll และ GetSummary
- คนที่ 2 • feature/upload — ฉันดูแล UploadForm และ ImageProcessor เพิ่ม ROI และภาพก่อนหลัง ตั้ง ProcessedImagePath หลังเขียน PNG สำเร็จ แล้วเรียก Go(Page::Analyze)
- คนที่ 3 • feature/analyze — ฉันดูแล AnalyzeForm และ OcrService รับ imagePath ที่อาจว่าง อ่าน tha+eng แสดงข้อความดิบและให้ตรวจแก้ พัฒนา ReceiptClassifier ตั้ง SelectedCategory ให้ผู้ใช้แก้ได้ แล้วเรียก RequestSave(data) เมื่อยืนยัน โดยไม่เขียนฐานข้อมูลเอง

## ส่งมอบใน Pull Request

ระบุ branch, ไฟล์ที่แก้, dependency และเวอร์ชันที่ต้องเพิ่ม, วิธีทดสอบ, ผลจริง, ส่วนที่ยังไม่ได้ทดสอบ และจุดที่ต้องให้เพื่อนช่วยเชื่อม ดูรายละเอียดที่ [ข้อตกลงกลาง](TEAM_GUIDE.md)
