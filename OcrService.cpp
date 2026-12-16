#include "OcrService.h"
#include <Windows.h>
#include <vcclr.h>
#include <vector>

using namespace Microsoft::Win32::SafeHandles;
using namespace System;
using namespace System::ComponentModel;
using namespace System::Globalization;
using namespace System::IO;
using namespace System::Text;
using namespace System::Text::RegularExpressions;

namespace ReceiptOCR {
    namespace {
#pragma managed(push, off)
        DWORD Launch(const wchar_t* engine, wchar_t* command, const wchar_t* appDir,
            HANDLE input, HANDLE output, HANDLE errors, PROCESS_INFORMATION* child) {
            STARTUPINFOEXW startup = {};
            startup.StartupInfo.cb = sizeof(startup);
            startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
            startup.StartupInfo.hStdInput = input;
            startup.StartupInfo.hStdOutput = output;
            startup.StartupInfo.hStdError = errors;
            HANDLE handles[] = { input, output, errors };
            SIZE_T size = 0;
            ::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
            std::vector<unsigned char> buffer(size);
            startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
            if (!::InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size))
                return ::GetLastError();
            DWORD error = ERROR_SUCCESS;
            if (!::UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                    handles, sizeof(handles), nullptr, nullptr) ||
                !::CreateProcessW(engine, command, nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,
                    nullptr, appDir, &startup.StartupInfo, child))
                error = ::GetLastError();
            ::DeleteProcThreadAttributeList(startup.lpAttributeList);
            return error;
        }
#pragma managed(pop)

        void CheckWin32(BOOL success) {
            if (!success) throw gcnew Win32Exception(::GetLastError());
        }

        StreamReader^ OpenOutputPipe(SafeFileHandle^% childEnd, SECURITY_ATTRIBUTES* attributes) {
            HANDLE readEnd, writeEnd;
            CheckWin32(::CreatePipe(&readEnd, &writeEnd, attributes, 0));
            auto parentEnd = gcnew SafeFileHandle(IntPtr(readEnd), true);
            childEnd = gcnew SafeFileHandle(IntPtr(writeEnd), true);
            try {
                CheckWin32(::SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0));
                return gcnew StreamReader(gcnew FileStream(parentEnd, FileAccess::Read), Encoding::UTF8);
            } catch (...) {
                delete parentEnd;
                throw;
            }
        }

        String^ RunTesseract(String^ executable, String^ appDir, String^ imagePath) {
            pin_ptr<const wchar_t> inputPath = PtrToStringChars(imagePath);
            pin_ptr<const wchar_t> appPath = PtrToStringChars(appDir);
            pin_ptr<const wchar_t> enginePath = PtrToStringChars(executable);
            String^ arguments = "\"" + executable + "\" stdin stdout --tessdata-dir tessdata -l tha+eng --psm 6";
            pin_ptr<const wchar_t> argumentChars = PtrToStringChars(arguments);
            const wchar_t* first = argumentChars;
            std::vector<wchar_t> commandLine(first, first + arguments->Length + 1);

            // Pass the PNG handle directly. The .NET Framework Process API can prepend
            // the console encoding's BOM to redirected stdin, which corrupts the PNG.
            SECURITY_ATTRIBUTES inherit = { sizeof(inherit), nullptr, TRUE };
            HANDLE inputFile = ::CreateFileW(inputPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                &inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            CheckWin32(inputFile != INVALID_HANDLE_VALUE);
            SafeFileHandle input(IntPtr(inputFile), true);
            SafeFileHandle^ outputWriter = nullptr;
            SafeFileHandle^ errorWriter = nullptr;
            StreamReader^ output = nullptr;
            StreamReader^ errors = nullptr;
            PROCESS_INFORMATION child = {};
            try {
                output = OpenOutputPipe(outputWriter, &inherit);
                errors = OpenOutputPipe(errorWriter, &inherit);
                DWORD launchError = Launch(enginePath, commandLine.data(), appPath, inputFile,
                    outputWriter->DangerousGetHandle().ToPointer(), errorWriter->DangerousGetHandle().ToPointer(), &child);
                if (launchError != ERROR_SUCCESS)
                    throw gcnew InvalidOperationException("เปิด Tesseract ไม่สำเร็จ", gcnew Win32Exception(launchError));
                input.Close();
                outputWriter->Close();
                errorWriter->Close();

                auto text = output->ReadToEndAsync();
                auto diagnostics = errors->ReadToEndAsync();
                DWORD wait = ::WaitForSingleObject(child.hProcess, 20000);
                if (wait == WAIT_TIMEOUT) throw gcnew TimeoutException("OCR ใช้เวลานานเกินกำหนด");
                CheckWin32(wait == WAIT_OBJECT_0);
                DWORD exitCode;
                CheckWin32(::GetExitCodeProcess(child.hProcess, &exitCode));
                if (exitCode != 0 || diagnostics->Result->Contains("Failed loading language"))
                    throw gcnew InvalidOperationException("Tesseract อ่านภาพไม่สำเร็จ กรุณาตรวจชุดโปรแกรมและโมเดล OCR");
                return text->Result;
            } finally {
                if (child.hProcess) {
                    if (::WaitForSingleObject(child.hProcess, 0) == WAIT_TIMEOUT)
                        ::TerminateProcess(child.hProcess, 1);
                    ::CloseHandle(child.hProcess);
                    ::CloseHandle(child.hThread);
                }
                delete outputWriter;
                delete errorWriter;
                delete output;
                delete errors;
            }
        }

        String^ NormalizeForParsing(String^ text) {
            for (int digit = 0; digit < 10; ++digit)
                text = text->Replace((wchar_t)(L'๐' + digit), (wchar_t)(L'0' + digit));
            // Tesseract can emit sara am as nikhahit followed by sara aa.
            return text->Replace("\u0E4D\u0E32", "\u0E33");
        }

        bool TryAmount(String^ text, Decimal% amount) {
            auto match = Regex::Match(text,
                "^\\s*(?:฿\\s*)?([0-9]{1,3}(?:,[0-9]{3})+|[0-9]+)(?:([.][0-9]{1,2}))?\\s*(?:บาท|THB)?\\s*$",
                RegexOptions::IgnoreCase | RegexOptions::CultureInvariant);
            return match->Success && Decimal::TryParse(match->Groups[1]->Value + match->Groups[2]->Value,
                NumberStyles::AllowThousands | NumberStyles::AllowDecimalPoint, CultureInfo::InvariantCulture, amount);
        }

        bool TryReceiptDate(String^ text, DateTime% date) {
            auto match = Regex::Match(text,
                "^(?:(?<year>[0-9]{4})-(?<month>[0-9]{1,2})-(?<day>[0-9]{1,2})|"
                "(?<day>[0-9]{1,2})[/.\\-](?<month>[0-9]{1,2})[/.\\-](?<year>[0-9]{4}))"
                "(?:[ T]+[0-9]{1,2}:[0-9]{2}(?::[0-9]{2})?)?$");
            String^ month;
            if (match->Success) {
                month = match->Groups["month"]->Value->PadLeft(2, L'0');
            } else {
                match = Regex::Match(text,
                    "^(?<day>[0-9]{1,2})\\s+(?<thaiMonth>[ก-ฮ][ิี]?\\s*\\.?\\s*[ก-ฮ]\\.?)\\s+"
                    "(?:(?:พ\\.?\\s*ศ\\.?)\\s*)?(?<year>[0-9]{4}|[0-9]{2})"
                    "(?:\\s+(?:[01]?[0-9]|2[0-3]):[0-5][0-9](?::[0-5][0-9])?\\s*(?:น\\.?)?)?$");
                if (!match->Success) return false;
                array<String^>^ months = {"มค", "กพ", "มีค", "เมย", "พค", "มิย", "กค", "สค", "กย", "ตค", "พย", "ธค"};
                String^ abbreviation = Regex::Replace(match->Groups["thaiMonth"]->Value, "[.\\s]", "");
                int monthNumber = Array::IndexOf<String^>(months, abbreviation) + 1;
                if (monthNumber == 0) return false;
                month = monthNumber.ToString("D2", CultureInfo::InvariantCulture);
            }

            int year = Int32::Parse(match->Groups["year"]->Value, CultureInfo::InvariantCulture);
            // A two-digit year after a Thai month abbreviation denotes 25xx B.E.
            if (match->Groups["year"]->Value->Length == 2) year += 2500;
            if (year >= 2400 && year <= 2699) year -= 543;
            String^ iso = year.ToString("D4", CultureInfo::InvariantCulture) + "-" + month + "-" +
                match->Groups["day"]->Value->PadLeft(2, L'0');
            return DateTime::TryParseExact(iso, "yyyy-MM-dd", CultureInfo::InvariantCulture,
                DateTimeStyles::AssumeLocal, date);
        }

        bool IsRecipientNameLine(String^ line, Regex^ slipField) {
            String^ normalized = NormalizeForParsing(line);
            DateTime parsedDate;
            Decimal parsedAmount;
            return !slipField->IsMatch(normalized) && !TryReceiptDate(normalized, parsedDate) &&
                !TryAmount(normalized, parsedAmount) &&
                Regex::IsMatch(line, "[\\p{L}]") &&
                Regex::IsMatch(line, "^[\\p{L}\\p{M}\\p{N} .'’&(),-]+$") &&
                !Regex::IsMatch(normalized, "[0-9]{4,}|[xX]{2,}\\s*[-0-9]");
        }

        String^ ReadRecipient(array<String^>^ lines, int nextLine, String^ inlineName, Regex^ slipField,
            Regex^ leadingNoise = nullptr) {
            String^ name = inlineName->Trim();
            if (name->Length == 0 && nextLine < lines->Length) name = lines[nextLine++]->Trim();
            if (leadingNoise) name = leadingNoise->Replace(name, "", 1);
            if (!IsRecipientNameLine(name, slipField)) return nullptr;

            // Join consecutive name lines until the next section or account details.
            auto fullName = gcnew StringBuilder(name);
            for (; nextLine < lines->Length; ++nextLine) {
                String^ continuation = lines[nextLine]->Trim();
                if (!IsRecipientNameLine(continuation, slipField)) break;
                fullName->Append(" ")->Append(continuation);
            }
            return Regex::Replace(fullName->ToString(), "\\s+", " ");
        }
    }

    OcrResult^ OcrService::ReadPng(String^ imagePath) {
        if (!String::Equals(Path::GetExtension(imagePath), ".png", StringComparison::OrdinalIgnoreCase))
            throw gcnew ArgumentException("OCR รองรับเฉพาะ PNG ที่ได้รับจากหน้าเพิ่มใบเสร็จ");

        String^ appDir = AppDomain::CurrentDomain->BaseDirectory;
        String^ executable = Environment::GetEnvironmentVariable("TESSERACT_EXE");
        if (String::IsNullOrWhiteSpace(executable)) executable = Path::Combine(appDir, "tesseract.exe");
        if (!File::Exists(executable))
            throw gcnew InvalidOperationException("ไม่พบ tesseract.exe ให้ตั้งค่า TESSERACT_EXE หรือวางโปรแกรม OCR ข้าง Bill Check");
        String^ models = Path::Combine(appDir, "tessdata");
        if (!File::Exists(Path::Combine(models, "tha.traineddata")) ||
            !File::Exists(Path::Combine(models, "eng.traineddata")))
            throw gcnew InvalidOperationException("ต้องมี tha.traineddata และ eng.traineddata ใน tessdata ข้าง ReceiptOCR.exe");

        return Parse(RunTesseract(Path::GetFullPath(executable), appDir, imagePath));
    }

    OcrResult^ OcrService::Parse(String^ rawText) {
        auto result = gcnew OcrResult();
        result->RawText = rawText == nullptr ? String::Empty : rawText;
        auto lines = result->RawText->Split(gcnew array<wchar_t>{L'\r', L'\n', L'\f'},
            StringSplitOptions::RemoveEmptyEntries);
        auto options = RegexOptions::IgnoreCase | RegexOptions::CultureInvariant;
        Regex storeLabel("^(?:ชื่อร้าน(?:ค้า)?|ร้านค้า|store(?: name)?|merchant(?: name)?)\\s*[:：]\\s*(.+)$", options);
        Regex dateLabel("^(?:วันที่(?:ทำรายการ|โอน|ซื้อ)?|วัน/เดือน/ปี|(?:purchase |receipt )?date)\\s*[:：]?\\s*", options);
        Regex netLabel("^(?:ยอด\\s*(?:รวม\\s*)?สุทธิ|รวม\\s*สุทธิ|ยอดชำระ|จำนวนเงินที่ต้องชำระ|grand total|net total|amount due|total due)\\s*[:：]?\\s*", options);
        Regex totalLabel("^(?:ยอดรวม(?:ทั้งสิ้น|เงิน)?|รวม(?:เป็นเงิน|เงิน|ทั้งสิ้น)?|total(?: amount)?)\\s*[:：]?\\s*", options);
        Regex recipientLabel("^ผู้\\s*รับ(?:\\s*(?:เงิน|โอน))?(?:\\s*[:：]\\s*|\\s+|$)(?<name>.*)$", options);
        Regex slipHeading("^(?:ผู้\\s*รับ(?:\\s*(?:เงิน|โอน))?|ผู้\\s*โอน(?:\\s*เงิน)?)(?=\\s|[:：]|$)|"
            "^(?:สลิปโอนเงิน|โอนเงินสำเร็จ|โอนสำเร็จ)", options);
        Regex transferAmount("^(?:จำนวน(?:\\s*เงิน(?:\\s*โอน)?)?|ยอด\\s*โอน)(?=\\s|[:：฿0-9]|$)\\s*[:：]?\\s*", options);
        String^ bankPattern = "^(?:ธนาคาร\\s*[ก-ฮ]|ธ\\s*\\.\\s*(?:กสิกรไทย|ไทยพาณิชย์|กรุงไทย|กรุงเทพ|กรุงศรี(?:อยุธยา)?|"
            "ออมสิน|อาคารสงเคราะห์|ทหารไทยธนชาต|ทีเอ็มบีธนชาต|ทิสโก้|ยูโอบี|ไทยเครดิต|เกียรตินาคินภัทร|ก\\.\\s*ส\\.?)(?=$|[\\s(:：]))";
        String^ kasikornPattern = "^ธ\\s*(?:\\.\\s*|นาคาร\\s*)[กค]สิกรไทย(?=$|[\\s(:：])";
        Regex bankLine(bankPattern, options);
        Regex kPlusBank(kasikornPattern, options);
        Regex slipField("^(?:ผู้\\s*(?:รับ|โอน)|จำนวน|ยอด|ค่าธรรมเนียม|ค่าบริการ|(?:เลข(?:ที่)?\\s*)?(?:อ้างอิง|รายการ|ธุรกรรม|บัญชี)|"
            "บัญชี|ธนาคาร|พร้อมเพย์|สแกน|หมายเหตุ|บันทึกช่วยจำ|วันที่|เวลา)|"
            "^(?:amount|fee|reference|account|transaction|bank|sender|recipient|date|time|note)\\b|" +
            bankPattern + "|" + kasikornPattern, options);
        Regex paymentHeading("^ชำระ\\s*เงิน\\s*สำเร็จ", options);
        Regex misreadPaymentHeading("^ซำระ\\s*เงิน\\s*สำเร็จ(?=$|[\\s:=：]|K\\s*\\+)", options);
        Regex kPlusBrand("(?<![a-z0-9])K\\s*\\+(?![a-z0-9])", options);
        // ก/ค in the bank name and ↓/ง/1 in the masked account row can be OCR variants.
        Regex kPlusAccount("^(?:[↓ง]\\s*|1\\s+)(?=[x*0-9\\s-]*[x*])(?=[x*0-9\\s-]*[0-9])"
            "(?:[x*0-9]+\\s*-\\s*){2,}[x*0-9]+$", options);
        Regex slipClock("\\s+[0-9]{1,3}\\s*:\\s*[0-9]{2}(?::[0-9]{2})?\\s*(?:น\\.?)?$", options);
        // Isolated fragments contain punctuation outside the accepted recipient name syntax.
        Regex recipientNoise("^(?:[\\p{L}\\p{M}]{0,2}[\\]}>]+|[~|^_][~|^_\\]}>]*)\\s+");
        Regex amountWithTail("^(?<amount>.+?(?:บาท|THB))(?<tail>.+)$", options);
        Regex amountNoise("^(?:[~|^_\\[\\]{}<>]+|\\[(?:[\\[\\]]|[\\p{L}\\p{M}]{1,2}(?=[\\[\\]]))+\\])$");
        Regex numericAmountStart("^(?:฿\\s*)?[+-]?[0-9]");

        bool transferSlip = false;
        bool previousWasBank = false;
        bool previousWasKPlusBank = false;
        bool hasReceiptLabel = false;
        bool hasPaymentHeading = false;
        bool hasMisreadPaymentHeading = false;
        bool hasKPlusBrand = false;
        bool multipleKPlusAccounts = false;
        int afterBankArrow = -1;
        int afterKPlusAccount = -1;
        for (int index = 0; index < lines->Length; ++index) {
            String^ line = NormalizeForParsing(lines[index]->Trim());
            if (line->Length == 0) continue;
            transferSlip |= slipHeading.IsMatch(line);
            if (afterBankArrow < 0 && previousWasBank && line == "↓") afterBankArrow = index + 1;
            if (previousWasKPlusBank && kPlusAccount.IsMatch(line)) {
                multipleKPlusAccounts |= afterKPlusAccount >= 0;
                if (afterKPlusAccount < 0) afterKPlusAccount = index + 1;
            }
            previousWasBank = bankLine.IsMatch(line);
            previousWasKPlusBank = kPlusBank.IsMatch(line);
            hasReceiptLabel |= storeLabel.IsMatch(line) || netLabel.IsMatch(line);
            hasPaymentHeading |= paymentHeading.IsMatch(line);
            hasMisreadPaymentHeading |= misreadPaymentHeading.IsMatch(line);
            hasKPlusBrand |= kPlusBrand.IsMatch(line);
        }

        int firstAmountLine = 0;
        bool kPlusSlip = hasKPlusBrand && !hasReceiptLabel &&
            (hasPaymentHeading || (hasMisreadPaymentHeading && afterKPlusAccount >= 0));
        bool hasKPlusAccountContext = kPlusSlip && afterKPlusAccount >= 0;
        if (kPlusSlip) {
            transferSlip = true;
            if (hasKPlusAccountContext) firstAmountLine = afterKPlusAccount;
        } else if (!transferSlip && afterBankArrow >= 0 && !hasReceiptLabel) {
            // Only consider amounts in the transfer section below the arrow.
            transferSlip = true;
            firstAmountLine = afterBankArrow;
        }

        bool storeConflict = false;
        String^ recipientName = nullptr;
        bool recipientConflict = false;
        bool hasRecipientLabel = false;
        bool dateConflict = false;
        bool labeledDate = false;
        bool totalConflict = false;
        int totalPriority = 0;

        for (int index = 0; index < lines->Length; ++index) {
            String^ sourceLine = lines[index]->Trim();
            String^ line = NormalizeForParsing(sourceLine);
            auto store = storeLabel.Match(sourceLine);
            if (store->Success) {
                String^ name = store->Groups[1]->Value->Trim();
                storeConflict |= result->StoreName != nullptr && result->StoreName != name;
                result->StoreName = name;
            }
            auto recipient = recipientLabel.Match(sourceLine);
            if (recipient->Success) {
                hasRecipientLabel = true;
                String^ name = ReadRecipient(lines, index + 1, recipient->Groups["name"]->Value, %slipField);
                if (name != nullptr) {
                    recipientConflict |= recipientName != nullptr && recipientName != name;
                    recipientName = name;
                }
            }
            String^ dateText = dateLabel.Replace(line, "", 1);
            bool hasDateLabel = dateText != line;
            if (hasDateLabel && !labeledDate) {
                result->PurchaseDate = Nullable<DateTime>();
                dateConflict = false;
                labeledDate = true;
            }
            DateTime date;
            // The date field has no time. A damaged K+ clock must not hide a clear calendar date.
            if (kPlusSlip) dateText = slipClock.Replace(dateText, "");
            if (TryReceiptDate(dateText, date) && (hasDateLabel || !labeledDate)) {
                dateConflict |= result->PurchaseDate.HasValue && result->PurchaseDate.Value != date;
                result->PurchaseDate = date;
            }

            if (index < firstAmountLine) continue;
            auto label = transferSlip ? transferAmount.Match(line) : netLabel.Match(line);
            int priority = 3;
            if (!transferSlip && !label->Success) {
                label = totalLabel.Match(line);
                priority = 2;
            }
            String^ amountText = line->Substring(label->Length);
            if (!label->Success) {
                // An amount-only crop still needs evidence of currency or decimal cents.
                if (lines->Length != 1 || !Regex::IsMatch(line, "[.฿]|บาท|THB", options)) continue;
                priority = 1;
            } else if (amountText->Length == 0 && index + 1 < lines->Length) {
                amountText = NormalizeForParsing(lines[index + 1]->Trim());
            }

            if (priority < totalPriority) continue;
            if (priority > totalPriority) {
                totalPriority = priority;
                totalConflict = false;
                result->Total = Nullable<Decimal>();
            }
            Decimal amount;
            if (!TryAmount(amountText, amount)) {
                if (!hasKPlusAccountContext) continue;
                auto candidate = amountWithTail.Match(amountText);
                if (!candidate->Success || !amountNoise.IsMatch(candidate->Groups["tail"]->Value->Trim()) ||
                    !TryAmount(candidate->Groups["amount"]->Value, amount)) {
                    // A damaged numeric candidate may disagree with another readable amount.
                    totalConflict |= numericAmountStart.IsMatch(amountText);
                    continue;
                }
            }
            totalConflict |= result->Total.HasValue && result->Total.Value != amount;
            result->Total = amount;
        }
        if (hasKPlusAccountContext && !hasRecipientLabel && !multipleKPlusAccounts)
            recipientName = ReadRecipient(lines, afterKPlusAccount, String::Empty, %slipField, %recipientNoise);
        if (transferSlip) result->StoreName = recipientConflict ? nullptr : recipientName;
        else if (storeConflict) result->StoreName = nullptr;
        if (dateConflict) result->PurchaseDate = Nullable<DateTime>();
        if (totalConflict) result->Total = Nullable<Decimal>();
        return result;
    }
}
