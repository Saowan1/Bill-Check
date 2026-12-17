using System;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.ComponentModel;
using System.Windows.Forms;
using ReceiptOCR;

class Check {
    static void Draw(string path, bool kPlus, bool below, bool ambiguous) {
        using (var bmp = new Bitmap(1100, 750))
        using (var g = Graphics.FromImage(bmp))
        using (var font = new Font("Leelawadee UI", 52, GraphicsUnit.Pixel)) {
            g.Clear(Color.White);
            Action<string,int,int> print = (str,x,y) => g.DrawString(str,font,Brushes.Black,x,y);
            if (kPlus) {
                var rows = new [] {"ชำระเงินสำเร็จ K+", "14 ธ.ค. 69 23:11 น.", "ธ.กสิกรไทย",
                    "1 xxx-x-x0000-x", "J] MAJOR CINEPLEX", "GROUP PCL.", "จำนวน:", "20.00 บาท [ต[ต]", "ค่าธรรมเนียม: 0.00 บาท"};
                for (int i = 0; i < rows.Length; i++) print(rows[i],64,15+i*76);
            } else {
                print("Store",64,30); print("Lotus Cafe",430,30);
                print("Date",64,122); print("2026-12-16",below ? 64 : 430,below ? 182 : 122);
                print("Coffee",64,265); print("1",430,265);
                print("จำนวนเงิน",64,360);
                print("20.00",below ? 100 : 430,below ? 430 : 360);
                if (ambiguous) print("จำนวนเงิน 30.00",64,520);
                print("Cash 100.00",64,650);
            }
            bmp.Save(path);
        }
    }
    static void VerifySlipStatus(string label, OcrResult result, SlipClassification expected) {
        if (result.SlipStatus != expected)
            throw new Exception(label + ": expected " + expected + " but got " + result.SlipStatus);
        Console.WriteLine(label + " => " + result.SlipStatus);
    }

    static void VerifySlipClassification() {
        string transfer = "โอนเงินสําเร็จ\nธ.กสิกรไทย\nผู้รับ: ร้านตัวอย่าง\nวันที่ 15 ธ.ค. 2569\nจำนวนเงิน 100.00 บาท";
        var complete = OcrService.Parse(transfer);
        var partial = OcrService.Parse(transfer.Replace("ผู้รับ: ร้านตัวอย่าง\n", ""));
        var receipt = OcrService.Parse("Store: Test Cafe\nDate: 2026-12-15\nGrand Total 100.00\nชำระผ่าน SCB");
        VerifySlipStatus("Complete bank transfer", complete, SlipClassification.LikelySlip);
        VerifySlipStatus("Missing recipient", partial, SlipClassification.NeedsReview);
        VerifySlipStatus("Missing amount", OcrService.Parse(transfer.Replace("100.00 บาท", "")), SlipClassification.NeedsReview);
        VerifySlipStatus("Ambiguous amount", OcrService.Parse(transfer + "\nยอดโอน 200.00 บาท"), SlipClassification.NeedsReview);
        VerifySlipStatus("Zero amount", OcrService.Parse(transfer.Replace("100.00", "0.00")), SlipClassification.NeedsReview);
        VerifySlipStatus("Bank name alone", OcrService.Parse("SCB"), SlipClassification.NotSlip);
        VerifySlipStatus("Amount alone", OcrService.Parse("100.00 บาท"), SlipClassification.NotSlip);
        VerifySlipStatus("Retail receipt with bank footer", receipt, SlipClassification.NotSlip);
        foreach (var title in new [] {"รายการเดินบัญชี SCB", "บัตรประจำตัวประชาชน", "สมุดบัญชี", "โอนเงินไม่สำเร็จ"})
            VerifySlipStatus(title, OcrService.Parse(title + "\n" + transfer), SlipClassification.NotSlip);
        VerifySlipStatus("Empty OCR", OcrService.Parse(""), SlipClassification.NotSlip);
        VerifyAnalyzeStatus(complete, "น่าจะเป็นสลิป");
        VerifyAnalyzeStatus(partial, "อาจเป็นสลิป ต้องตรวจ");
        VerifyAnalyzeStatus(receipt, "ไม่เข้าเกณฑ์สลิปโอนเงินหรือจ่ายบิล");
    }

    static void VerifyAnalyzeStatus(OcrResult result, string expected) {
        using (var form = new AnalyzeForm(null)) {
            var flags = BindingFlags.Instance | BindingFlags.NonPublic;
            var worker = new BackgroundWorker();
            var completed = new RunWorkerCompletedEventArgs(result, null, false);
            form.GetType().GetMethod("ApplyOcr", flags).Invoke(form, new object[] { worker, completed });
            var label = (Label)form.GetType().GetField("slipStatus", flags).GetValue(form);
            var confirm = (Button)form.GetType().GetField("confirm", flags).GetValue(form);
            var store = (TextBox)form.GetType().GetField("store", flags).GetValue(form);
            var total = (TextBox)form.GetType().GetField("total", flags).GetValue(form);
            if (label.Text != expected || !confirm.Enabled ||
                store.Text != (result.StoreName ?? "") ||
                total.Text != (result.Total.HasValue ? result.Total.Value.ToString("0.00",
                    System.Globalization.CultureInfo.InvariantCulture) : ""))
                throw new Exception("Analyze status changed the review flow: " + label.Text);
            Console.WriteLine("Analyze: " + label.Text);
        }
    }

    static void VerifyBillPayment() {
        const string raw = "| & เมนู 14-4\n. * จ่ายบิลสําเร็จ       rey\nC00000000000000000000 tee.\n๐ จาก\n"
            + "ผู้โอนสมมติ\nกรุงไทย\nXXX-X-XX000-0\nไปยัง\n๒       SCB มณี SHOP (ร้านไก่ทอดตัวอย่าง)\n"
            + "(000000000000000)\nรหัสร้านค้า 000000000000000\nรหัสอ้างอิงร้านค้า SCB\n"
            + "จํานวนเงิน     30.00 บาท\nค่าธรรมเนียม     0.00 บาท\nวันที่ทํารายการ     16 ธ.ค. 2569 - 11:26";
        var bill = OcrService.Parse(raw);
        VerifySlipStatus("Bill payment", bill, SlipClassification.LikelySlip);
        if (bill.StoreName != "SCB มณี SHOP (ร้านไก่ทอดตัวอย่าง)" ||
            bill.PurchaseDate != new DateTime(2026,12,16) || bill.Total != 30m || bill.RawText != raw)
            throw new Exception("Bill payment fields: " + bill.StoreName + " / " + bill.PurchaseDate + " / " + bill.Total);
        var feeOnly = OcrService.Parse(raw.Replace("จํานวนเงิน     30.00 บาท\n", ""));
        if (feeOnly.Total.HasValue) throw new Exception("Fee treated as payment");
        var conflict = OcrService.Parse(raw + "\nจํานวนเงิน 40.00 บาท");
        if (conflict.Total.HasValue) throw new Exception("Conflicting bill payment amounts");
        var unrelated = OcrService.Parse(raw.Replace("จ่ายบิลสําเร็จ", "เอกสารทั่วไป"));
        if (unrelated.StoreName != null || unrelated.Total.HasValue)
            throw new Exception("Unrelated document mistaken for a bill payment");
        Console.WriteLine("Bill payment: " + bill.StoreName + " / " + bill.PurchaseDate + " / " + bill.Total);
    }

    static void VerifyScbRecipient() {
        const string date = "17 ธ.ค. 2569 - 13:35";
        const string sender = "จาก                       @ ผู้โอนทดสอบ";
        const string destination = "ไปยัง                     0 นาย ผู้รับตัวอย่าง";
        const string footer = "ผู้รับเงินสามารถสแกนคิวอาร์โค้ดนี้เพื่อ eae\nตรวจสอบสถานะการโอนเงิน";
        string raw = "@ โอนเงินสําเร็จ\n" + date + "\nรหัสอ้างอิง: DEMO123\n"
            + sender + "\nXXX-XXX000-0\n" + destination + "\nXXX-XXXX-0000\nจํานวนเงิน 1.00\n" + footer;
        var parsed = OcrService.Parse(raw);
        if (parsed.StoreName != "นาย ผู้รับตัวอย่าง" || parsed.PurchaseDate != new DateTime(2026, 12, 17) ||
            parsed.Total != 1m || parsed.RawText != raw)
            throw new Exception("SCB fields: " + parsed.StoreName + " / " + parsed.PurchaseDate + " / " + parsed.Total);
        Console.WriteLine("SCB destination: " + parsed.StoreName + " / " +
            parsed.PurchaseDate.Value.ToString("yyyy-MM-dd", System.Globalization.CultureInfo.InvariantCulture) + " / " + parsed.Total);

        var missing = OcrService.Parse(raw.Replace(destination, "ไปยัง").Replace(footer,
            "ผู้รับ เงิน สามารถสแกนคิวอาร์โค้ดนี้เพื่อ eae\nตรวจสอบสถานะการโอนเงิน"));
        if (missing.StoreName != null || missing.PurchaseDate != parsed.PurchaseDate || missing.Total != parsed.Total)
            throw new Exception("SCB QR instructions or account used as recipient: " + missing.StoreName);
        if (OcrService.Parse(raw.Replace(sender, "ข้อความทั่วไป")).StoreName != null ||
            OcrService.Parse(raw.Replace("@ โอนเงินสําเร็จ", "ข้อความทั่วไป")).StoreName != null)
            throw new Exception("SCB destination used without completed-transfer sender context");
        var nameStartingWithSamart = OcrService.Parse(raw.Replace(destination, "ผู้รับเงิน: สามารถ ทดสอบ"));
        if (nameStartingWithSamart.StoreName != "สามารถ ทดสอบ")
            throw new Exception("Real recipient beginning with สามารถ was rejected");
        Console.WriteLine("SCB Parse: missing name stays blank, QR footer ignored, real recipient remains valid");
    }

    static void VerifyScbRecipientFromImage(bool hasRecipient) {
        string path = Path.Combine(Path.GetTempPath(), "scb-layout-" + Guid.NewGuid() + ".png");
        try {
            using (var bmp = new Bitmap(1060, 840))
            using (var g = Graphics.FromImage(bmp))
            using (var font = new Font("Leelawadee UI", 42, GraphicsUnit.Pixel)) {
                g.Clear(Color.White);
                var rows = new [] { "@ โอนเงินสำเร็จ", "17 ธ.ค. 2569 - 13:35", "รหัสอ้างอิง: DEMO123",
                    "จาก: ผู้โอนทดสอบ", "XXX-XXX000-0", hasRecipient ? "ไปยัง: ร้านตัวอย่าง" : "ไปยัง:",
                    "XXX-XXXX-0000", "จำนวนเงิน 1.00 บาท",
                    "ผู้รับ เงิน สามารถสแกนคิวอาร์โค้ดนี้เพื่อ", "ตรวจสอบสถานะการโอนเงิน" };
                for (int i = 0; i < rows.Length; i++)
                    g.DrawString(rows[i], font, Brushes.Black, 28, 15 + 76 * i);
                bmp.Save(path);
            }
            var result = OcrService.ReadPng(path);
            if (result.StoreName != (hasRecipient ? "ร้านตัวอย่าง" : null) ||
                result.PurchaseDate != new DateTime(2026, 12, 17) || result.Total != 1m ||
                !System.Text.RegularExpressions.Regex.IsMatch(result.RawText, @"QR|สแกน|คิวอาร์"))
                throw new Exception("SCB image fields: " + result.StoreName + " / " + result.PurchaseDate + " / " +
                    result.Total + Environment.NewLine + result.RawText);
            Console.WriteLine("SCB OCR image: recipient " + (hasRecipient ? result.StoreName : "blank") +
                ", QR instructions present, date and amount preserved");
        } finally { File.Delete(path); }
    }

    static void VerifyMakeSlip(bool conflict, bool omitAmount, bool senderOnly = false, bool separateSenderLabel = false) {
        string path = Path.Combine(Path.GetTempPath(), "make-layout-" + Guid.NewGuid() + ".png");
        try {
            using (var bmp = new Bitmap(940, 1040))
            using (var g = Graphics.FromImage(bmp))
            using (var font = new Font("Leelawadee UI", 50, GraphicsUnit.Pixel)) {
                g.Clear(Color.AliceBlue);
                Action<string,int,int> print = (str,x,y) => g.DrawString(str,font,Brushes.Black,x,y);
                print("โอนเงินสำเร็จ",55,55); print("make",720,55);
                print("15 ธ.ค. 2569 21:43",55,128);
                if (senderOnly) {
                    if (separateSenderLabel) {
                        print("ผู้โอน",80,382);
                        print("สมชาย ทดสอบ",80,460);
                    } else {
                        print("ผู้โอน สมชาย ทดสอบ",80,460);
                    }
                } else {
                    print("ผู้รับทดสอบ",120,328);
                }
                print("xxx-x-x0000-x",120,senderOnly ? 525 : 398);
                print("งานวน",55,620); // Reproduces the misread amount label.
                if (!omitAmount) print("100.00 uw",55,690);
                if (conflict) print("200.00 un",55,762);
                print("ค่าธรรมเนียม",55,845);
                print("0.00 บาท",55,917);
                bmp.Save(path);
            }
            var result = OcrService.ReadPng(path);
            if (senderOnly && !string.IsNullOrWhiteSpace(result.StoreName))
                throw new Exception("MAKE used the sender as recipient");
            if (conflict || omitAmount) {
                if (result.Total.HasValue) throw new Exception("MAKE guessed an ambiguous or missing payment: " + result.Total);
            } else if (result.Total != 100m || OcrService.Parse(result.RawText).Total.HasValue) {
                throw new Exception("MAKE layout recovery did not get 100.00 from the noisy row: " + result.Total +
                    Environment.NewLine + result.RawText);
            }
            Console.WriteLine("MAKE conflict=" + conflict + " missing=" + omitAmount + " senderOnly=" + senderOnly + " total=" + result.Total);
        } finally { File.Delete(path); }
    }

    [STAThread]
    static int Main(string[] args) {
        if (args.Length >= 1 && args.Length <= 3) {
            // Optional local test with a PNG of the MAKE slip. Do not add personal slips to Git.
            var receipt = OcrService.ReadPng(args[0]);
            Console.WriteLine("Local MAKE total=" + receipt.Total + " date=" + receipt.PurchaseDate + " hasRecipient=" + !string.IsNullOrWhiteSpace(receipt.StoreName));
            VerifySlipStatus("Local MAKE", receipt, SlipClassification.LikelySlip);
            var expectedTotal = args.Length == 3 ? decimal.Parse(args[2], System.Globalization.CultureInfo.InvariantCulture) : 100m;
            if (receipt.Total != expectedTotal) return 1;
            if (args.Length >= 2) {
                bool nameMatches = args[1] == "--check-fields" ? !string.IsNullOrWhiteSpace(receipt.StoreName) : receipt.StoreName != null && receipt.StoreName.Replace("\u0E4D\u0E32", "\u0E33") == args[1];
                bool dateMatches = receipt.PurchaseDate == new DateTime(2026,12,15);
                Console.WriteLine("Name matched=" + nameMatches + " date=" + receipt.PurchaseDate);
                if (!nameMatches || !dateMatches) return 1;
            }
            return 0;
        }
        VerifySlipClassification();
        VerifyBillPayment();
        VerifyScbRecipient();
        VerifyScbRecipientFromImage(true);
        VerifyScbRecipientFromImage(false);
        VerifyMakeSlip(false, false);
        VerifyMakeSlip(true, false);
        VerifyMakeSlip(false, true);
        VerifyMakeSlip(false, false, true);
        VerifyMakeSlip(false, false, true, true);
        foreach (var test in new [] {"right", "below", "K+", "ambiguous"}) {
            string path = Path.Combine(Path.GetTempPath(), "layout-" + Guid.NewGuid() + ".png");
            try {
                Draw(path,test == "K+",test == "below",test == "ambiguous");
                var r = OcrService.ReadPng(path);
                var legacy = OcrService.Parse(r.RawText);
                VerifySlipStatus(test, r, test == "K+" ? SlipClassification.LikelySlip : SlipClassification.NotSlip);
                Console.WriteLine(test + ": raw-only " + legacy.StoreName + " / " + legacy.PurchaseDate + " / " + legacy.Total);
                Console.WriteLine("    layout " + r.StoreName + " / " + r.PurchaseDate + " / " + r.Total);
                if (test == "ambiguous" && r.Total.HasValue) throw new Exception("picked a conflicting amount");
                if ((test == "right" || test == "below") && legacy.Total.HasValue) throw new Exception("fixture did not exercise layout amount");
                if ((test == "right" || test == "below") &&
                    (r.StoreName != "Lotus Cafe" || r.PurchaseDate != new DateTime(2026,12,16) || r.Total != 20m))
                    throw new Exception("generic fields missing");
                if (test == "K+" && (r.StoreName != "MAJOR CINEPLEX GROUP PCL." ||
                    r.PurchaseDate != new DateTime(2026,12,14) || r.Total != 20m))
                    throw new Exception("K+ regression");
            } finally { File.Delete(path); }
        }
        return 0;
    }
}
