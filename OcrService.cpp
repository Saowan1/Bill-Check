#include "OcrService.h"
#include <Windows.h>
#undef GetTempPath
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

        String^ RunTesseract(String^ executable, String^ appDir, String^ imagePath, bool tsv, int pageMode = 6) {
            pin_ptr<const wchar_t> inputPath = PtrToStringChars(imagePath);
            pin_ptr<const wchar_t> appPath = PtrToStringChars(appDir);
            pin_ptr<const wchar_t> enginePath = PtrToStringChars(executable);
            String^ arguments = "\"" + executable + "\" stdin stdout --tessdata-dir tessdata -l tha+eng --psm " + pageMode.ToString(CultureInfo::InvariantCulture);
            if (tsv) arguments += " -c tessedit_create_tsv=1";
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
                    "(?:\\s+(?:[-–]\\s*)?(?:[01]?[0-9]|2[0-3]):[0-5][0-9](?::[0-5][0-9])?\\s*(?:น\\.?)?)?$");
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

        bool IsQrInstruction(String^ text) {
            // TSV text may put spaces between individual Thai glyphs, including vowel marks.
            auto compact = NormalizeForParsing(Regex::Replace(text, "\\s+", ""));
            return Regex::IsMatch(compact,
                "^(?:(?:ผู้รับ(?:เงิน)?|เงิน)?(?:สามารถ)?สแกน(?:คิวอาร์|qr)|ตรวจสอบสถานะการโอน(?:เงิน)?)",
                RegexOptions::IgnoreCase | RegexOptions::CultureInvariant);
        }

        bool IsRecipientNameLine(String^ line, Regex^ slipField) {
            String^ normalized = NormalizeForParsing(line);
            DateTime parsedDate;
            Decimal parsedAmount;
            return !slipField->IsMatch(normalized) && !TryReceiptDate(normalized, parsedDate) &&
                !TryAmount(normalized, parsedAmount) &&
                Regex::IsMatch(line, "[\\p{L}]") &&
                Regex::IsMatch(line, "^[\\p{L}\\p{M}\\p{N} .'’&(),-]+$") &&
                !Regex::IsMatch(normalized, "[0-9]{4,}|[xX]{2,}\\s*[-0-9]") && !IsQrInstruction(line);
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

        ref class LayoutLine sealed {
        public:
            String^ Page;
            String^ Text;
            int Left, Top, Right, Bottom;
        };

        Collections::Generic::List<LayoutLine^>^ ReadLayoutLines(String^ tsv) {
            auto lines = gcnew Collections::Generic::List<LayoutLine^>();
            auto byId = gcnew Collections::Generic::Dictionary<String^, LayoutLine^>();
            if (String::IsNullOrEmpty(tsv)) return lines;
            for each (String^ row in tsv->Split('\n')) {
                auto cells = row->TrimEnd('\r')->Split(gcnew array<wchar_t>{'\t'}, 12);
                if (cells->Length != 12 || cells[0] != "5" || String::IsNullOrWhiteSpace(cells[11])) continue;
                int left, top, width, height;
                if (!Int32::TryParse(cells[6], left) || !Int32::TryParse(cells[7], top) ||
                    !Int32::TryParse(cells[8], width) || !Int32::TryParse(cells[9], height) ||
                    left < 0 || top < 0 || width <= 0 || height <= 0 ||
                    width > Int32::MaxValue - left || height > Int32::MaxValue - top) continue;
                String^ id = String::Join("/", cells, 1, 4);
                LayoutLine^ line;
                if (!byId->TryGetValue(id, line)) {
                    line = gcnew LayoutLine();
                    line->Page = cells[1];
                    line->Text = cells[11]->Trim();
                    line->Left = left; line->Top = top;
                    line->Right = left + width; line->Bottom = top + height;
                    byId->Add(id, line);
                    lines->Add(line);
                } else {
                    line->Text += " " + cells[11]->Trim();
                    line->Left = Math::Min(line->Left, left);
                    line->Top = Math::Min(line->Top, top);
                    line->Right = Math::Max(line->Right, left + width);
                    line->Bottom = Math::Max(line->Bottom, top + height);
                }
            }
            return lines;
        }

        String^ AdjacentValue(LayoutLine^ label, Collections::Generic::List<LayoutLine^>^ lines) {
            int height = label->Bottom - label->Top;
            int belowTop = Int32::MaxValue;
            String^ right = nullptr;
            String^ below = nullptr;
            bool multipleRight = false;
            bool multipleBelow = false;
            // Use the whole neighboring line. Never pick a number out of mixed text.
            for each (LayoutLine^ line in lines) {
                if (line == label || line->Page != label->Page) continue;
                int overlap = Math::Min(line->Bottom, label->Bottom) - Math::Max(line->Top, label->Top);
                if (overlap >= Math::Min(height, line->Bottom - line->Top) / 2 &&
                    line->Left >= label->Right && (Int64)line->Left - label->Right <= 12LL * height) {
                    multipleRight |= right != nullptr;
                    right = line->Text;
                } else if (line->Top >= label->Bottom && (Int64)line->Top - label->Bottom <= 2LL * height &&
                    (Int64)line->Right >= (Int64)label->Left - height &&
                    (Int64)line->Left <= (Int64)label->Right + 8LL * height) {
                    if (belowTop == Int32::MaxValue || (Int64)line->Top < (Int64)belowTop - height / 2) {
                        below = line->Text;
                        belowTop = line->Top;
                        multipleBelow = false;
                    } else if (Math::Abs((Int64)line->Top - belowTop) <= height / 2) {
                        multipleBelow = true;
                    }
                }
            }
            if (right != nullptr) return multipleRight ? nullptr : right;
            return multipleBelow ? nullptr : below;
        }

        void FillFromLayout(OcrResult^ result, String^ tsv) {
            auto lines = ReadLayoutLines(tsv);
            auto options = RegexOptions::IgnoreCase | RegexOptions::CultureInvariant;
            String^ labelPattern = "^(?:(?<total>ยอด\\s*(?:รวม\\s*)?สุทธิ|รวม\\s*สุทธิ|ยอดชำระ|ยอดโอน|จำนวนเงิน(?:โอน|ที่ต้องชำระ)?|grand total|net total|amount due|total due)|"
                "(?<date>วันที่(?:ซื้อ|โอน|ทำรายการ)?|(?:purchase |receipt )?date)|"
                "(?<name>ชื่อร้าน(?:ค้า)?|ร้านค้า|ผู้รับ(?:เงิน|โอน)?|store(?: name)?|merchant(?: name)?))"
                "(?=\\s|[:：]|$)\\s*[:：]?\\s*(?<value>.*)$";
            // The Thai TSV can separate individual glyphs even when text output joins them.
            Regex label(Regex::Replace(labelPattern, "(?<=[ก-๙])(?=[ก-๙])", "\\s*"), options);
            Regex otherField("^(?:ธนาคาร|ธ\\.|ผู้โอน|เลข|บัญชี|จำนวน|ยอด|ค่าธรรมเนียม|cash\\b|change\\b|fee\\b|bank\\b)", options);
            Nullable<Decimal> total;
            Nullable<DateTime> date;
            String^ name = nullptr;
            bool totalUnclear = false, dateUnclear = false, nameUnclear = false;
            bool receipt = false, transfer = false;
            for each (LayoutLine^ line in lines) {
                auto text = Regex::Replace(line->Text, "\u0E4D\\s*\u0E32", "\u0E33");
                auto match = label.Match(NormalizeForParsing(text));
                if (!match->Success) continue;
                if (match->Groups["name"]->Success && !IsQrInstruction(text)) {
                    if (match->Groups["name"]->Value->StartsWith("ผู้รับ")) transfer = true;
                    else receipt = true;
                }
            }
            for each (LayoutLine^ line in lines) {
                auto text = Regex::Replace(line->Text, "\u0E4D\\s*\u0E32", "\u0E33");
                auto match = label.Match(NormalizeForParsing(text));
                if (!match->Success) continue;
                String^ value = match->Groups["value"]->Value->Trim();
                if (value->Length == 0) value = AdjacentValue(line, lines);
                if (match->Groups["total"]->Success) {
                    Decimal parsed;
                    if (value == nullptr || !TryAmount(NormalizeForParsing(value), parsed)) totalUnclear = true;
                    else { totalUnclear |= total.HasValue && total.Value != parsed; total = parsed; }
                } else if (match->Groups["date"]->Success) {
                    DateTime parsed;
                    if (value == nullptr || !TryReceiptDate(NormalizeForParsing(value), parsed)) dateUnclear = true;
                    else { dateUnclear |= date.HasValue && date.Value != parsed; date = parsed; }
                } else if (!IsQrInstruction(text)) {
                    if (value == nullptr || !IsRecipientNameLine(value, %otherField) || label.IsMatch(value)) nameUnclear = true;
                    else { nameUnclear |= name != nullptr && name != value; name = value; }
                }
            }
            if (!result->Total.HasValue && !result->TotalConflict && !totalUnclear) result->Total = total;
            if (!result->PurchaseDate.HasValue && !result->DateConflict && !dateUnclear) result->PurchaseDate = date;
            if (String::IsNullOrWhiteSpace(result->StoreName) && !result->NameConflict && !nameUnclear && !(receipt && transfer)) result->StoreName = name;
        }

        bool IsMakeTransfer(String^ text) {
            auto normalized = NormalizeForParsing(text);
            auto options = RegexOptions::IgnoreCase | RegexOptions::CultureInvariant;
            return Regex::IsMatch(normalized, "(?m)^\\s*โอน\\s*เงิน\\s*สำเร็จ", options) &&
                Regex::IsMatch(normalized, "\\bmake\\b", options);
        }

        void FillMakeAmount(OcrResult^ result, String^ tsv) {
            auto lines = ReadLayoutLines(tsv);
            Regex amountLabel("^(?:จำนวน|จำนวนเงิน|งานวน)[:：]?$");
            // The fee label can lose the last Thai glyph in sparse OCR.
            Regex feeLabel("^ค่าธรรมเนียม?");
            Regex valuePattern("^(?<number>[0-9]{1,3}(?:,[0-9]{3})*\\.[0-9]{2}|[0-9]+\\.[0-9]{2})\\s*(?:บ\\s*า\\s*ท|ย\\s*า\\s*ท|un|uw)?$",
                RegexOptions::IgnoreCase | RegexOptions::CultureInvariant);
            LayoutLine^ label = nullptr;
            for each (LayoutLine^ line in lines) {
                auto text = NormalizeForParsing(Regex::Replace(line->Text, "[ \\t]", ""));
                if (!amountLabel.IsMatch(text)) continue;
                if (label != nullptr) { result->TotalConflict = true; return; }
                label = line;
            }
            if (label == nullptr) return;
            int height = label->Bottom - label->Top;
            int feeTop = Int32::MaxValue;
            for each (LayoutLine^ line in lines) {
                if (line->Page != label->Page || line->Top < label->Bottom ||
                    Math::Abs((Int64)line->Left - label->Left) > 2LL * height) continue;
                auto text = NormalizeForParsing(Regex::Replace(line->Text, "[ \\t]", ""));
                if (feeLabel.IsMatch(text)) feeTop = Math::Min(feeTop, line->Top);
            }
            if (feeTop == Int32::MaxValue) return;

            Nullable<Decimal> total;
            for each (LayoutLine^ line in lines) {
                if (line->Page != label->Page || line->Top < label->Bottom ||
                    line->Bottom > feeTop || (Int64)line->Top - label->Bottom > 5LL * height ||
                    Math::Abs((Int64)line->Left - label->Left) > 2LL * height) continue;
                auto text = NormalizeForParsing(line->Text->Trim());
                if (!Regex::IsMatch(text, "^[0-9]")) continue;
                // A candidate must sit below the label and be an entire amount row.
                auto match = valuePattern.Match(text);
                Decimal parsed;
                if (!match->Success || !TryAmount(match->Groups["number"]->Value, parsed)) return;
                if (total.HasValue && total.Value != parsed) {
                    result->TotalConflict = true;
                    return;
                }
                total = parsed;
            }
            if (total.HasValue) result->Total = total;
        }

        void ReadSparseMakeAmount(OcrResult^ result, String^ executable, String^ appDir, String^ imagePath) {
            auto temporary = Path::Combine(Path::GetTempPath(), "bill-layout-" + Guid::NewGuid().ToString("N") + ".png");
            try {
                Drawing::Bitmap source(imagePath);
                // Cap scratch-image memory while making faint amount labels easier to recognize.
                if (source.Width <= 2000 && source.Height <= 2000) {
                    // MAKE places the amount and fee labels in the left column, away from the QR.
                    int columnWidth = Math::Max(1, source.Width * 68 / 100);
                    Drawing::Bitmap^ column = source.Clone(Drawing::Rectangle(0, 0, columnWidth, source.Height),
                        Drawing::Imaging::PixelFormat::Format24bppRgb);
                    try {
                        {
                            Drawing::Bitmap enlargedColumn(column, columnWidth * 2, source.Height * 2);
                            enlargedColumn.Save(temporary, Drawing::Imaging::ImageFormat::Png);
                        }
                        FillMakeAmount(result, RunTesseract(executable, appDir, temporary, true, 6));
                    } finally { delete column; }
                    if (!result->Total.HasValue && !result->TotalConflict) {
                        Drawing::Bitmap enlarged(%source, source.Width * 2, source.Height * 2);
                        enlarged.Save(temporary, Drawing::Imaging::ImageFormat::Png);
                        FillMakeAmount(result, RunTesseract(executable, appDir, temporary, true, 11));
                    }
                } else {
                    FillMakeAmount(result, RunTesseract(executable, appDir, imagePath, true, 11));
                }
            } finally {
                if (File::Exists(temporary)) File::Delete(temporary);
            }
        }

        String^ ReadMakeRegion(Drawing::Bitmap% source, String^ executable, String^ appDir,
            double x, double y, double width, double height, int pageMode, int scale = 2) {
            auto bounds = Drawing::Rectangle(
                (int)Math::Round(source.Width * x), (int)Math::Round(source.Height * y),
                (int)Math::Round(source.Width * width), (int)Math::Round(source.Height * height));
            if (bounds.Width <= 0 || bounds.Height <= 0) return String::Empty;
            auto path = Path::Combine(Path::GetTempPath(), "bill-make-" + Guid::NewGuid().ToString("N") + ".png");
            auto cropped = source.Clone(bounds, Drawing::Imaging::PixelFormat::Format24bppRgb);
            try {
                {
                    if (scale == 1) {
                        cropped->Save(path, Drawing::Imaging::ImageFormat::Png);
                    } else {
                        Drawing::Bitmap enlarged(cropped, bounds.Width * scale, bounds.Height * scale);
                        enlarged.Save(path, Drawing::Imaging::ImageFormat::Png);
                    }
                }
                return RunTesseract(executable, appDir, path, false, pageMode);
            } finally {
                delete cropped;
                if (File::Exists(path)) File::Delete(path);
            }
        }

        Nullable<DateTime> DateFromMakeRegion(String^ text) {
            Nullable<DateTime> date;
            for each (String^ row in text->Split('\n')) {
                DateTime candidate;
                if (!TryReceiptDate(NormalizeForParsing(row->Trim()), candidate)) continue;
                if (date.HasValue && date.Value != candidate) return Nullable<DateTime>();
                date = candidate;
            }
            return date;
        }

        String^ NameFromMakeRegion(String^ text, bool% senderInRegion) {
            // Ignore logos and masked account rows. Require a name with two Thai words.
            Regex nameLine("^[ก-ฮ][ก-๎]+(?:[ \t]+[ก-ฮ][ก-๎]+)+$");
            Regex senderLabel(R"(^(?:ผู้\s*(?:โอน|ส่ง)|(?:จาก|from|sender)(?=\s|[:：]|$)))",
                RegexOptions::IgnoreCase | RegexOptions::CultureInvariant);
            String^ name = nullptr;
            for each (String^ row in text->Split('\n')) {
                auto candidate = Regex::Replace(row->Trim(), "^[0-9๐-๙]\\s+(?=[ก-ฮ])", "");
                if (senderLabel.IsMatch(NormalizeForParsing(candidate))) {
                    senderInRegion = true;
                    return nullptr;
                }
                if (!nameLine.IsMatch(candidate)) continue;
                candidate = Regex::Replace(candidate, "[ \\t]+", " ");
                if (name != nullptr && name != candidate) return nullptr;
                name = candidate;
            }
            return name;
        }

        void FillMakeIdentity(OcrResult^ result, String^ executable, String^ appDir, String^ imagePath) {
            bool needsDate = !result->PurchaseDate.HasValue && !result->DateConflict;
            bool needsName = String::IsNullOrWhiteSpace(result->StoreName) && !result->NameConflict;
            if (!needsDate && !needsName) return;
            Drawing::Bitmap source(imagePath);
            if (source.Width > 2000 || source.Height > 2000 ||
                (Int64)source.Height * 5 < (Int64)source.Width * 4 ||
                (Int64)source.Height * 2 > (Int64)source.Width * 3) return;

            // These bands apply only after validating the amount/fee layout of a full MAKE slip.
            if (needsDate) {
                // Resizing can blur Thai marks on already readable, full-resolution slips.
                auto dateText = ReadMakeRegion(source, executable, appDir, .02, .124, .55, .085, 7, 1);
                result->PurchaseDate = DateFromMakeRegion(dateText);
                if (!result->PurchaseDate.HasValue) {
                    dateText = ReadMakeRegion(source, executable, appDir, .02, .124, .55, .085, 7);
                    result->PurchaseDate = DateFromMakeRegion(dateText);
                }
            }
            if (needsName) {
                bool senderInRegion = false;
                // The wider pass also sees labels just above the candidate name.
                auto context = NameFromMakeRegion(ReadMakeRegion(source, executable, appDir, 0, .365, .68, .245, 6), senderInRegion);
                if (senderInRegion) { result->NameConflict = true; return; }
                auto first = NameFromMakeRegion(ReadMakeRegion(source, executable, appDir, 0, .40, .67, .20, 11), senderInRegion);
                if (senderInRegion) { result->NameConflict = true; return; }
                auto second = NameFromMakeRegion(ReadMakeRegion(source, executable, appDir, 0, .395, .68, .185, 6), senderInRegion);
                if (senderInRegion) { result->NameConflict = true; return; }

                if (first != nullptr && first == second) result->StoreName = first;
                else if (context != nullptr && (context == first || context == second)) result->StoreName = context;
            }
        }
    }

    SlipClassification OcrResult::SlipStatus::get() {
        if (String::IsNullOrWhiteSpace(RawText)) return SlipClassification::NotSlip;

        auto options = RegexOptions::IgnoreCase | RegexOptions::CultureInvariant;
        Regex excludedHeading(R"(^[.*|\s]*(?:รายการเดินบัญชี|ใบแจ้งยอดบัญชี|สมุดบัญชี|บัตรประจำตัวประชาชน|bank statement\b|account statement\b|identity card\b|โอน\s*เงิน\s*ไม่\s*สำเร็จ|จ่าย\s*บิล\s*ไม่\s*สำเร็จ|ชำระ\s*เงิน\s*ไม่\s*สำเร็จ|รอ\s*ชำระ\s*เงิน|transfer failed\b|payment pending\b))", options);
        Regex paymentHeading(R"(^[.*|✓\s]*(?:โอน\s*(?:เงิน\s*)?สำเร็จ|จ่าย\s*บิล\s*สำเร็จ|[ชซ]ำระ\s*เงิน\s*สำเร็จ|(?:transfer|payment)\s+(?:successful|completed)\b))", options);
        Regex transferText(R"(^[.*|\s]*(?:สลิปโอนเงิน|โอนเงิน)(?=\s|[:：]|$)|^ยอด\s*โอน(?=\s|[:：฿0-9]|$))", options);
        Regex bank(R"((?:กสิกรไทย|ธ\s*\.\s*[กค]สิกรไทย|ไทยพาณิชย์|กรุงไทย|กรุงเทพ|กรุงศรี|ทหารไทยธนชาต|ออมสิน)|(?<![a-z0-9])(?:k\s*\+|k\s*plus|kbank|scb|krungthai|krungsri|bbl|ttb|promptpay)(?![a-z0-9])|พร้อมเพย์)", options);
        Regex makeBrand(R"((?<![a-z0-9])make(?![a-z0-9]))", options);
        Regex paymentAmount(R"(^(?:จำนวนเงิน(?:\s*โอน)?|ยอด\s*โอน)(?=\s|[:：฿0-9]|$)|^จำนวน(?=\s*[:：]|\s+[฿0-9]|$))", options);
        Regex reference(R"(^(?:เลข(?:ที่)?\s*(?:อ้างอิง|รายการ|ธุรกรรม)|(?:transaction\s+)?reference\b)(?=\s|[:：0-9]|$))", options);
        Regex recipientLabel(R"(^(?:ผู้\s*รับ(?:\s*เงิน)?|ไป\s*ยัง|recipient\b)(?=\s|[:：]|$))", options);

        bool hasPaymentHeading = false, hasTransferText = false, hasBank = false, hasMake = false;
        bool hasAmountLabel = false, hasReference = false, hasRecipientLabel = false;
        int lineNumber = 0;
        for each (String^ rawLine in RawText->Split(gcnew array<wchar_t>{'\r', '\n', '\f'}, StringSplitOptions::RemoveEmptyEntries)) {
            auto line = NormalizeForParsing(rawLine->Trim());
            if (line->Length == 0) continue;
            // Document titles and failure notices are evidence in the header, not quoted text in an item.
            if (++lineNumber <= 8) {
                if (excludedHeading.IsMatch(line)) return SlipClassification::NotSlip;
                hasPaymentHeading |= paymentHeading.IsMatch(line);
            }
            hasTransferText |= transferText.IsMatch(line);
            hasBank |= bank.IsMatch(line);
            hasMake |= makeBrand.IsMatch(line);
            hasAmountLabel |= paymentAmount.IsMatch(line);
            hasReference |= reference.IsMatch(line);
            hasRecipientLabel |= recipientLabel.IsMatch(line);
        }

        bool bankEvidence = hasBank || (hasMake && hasPaymentHeading);
        bool clearTotal = Total.HasValue && Total.Value > Decimal::Zero && !TotalConflict;
        bool clearDate = PurchaseDate.HasValue && PurchaseDate.Value != DateTime::MinValue && !DateConflict;
        bool clearRecipient = !String::IsNullOrWhiteSpace(StoreName) && !NameConflict;
        if (hasPaymentHeading && bankEvidence && clearTotal && clearDate && clearRecipient)
            return SlipClassification::LikelySlip;

        if ((hasPaymentHeading && (bankEvidence || hasAmountLabel || clearTotal || hasReference || hasRecipientLabel)) ||
            (hasTransferText && bankEvidence && (hasAmountLabel || clearTotal) && (hasReference || hasRecipientLabel)))
            return SlipClassification::NeedsReview;

        return SlipClassification::NotSlip;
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

        executable = Path::GetFullPath(executable);
        auto result = Parse(RunTesseract(executable, appDir, imagePath, false));
        if (String::IsNullOrWhiteSpace(result->RawText) ||
            (!String::IsNullOrWhiteSpace(result->StoreName) && result->PurchaseDate.HasValue && result->Total.HasValue))
            return result;
        try {
            // Keep the original text output for review. Coordinates are optional.
            auto layout = RunTesseract(executable, appDir, imagePath, true);
            if (!result->Total.HasValue && !result->TotalConflict && IsMakeTransfer(result->RawText)) {
                FillMakeAmount(result, layout);
                if (!result->Total.HasValue && !result->TotalConflict) ReadSparseMakeAmount(result, executable, appDir, imagePath);
                if (result->Total.HasValue) FillMakeIdentity(result, executable, appDir, imagePath);
            }
            FillFromLayout(result, layout);
        } catch (TimeoutException^) {
            // A slow optional pass must not discard the original OCR result.
        } catch (InvalidOperationException^) {
            // Older or incomplete engine installations may not have TSV output.
        } catch (IOException^) {
            // The source image may become unavailable between the two passes.
        } catch (Win32Exception^) {
            // The optional process or image handle could not be opened.
        }
        return result;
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
        Regex billHeading("^[.*|\\s]*จ่าย\\s*บิล\\s*สำเร็จ(?=$|[\\s:：])", options);
        Regex completedTransfer("^[.*|@✓\\s]*โอน\\s*(?:เงิน\\s*)?สำเร็จ(?=$|[\\s:：])", options);
        Regex senderLabel("^จาก(?=\\s|[:：]|$)", options);
        Regex destinationLabel("^ไป\\s*ยัง(?:\\s*[:：]\\s*|\\s+|$)(?<name>.*)$", options);
        Regex billIcon("^๒\\s+(?=SCB\\s)", options);
        Regex transferIcon("^[0๐]\\s+(?=\\p{L})");
        Regex transferAmount("^(?:จำนวน(?:\\s*เงิน(?:\\s*โอน)?)?|ยอด\\s*โอน)(?=\\s|[:：฿0-9]|$)\\s*[:：]?\\s*", options);
        String^ bankPattern = "^(?:ธนาคาร\\s*[ก-ฮ]|ธ\\s*\\.\\s*(?:กสิกรไทย|ไทยพาณิชย์|กรุงไทย|กรุงเทพ|กรุงศรี(?:อยุธยา)?|"
            "ออมสิน|อาคารสงเคราะห์|ทหารไทยธนชาต|ทีเอ็มบีธนชาต|ทิสโก้|ยูโอบี|ไทยเครดิต|เกียรตินาคินภัทร|ก\\.\\s*ส\\.?)(?=$|[\\s(:：]))";
        String^ kasikornPattern = "^ธ\\s*(?:\\.\\s*|นาคาร\\s*)[กค]สิกรไทย(?=$|[\\s(:：])";
        Regex bankLine(bankPattern, options);
        Regex kPlusBank(kasikornPattern, options);
        Regex slipField("^(?:ผู้\\s*(?:รับ|โอน)|จำนวน|ยอด|ค่าธรรมเนียม|ค่าบริการ|(?:เลข(?:ที่)?\\s*)?(?:อ้างอิง|รายการ|ธุรกรรม|บัญชี)|"
            "บัญชี|ธนาคาร|พร้อมเพย์|รหัสร้านค้า|รหัสอ้างอิง|ไป\\s*ยัง|สแกน|หมายเหตุ|บันทึกช่วยจำ|วันที่|เวลา)|"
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
        bool hasBillHeading = false;
        bool hasDestinationLabel = false;
        bool hasCompletedTransfer = false;
        bool hasDestinationAfterSender = false;
        int senderLine = -1;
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
            transferSlip |= slipHeading.IsMatch(line) && !IsQrInstruction(line);
            hasBillHeading |= billHeading.IsMatch(line);
            hasCompletedTransfer |= completedTransfer.IsMatch(line);
            if (senderLine < 0 && senderLabel.IsMatch(line)) senderLine = index;
            if (destinationLabel.IsMatch(line)) {
                hasDestinationLabel = true;
                hasDestinationAfterSender |= senderLine >= 0;
            }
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

        bool billPayment = hasBillHeading && hasDestinationLabel && !hasReceiptLabel;
        bool transferWithDestination = hasCompletedTransfer && hasDestinationAfterSender && !hasReceiptLabel;
        transferSlip |= billPayment || transferWithDestination;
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
            auto destination = (billPayment || (transferWithDestination && index > senderLine))
                ? destinationLabel.Match(sourceLine) : Match::Empty;
            if (destination->Success) {
                // A digit in this position can be the destination icon read as text.
                Regex^ icon = billPayment ? %billIcon : %transferIcon;
                String^ name = ReadRecipient(lines, index + 1, destination->Groups["name"]->Value, %slipField, icon);
                if (name != nullptr) {
                    recipientConflict |= recipientName != nullptr && recipientName != name;
                    recipientName = name;
                }
            }
            if (recipient->Success && !IsQrInstruction(sourceLine)) {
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
        result->TotalConflict = totalConflict;
        result->DateConflict = dateConflict;
        result->NameConflict = transferSlip ? recipientConflict || multipleKPlusAccounts : storeConflict;
        if (transferSlip) result->StoreName = recipientConflict ? nullptr : recipientName;
        else if (storeConflict) result->StoreName = nullptr;
        if (dateConflict) result->PurchaseDate = Nullable<DateTime>();
        if (totalConflict) result->Total = Nullable<Decimal>();
        return result;
    }
}
