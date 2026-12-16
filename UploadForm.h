#pragma once
#include "BaseForm.h"
#include "ImageProcessor.h"
#include <vcclr.h>

namespace ReceiptOCR {
 public ref class UploadForm : BaseForm {
    PictureBox^ beforeBox;
    PictureBox^ afterBox;
    Label^ beforeStatus;
    Label^ afterStatus;
    ComboBox^ modeBox;
    Button^ fullImageButton;
    Button^ nextButton;

    array<Byte>^ sourceBytes;
    array<Byte>^ processedPngBytes;
    int imgWidth;
    int imgHeight;
    int roiX;
    int roiY;
    int roiW;
    int roiH;
    bool hasCustomRoi;
    bool dragging;
    Point dragStartImg;
    Point dragCurrentImg;

 public:
    property String^ ProcessedImagePath;

    UploadForm() {
        imgWidth = imgHeight = 0;
        roiX = roiY = roiW = roiH = 0;
        hasCustomRoi = false;
        dragging = false;

        Heading("เพิ่มใบเสร็จ", "เลือกภาพใบเสร็จ ลากกรอบ ROI (รองรับลากย้อนทิศ) และตรวจภาพหลังปรับก่อนวิเคราะห์");

        auto leftCard = Card(38, 138, 378, 396);
        Caption(leftCard, "ภาพต้นฉบับ • ลากเมาส์เลือกกรอบ ROI", 14, 10, 350, 24, 10, true);
        beforeStatus = Caption(leftCard, "ยังไม่ได้เลือกรูปภาพ", 14, 34, 350, 22, 8.5f, false);
        beforeStatus->ForeColor = Color::SlateGray;

        beforeBox = gcnew PictureBox();
        beforeBox->SetBounds(12, 60, 354, 324);
        beforeBox->SizeMode = PictureBoxSizeMode::Zoom;
        beforeBox->BackColor = Color::FromArgb(245, 248, 250);
        beforeBox->Cursor = Cursors::Cross;
        beforeBox->MouseDown += gcnew MouseEventHandler(this, &UploadForm::OnBeforeMouseDown);
        beforeBox->MouseMove += gcnew MouseEventHandler(this, &UploadForm::OnBeforeMouseMove);
        beforeBox->MouseUp += gcnew MouseEventHandler(this, &UploadForm::OnBeforeMouseUp);
        beforeBox->Paint += gcnew PaintEventHandler(this, &UploadForm::OnBeforePaint);
        leftCard->Controls->Add(beforeBox);

        auto rightCard = Card(436, 138, 378, 396);
        Caption(rightCard, "ภาพหลังปรับ • ส่งไปหน้าวิเคราะห์", 14, 10, 350, 24, 10, true);
        afterStatus = Caption(rightCard, "รอเลือกภาพเพื่อประมวลผลด้วย OpenCV", 14, 34, 350, 22, 8.5f, false);
        afterStatus->ForeColor = Color::SlateGray;

        afterBox = gcnew PictureBox();
        afterBox->SetBounds(12, 60, 354, 324);
        afterBox->SizeMode = PictureBoxSizeMode::Zoom;
        afterBox->BackColor = Color::FromArgb(245, 248, 250);
        rightCard->Controls->Add(afterBox);

        Caption(this, "โหมดปรับภาพ:", 38, 548, 104, 28, 9.5f, true);
        modeBox = gcnew ComboBox();
        modeBox->DropDownStyle = ComboBoxStyle::DropDownList;
        modeBox->SetBounds(144, 548, 272, 28);
        modeBox->Items->Add("ภาพสีต้นฉบับ (เฉพาะ ROI)");
        modeBox->Items->Add("ระดับเทา + ลดจุดรบกวน");
        modeBox->Items->Add("ขาวดำ Adaptive (ลดจุดรบกวน)");
        modeBox->SelectedIndex = 1;
        modeBox->SelectedIndexChanged += gcnew EventHandler(this, &UploadForm::OnModeChanged);
        Controls->Add(modeBox);

        auto hint = Caption(this, "เคล็ดลับ: ลากครอบเฉพาะยอดเงินหรือทั้งใบเสร็จได้", 436, 548, 378, 28, 9.0f, false);
        hint->ForeColor = Color::SlateGray;

        Primary(this, "เลือกรูปภาพ", 38, 592, 168)->Click += gcnew EventHandler(this, &UploadForm::Pick);

        fullImageButton = gcnew Button();
        fullImageButton->Text = "เลือกทั้งภาพ";
        fullImageButton->SetBounds(218, 592, 148, 48);
        fullImageButton->BackColor = Color::White;
        fullImageButton->ForeColor = Accent();
        fullImageButton->FlatStyle = FlatStyle::Flat;
        fullImageButton->FlatAppearance->BorderSize = 1;
        fullImageButton->FlatAppearance->BorderColor = Accent();
        fullImageButton->Cursor = Cursors::Hand;
        fullImageButton->Enabled = false;
        fullImageButton->Click += gcnew EventHandler(this, &UploadForm::SelectFullImage);
        Controls->Add(fullImageButton);

        nextButton = Primary(this, "ไปหน้าวิเคราะห์", 614, 592, 200);
        nextButton->Click += gcnew EventHandler(this, &UploadForm::Next);
        SetNextEnabled(false);
    }

    void LoadPreview(String^ path) {
        if (String::IsNullOrWhiteSpace(path) || !IO::File::Exists(path)) {
            throw gcnew IO::FileNotFoundException("ไม่พบไฟล์รูปภาพ", path);
        }
        array<Byte>^ raw = IO::File::ReadAllBytes(path);
        if (!raw || raw->Length == 0) {
            throw gcnew InvalidOperationException("ไฟล์รูปภาพว่างเปล่า");
        }

        DecodedImage decoded;
        {
            pin_ptr<Byte> pinned = &raw[0];
            if (!decodeReceiptImage(
                    reinterpret_cast<const std::uint8_t*>(pinned),
                    static_cast<std::size_t>(raw->Length),
                    decoded)) {
                throw gcnew InvalidOperationException("ไม่สามารถอ่านไฟล์รูปภาพนี้ได้");
            }
        }

        Bitmap^ beforeBmp = BytesToBitmap(decoded.bmpBytes);
        if (!beforeBmp) {
            throw gcnew InvalidOperationException("ไม่สามารถสร้างภาพตัวอย่างได้");
        }

        auto oldBefore = beforeBox->Image;
        beforeBox->Image = beforeBmp;
        delete oldBefore;

        sourceBytes = raw;
        imgWidth = decoded.width;
        imgHeight = decoded.height;
        roiX = 0;
        roiY = 0;
        roiW = imgWidth;
        roiH = imgHeight;
        hasCustomRoi = false;
        dragging = false;
        fullImageButton->Enabled = true;

        RefreshProcessedPreview();
        beforeBox->Invalidate();
    }

    ~UploadForm() {
        delete beforeBox->Image;
        delete afterBox->Image;
    }

 private:
    static Bitmap^ BytesToBitmap(const std::vector<std::uint8_t>& bytes) {
        if (bytes.empty()) return nullptr;
        array<Byte>^ managed = gcnew array<Byte>(static_cast<int>(bytes.size()));
        Runtime::InteropServices::Marshal::Copy(
            IntPtr(const_cast<std::uint8_t*>(bytes.data())),
            managed, 0, managed->Length);
        auto ms = gcnew IO::MemoryStream(managed);
        try {
            auto tmp = Image::FromStream(ms);
            try {
                return gcnew Bitmap(tmp);
            } finally {
                delete tmp;
            }
        } finally {
            delete ms;
        }
    }

    ProcessMode CurrentMode() {
        if (modeBox->SelectedIndex == 0) return ProcessMode::OriginalColor;
        if (modeBox->SelectedIndex == 1) return ProcessMode::EnhancedGray;
        return ProcessMode::AdaptiveThreshold;
    }

    bool TryGetZoomLayout(double% scale, double% offsetX, double% offsetY) {
        scale = 1.0;
        offsetX = 0.0;
        offsetY = 0.0;
        if (!beforeBox->Image || imgWidth <= 0 || imgHeight <= 0) return false;
        int boxW = beforeBox->ClientSize.Width;
        int boxH = beforeBox->ClientSize.Height;
        if (boxW <= 0 || boxH <= 0) return false;

        double scaleX = static_cast<double>(boxW) / static_cast<double>(imgWidth);
        double scaleY = static_cast<double>(boxH) / static_cast<double>(imgHeight);
        scale = Math::Min(scaleX, scaleY);
        double dispW = imgWidth * scale;
        double dispH = imgHeight * scale;
        offsetX = (boxW - dispW) / 2.0;
        offsetY = (boxH - dispH) / 2.0;
        return scale > 0.0;
    }

    Point ClientToImagePoint(Point clientPt) {
        double scale = 1.0, offsetX = 0.0, offsetY = 0.0;
        if (!TryGetZoomLayout(scale, offsetX, offsetY)) {
            return Point(0, 0);
        }
        int ix = static_cast<int>(Math::Round((clientPt.X - offsetX) / scale));
        int iy = static_cast<int>(Math::Round((clientPt.Y - offsetY) / scale));
        if (ix < 0) ix = 0;
        if (ix > imgWidth) ix = imgWidth;
        if (iy < 0) iy = 0;
        if (iy > imgHeight) iy = imgHeight;
        return Point(ix, iy);
    }

    void SetNextEnabled(bool enabled) {
        nextButton->Enabled = enabled;
        nextButton->BackColor = enabled ? Accent() : Color::LightGray;
        nextButton->ForeColor = enabled ? Color::White : Color::DimGray;
    }

    void ClearProcessedPreview(String^ statusMessage) {
        processedPngBytes = nullptr;
        auto oldAfter = afterBox->Image;
        afterBox->Image = nullptr;
        delete oldAfter;
        afterBox->Invalidate();
        SetNextEnabled(false);
        if (statusMessage != nullptr) {
            afterStatus->Text = statusMessage;
        }
    }

    void RefreshProcessedPreview() {
        if (!sourceBytes || sourceBytes->Length == 0 || imgWidth <= 0 || imgHeight <= 0) {
            ClearProcessedPreview(beforeBox->Image
                ? "ประมวลผลภาพไม่สำเร็จ"
                : "รอเลือกภาพเพื่อประมวลผลด้วย OpenCV");
            return;
        }

        ImageRect req{ roiX, roiY, roiW, roiH };
        std::vector<std::uint8_t> outPng;
        int outW = 0, outH = 0;
        bool ok = false;
        {
            pin_ptr<Byte> pinned = &sourceBytes[0];
            ok = processReceiptImage(
                reinterpret_cast<const std::uint8_t*>(pinned),
                static_cast<std::size_t>(sourceBytes->Length),
                req, CurrentMode(), outPng, outW, outH);
        }
        if (!ok || outPng.empty()) {
            ClearProcessedPreview("ประมวลผลภาพไม่สำเร็จ");
            return;
        }

        Bitmap^ afterBmp = nullptr;
        try {
            afterBmp = BytesToBitmap(outPng);
        } catch (Exception^) {
            afterBmp = nullptr;
        }
        if (!afterBmp) {
            ClearProcessedPreview("สร้างภาพหลังปรับไม่สำเร็จ");
            return;
        }

        array<Byte>^ managedPng = gcnew array<Byte>(static_cast<int>(outPng.size()));
        Runtime::InteropServices::Marshal::Copy(
            IntPtr(outPng.data()), managedPng, 0, managedPng->Length);
        processedPngBytes = managedPng;

        auto oldAfter = afterBox->Image;
        afterBox->Image = afterBmp;
        delete oldAfter;
        afterBox->Invalidate();
        SetNextEnabled(true);

        if (hasCustomRoi) {
            beforeStatus->Text = String::Format(
                "กรอบ ROI: ({0}, {1}) ขนาด {2}×{3} px", roiX, roiY, roiW, roiH);
        } else {
            beforeStatus->Text = String::Format(
                "ทั้งภาพ ({0}×{1} px) • ลากบนภาพเพื่อครอบ ROI", imgWidth, imgHeight);
        }
        String^ modeText;
        switch (CurrentMode()) {
            case ProcessMode::OriginalColor:
                modeText = "ภาพสีต้นฉบับ (เฉพาะ ROI)";
                break;
            case ProcessMode::EnhancedGray:
                modeText = "ระดับเทา + ลดจุดรบกวน";
                break;
            default:
                modeText = "ขาวดำ Adaptive (ลดจุดรบกวน)";
                break;
        }
        afterStatus->Text = String::Format("ผลลัพธ์ {0}×{1} px • {2}", outW, outH, modeText);
    }

    void OnBeforeMouseDown(Object^, MouseEventArgs^ e) {
        if (e->Button != Windows::Forms::MouseButtons::Left) return;
        if (!sourceBytes || imgWidth <= 0 || imgHeight <= 0) return;
        dragging = true;
        dragStartImg = ClientToImagePoint(e->Location);
        dragCurrentImg = dragStartImg;
        beforeBox->Invalidate();
    }

    void OnBeforeMouseMove(Object^, MouseEventArgs^ e) {
        if (!dragging) return;
        dragCurrentImg = ClientToImagePoint(e->Location);
        beforeBox->Invalidate();
    }

    void OnBeforeMouseUp(Object^, MouseEventArgs^ e) {
        if (!dragging || e->Button != Windows::Forms::MouseButtons::Left) return;
        dragging = false;
        dragCurrentImg = ClientToImagePoint(e->Location);

        int minDim = Math::Min(8, Math::Min(imgWidth, imgHeight));
        ImageRect valid;
        if (!clampAndValidateRoi(
                dragStartImg.X, dragStartImg.Y,
                dragCurrentImg.X, dragCurrentImg.Y,
                imgWidth, imgHeight, minDim, valid)) {
            beforeStatus->Text = String::Format(
                "กรอบว่างหรือเล็กเกินไป • คงกรอบเดิมไว้ ({0}×{1} px)", roiW, roiH);
            beforeBox->Invalidate();
            return;
        }

        roiX = valid.x;
        roiY = valid.y;
        roiW = valid.width;
        roiH = valid.height;
        hasCustomRoi = !(roiX == 0 && roiY == 0 && roiW == imgWidth && roiH == imgHeight);
        RefreshProcessedPreview();
        beforeBox->Invalidate();
    }

    void OnBeforePaint(Object^, PaintEventArgs^ e) {
        double scale = 1.0, offsetX = 0.0, offsetY = 0.0;
        if (!TryGetZoomLayout(scale, offsetX, offsetY)) return;

        if (dragging) {
            int left = Math::Min(dragStartImg.X, dragCurrentImg.X);
            int right = Math::Max(dragStartImg.X, dragCurrentImg.X);
            int top = Math::Min(dragStartImg.Y, dragCurrentImg.Y);
            int bottom = Math::Max(dragStartImg.Y, dragCurrentImg.Y);
            if (right <= left || bottom <= top) return;

            float rx = static_cast<float>(offsetX + left * scale);
            float ry = static_cast<float>(offsetY + top * scale);
            float rw = static_cast<float>((right - left) * scale);
            float rh = static_cast<float>((bottom - top) * scale);

            auto fill = gcnew SolidBrush(Color::FromArgb(50, 0, 114, 103));
            auto pen = gcnew Pen(Accent(), 2.0f);
            pen->DashStyle = Drawing2D::DashStyle::Dash;
            try {
                e->Graphics->FillRectangle(fill, rx, ry, rw, rh);
                e->Graphics->DrawRectangle(pen, rx, ry, rw, rh);
            } finally {
                delete fill;
                delete pen;
            }
            return;
        }

        if (hasCustomRoi && roiW > 0 && roiH > 0) {
            float imgLeft = static_cast<float>(offsetX);
            float imgTop = static_cast<float>(offsetY);
            float imgDispW = static_cast<float>(imgWidth * scale);
            float imgDispH = static_cast<float>(imgHeight * scale);

            float rx = static_cast<float>(offsetX + roiX * scale);
            float ry = static_cast<float>(offsetY + roiY * scale);
            float rw = static_cast<float>(roiW * scale);
            float rh = static_cast<float>(roiH * scale);

            auto shade = gcnew SolidBrush(Color::FromArgb(80, 15, 23, 42));
            auto pen = gcnew Pen(Accent(), 2.0f);
            try {
                if (ry > imgTop)
                    e->Graphics->FillRectangle(shade, imgLeft, imgTop, imgDispW, ry - imgTop);
                float bottomY = ry + rh;
                float imgBottom = imgTop + imgDispH;
                if (imgBottom > bottomY)
                    e->Graphics->FillRectangle(shade, imgLeft, bottomY, imgDispW, imgBottom - bottomY);
                if (rx > imgLeft)
                    e->Graphics->FillRectangle(shade, imgLeft, ry, rx - imgLeft, rh);
                float rightX = rx + rw;
                float imgRight = imgLeft + imgDispW;
                if (imgRight > rightX)
                    e->Graphics->FillRectangle(shade, rightX, ry, imgRight - rightX, rh);
                e->Graphics->DrawRectangle(pen, rx, ry, rw, rh);
            } finally {
                delete shade;
                delete pen;
            }
        }
    }

    void OnModeChanged(Object^, EventArgs^) {
        if (beforeBox->Image || (sourceBytes && imgWidth > 0 && imgHeight > 0)) {
            RefreshProcessedPreview();
        }
    }

    void SelectFullImage(Object^, EventArgs^) {
        if (!beforeBox->Image || imgWidth <= 0 || imgHeight <= 0) return;
        roiX = 0;
        roiY = 0;
        roiW = imgWidth;
        roiH = imgHeight;
        hasCustomRoi = false;
        dragging = false;
        RefreshProcessedPreview();
        beforeBox->Invalidate();
    }

    void Pick(Object^, EventArgs^) {
        OpenFileDialog d;
        d.Filter = "Receipt image|*.jpg;*.jpeg;*.png";
        if (d.ShowDialog(this) != Windows::Forms::DialogResult::OK) return;
        try {
            LoadPreview(d.FileName);
        } catch (Exception^) {
            MessageBox::Show("เปิดรูปภาพไม่ได้");
        }
    }

    void Next(Object^, EventArgs^) {
        if (!afterBox->Image || !processedPngBytes || processedPngBytes->Length == 0) {
            SetNextEnabled(false);
            if (!beforeBox->Image) {
                MessageBox::Show("กรุณาเลือกรูปภาพก่อน");
            }
            return;
        }
        auto path = IO::Path::Combine(IO::Path::GetTempPath(), Guid::NewGuid().ToString() + ".png");
        try {
            IO::File::WriteAllBytes(path, processedPngBytes);
        } catch (Exception^ e) {
            MessageBox::Show(e->Message);
            return;
        }
        ProcessedImagePath = path;
        Go(Page::Analyze);
    }
 };
}
