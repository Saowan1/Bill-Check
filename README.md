# Bill Check | Receipt OCR

## ก่อนเริ่มงาน

ก่อนลงมือเปลี่ยนงาน ให้ AI อ่าน [WORK_CARD.md](WORK_CARD.md) ตรวจข้อมูลแบบอ่านอย่างเดียว แล้วแสดง Work Card ที่กรอกครบในแชตให้เจ้าของงานอ่านและหยุดรอยืนยัน ห้ามแก้ไฟล์หรือรันคำสั่งที่เปลี่ยนสถานะก่อนยืนยัน หากขยายขอบเขตให้เสนอฉบับแก้ไขและรอยืนยันใหม่

## แนวทางใช้งาน

อ่าน [DATA_CONTRACT.md](DATA_CONTRACT.md) ก่อนแก้ฟอร์ม ตรวจชื่อ event ชนิดข้อมูล และ ID หมวดกับโค้ดกลางก่อนส่งงาน

โปรเจกต์ฝึก Machine Vision สำหรับ Windows ใช้ C++/CLI Windows Forms และ OpenCV เปิด [ข้อตกลงทีม](TEAM_GUIDE.md) และ [Prompt สำหรับ AI](ReceiptOCR_AI_Guide.md) ก่อนเริ่มงาน

**สถานะต้นแบบ** มี Sidebar สี่หน้า เลือก JPG/PNG และส่งภาพเต็มไปแสดงที่ Analyze ได้ในโค้ด ยังต้องทดสอบการรันบนเครื่องทีม เลือกหมวดเองได้ทั้ง 10 ประเภท ชั้นจัดเก็บ SQLite พร้อมทดสอบแล้ว งาน ROI, OCR, การจำแนกอัตโนมัติ ปุ่มบันทึก และหน้าสรุปข้อมูลยังอยู่ระหว่างพัฒนา ไม่ต้องติดตั้ง Tesseract หรือ SQLite เพื่อ build รุ่นนี้

## 1. ติดตั้งบน Windows x64

1. ติดตั้ง Git for Windows และ Visual Studio Community รุ่น 18 ผ่าน Visual Studio Installer เลือก Desktop development with C++ และตรวจ Individual components ให้มี MSVC v145 x64/x86, C++/CLI support สำหรับ v145, Windows 10 หรือ 11 SDK และ .NET Framework 4.8 SDK กับ Targeting Pack
2. แตก OpenCV 5.1.0 สำหรับ Windows ให้โฟลเดอร์ build อยู่ที่ C:\opencv\build หรือตั้งตัวแปรสภาพแวดล้อมผู้ใช้ OpenCVRoot ให้ชี้ไปยังโฟลเดอร์ build ของเครื่องตน แล้วเปิด Visual Studio ใหม่
3. ใต้โฟลเดอร์นั้นต้องมี include\opencv2\core.hpp, x64\vc16\lib\opencv_world510.lib และ x64\vc16\bin\opencv_world510.dll โปรเจกต์คัดลอก DLL ตอน build ให้อัตโนมัติ

## 2. รับโปรเจกต์และแยกงาน

หากเป็น private ให้รับคำเชิญ GitHub ก่อน clone เปิด PowerShell ในโฟลเดอร์ที่จะเก็บงาน สำหรับคนที่มี repository นี้แล้วให้ข้าม clone และเปิด terminal ในโฟลเดอร์เดิม

```powershell
git clone https://github.com/Saowan1/Bill-Check.git
cd Bill-Check
git switch main
git pull --ff-only origin main
```

ทีมมี branch บน GitHub แล้ว หลัง clone ให้เลือก **เพียงหนึ่งคำสั่ง** ตามหน้าที่ Git จะติดตาม branch บน origin ให้อัตโนมัติเมื่อมี remote เดียว

| คน | คำสั่ง |
|---|---|
| 1 | `git switch feature/home` |
| 2 | `git switch feature/upload` |
| 3 | `git switch feature/analyze` |

หากหา branch ไม่พบให้ใช้ git fetch origin แล้วลองอีกครั้ง ตรวจด้วย git status -sb ก่อนแก้ไฟล์

## 3. เปิดและทดสอบ

เปิด ReceiptOCR.sln เลือก Release | x64 กด Ctrl+Shift+B แล้ว Ctrl+F5 หรือใช้ Developer PowerShell for Visual Studio ในโฟลเดอร์โปรเจกต์

```powershell
msbuild ReceiptOCR.sln /p:Configuration=Release /p:Platform=x64
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
$p = Start-Process .\x64\Release\ReceiptOCR.exe -ArgumentList '--test' -PassThru
if (!$p.WaitForExit(60000)) { throw 'Test timeout' }
if ($p.ExitCode -ne 0) { throw "Test failed $($p.ExitCode)" }
```

โหมดทดสอบเรียก OpenCV แปลงภาพจำลองเป็นสีเทา เปิดหน้าต่างโปร่งใส กด Sidebar ครบ 4 หน้า โหลด PNG จำลองแทนการเลือกผ่านกล่องไฟล์ แล้วกดปุ่มไปหน้าวิเคราะห์ ส่งภาพ พร้อมข้อมูลร้าน สินค้า ยอดเงินและหมวดที่แก้เองผ่าน SaveRequested ไปยังตัวรับจำลอง ตรวจการส่งซ้ำและทดสอบ SQLite ในโฟลเดอร์ชั่วคราวที่ลบหลังจบการทดสอบ หากเกิด managed exception ให้ดู test-error.log ในโฟลเดอร์ที่รัน ทดสอบมือเพิ่มโดยเปิด Analyze ก่อนเลือกรูป เลือกรูปที่ Upload กดไปหน้าวิเคราะห์ ตรวจภาพ กดย้อนกลับ เลือกรูปใหม่ แล้วสลับ Home และ History ตรวจว่า Sidebar ยังอยู่

หากพบ MSB8020 ตรวจ toolset v145 ถ้าหา System.Windows.Forms ไม่เจอให้ตรวจ C++/CLI และ Targeting Pack ถ้าหา opencv_world510 ไม่เจอให้ตรวจ OpenCVRoot และโครงสร้างข้อ 1 ก่อนแก้ project

## 4. ส่งงาน

ตัวอย่างคนที่ 2 เปลี่ยนชื่อไฟล์ให้ตรงงาน หลีกเลี่ยงการเพิ่มไฟล์ทั้งหมดโดยไม่ตรวจ

```powershell
git status -sb
git add UploadForm.h ImageProcessor.h ImageProcessor.cpp
git diff --cached
git commit -m "Add receipt ROI selection"
git push -u origin HEAD
```

บน GitHub เปิด Pull Request เลือก base เป็น main และ compare เป็น branch ตนเอง ระบุวิธีทดสอบ ผลจริง และข้อจำกัด ให้คนที่ 1 ตรวจและรวมทีละส่วน ห้ามส่ง .vs, x64, ไฟล์ .user, ฐานข้อมูล หรือภาพส่วนตัว

## ฐานข้อมูลบนเครื่อง (WC-003)

โปรเจกต์ใช้ winsqlite3.dll ที่มากับ Windows 10/11 และ winsqlite3.lib จาก Windows SDK หากหา winsqlite/winsqlite3.h ไม่เจอ ให้ตรวจ Windows SDK ใน Visual Studio Installer

เมื่อเปิดตามปกติ MainForm สร้าง %LOCALAPPDATA%\ReceiptOCR\receipts.db และโฟลเดอร์ images อัตโนมัติ เก็บภาพ PNG ที่ใช้วิเคราะห์และข้อความ OCR เป็นข้อมูลในเครื่อง ไม่ได้เข้ารหัสแยก หากต้องสำรองให้ปิดโปรแกรมและคัดลอกทั้งโฟลเดอร์ ห้ามส่งขึ้น Git

โหมด --test ใช้ฐานข้อมูลใหม่ใน Temp ตรวจการบันทึกและอ่านกลับ ชื่อไทยและอัญประกาศ ยอดสตางค์ การค้นหา การแก้ไขและย้อนกลับเมื่อข้อมูลผิดพลาด การลบสำเนาภาพ และยอดแยกตามเดือนและประเภท ดู API ใน [DATA_CONTRACT.md](DATA_CONTRACT.md)
