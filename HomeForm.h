#pragma once
#include "BaseForm.h"
#include "ReceiptRepository.h"

namespace ReceiptOCR {
 public ref class HomeForm : BaseForm {
    DashboardData^ data;
    Button^ add;
    Button^ history;
    ToolTip^ hints;
    String^ failure;
    array<Color>^ palette;
    array<Rectangle>^ hitAreas;
    array<String^>^ details;
    int hovered;
    Color ink, muted, line;

    static String^ Money(Decimal amount) {
        return amount.ToString("N2",Globalization::CultureInfo::InvariantCulture);
    }
    static String^ ThaiDate(DateTime day,String^ format) {
        return day.ToString(format,Globalization::CultureInfo::GetCultureInfo("th-TH"));
    }
    void Write(Graphics^ g, String^ text, int x, int y, int w, int h, int px, Color color,
               bool bold, ContentAlignment align) {
        Drawing::Font font("Leelawadee UI",(float)px,bold? FontStyle::Bold : FontStyle::Regular,GraphicsUnit::Pixel);
        auto flags = TextFormatFlags::VerticalCenter | TextFormatFlags::SingleLine |
                     TextFormatFlags::NoPrefix | TextFormatFlags::EndEllipsis | TextFormatFlags::NoPadding;
        if(align==ContentAlignment::MiddleRight) flags=flags | TextFormatFlags::Right;
        if(align==ContentAlignment::MiddleCenter) flags=flags | TextFormatFlags::HorizontalCenter;
        TextRenderer::DrawText(g,text,%font,Rectangle(x,y,w,h),color,flags);
    }
    void LeftText(Graphics^ g,String^ s,int x,int y,int w,int h,int size,Color c,bool bold) {
        Write(g,s,x,y,w,h,size,c,bold,ContentAlignment::MiddleLeft);
    }
    void Box(Graphics^ g,int x,int y,int w,int h,Color color,int radius) {
        if(w<=0 || h<=0) return;
        int d=Math::Min(Math::Min(w,h),radius*2);
        SolidBrush brush(color);
        if(d<2) { g->FillRectangle(%brush,x,y,w,h); return; }
        Drawing2D::GraphicsPath shape;
        shape.AddArc(x,y,d,d,180,90);
        shape.AddArc(x+w-d,y,d,d,270,90);
        shape.AddArc(x+w-d,y+h-d,d,d,0,90);
        shape.AddArc(x,y+h-d,d,d,90,90);
        shape.CloseFigure();
        g->FillPath(%brush,%shape);
    }
    void Metric(Graphics^ g,int x,int w,String^ label,String^ amount,bool featured) {
        Box(g,x,80,w,94,featured ? Accent() : Color::White,12);
        LeftText(g,label,x+18,91,w-36,26,15,featured?Color::FromArgb(196,236,228):muted,false);
        int size=amount->Length>17 ? 16 : (amount->Length>13 ? 21 : 27);
        LeftText(g,amount,x+18,117,w-36,44,size,featured?Color::White:ink,true);
    }
    void Categories(Graphics^ g,int x,int w,int height) {
        Box(g,x,188,w,height,Color::White,12);
        LeftText(g,"รายจ่ายตามประเภท",x+18,199,w-140,30,18,ink,true);
        Write(g,"สะสมทั้งหมด",x+w-125,199,107,30,13,muted,false,ContentAlignment::MiddleRight);
        int mid=188+height/2+19;
        int diameter=Math::Min(height-92,(w-245));
        int cx=x+diameter/2+29;
        Rectangle ring(cx-diameter/2,mid-diameter/2,diameter,diameter);
        int count=0;
        if(data) for each(Decimal n in data->Summary->ByCategory->Values)
            if(n>Decimal::Zero) count++;
        if(!count) {
            Pen outline(line,19.0f);
            g->DrawEllipse(%outline,ring);
            LeftText(g,failure?"โหลดข้อมูลไม่ได้":"ยังไม่มียอดใช้จ่าย",x+diameter+62,mid-19,w-diameter-72,38,15,muted,false);
        }
        int rowHeight=Math::Min(31,(height-53)/Math::Max(1,count));
        int top=mid-count*rowHeight/2;
        float angle=-90.0f;
        int row=0;
        for(int i=0;i<10 && count;i++) {
            auto amount=data->Summary->ByCategory[(ReceiptCategory)(i+1)];
            if(amount<=Decimal::Zero) continue;
            double ratio=Decimal::ToDouble(amount/data->Summary->Total);
            float arc=(float)(360*ratio);
            Pen stroke(palette[i],20.0f);
            g->DrawArc(%stroke,ring,angle,arc);
            angle+=arc;
            int lx=x+diameter+60, ly=top+row*rowHeight, lw=x+w-lx-15;
            Box(g,lx,ly+rowHeight/2-4,9,9,palette[i],4);
            LeftText(g,CategoryLabels::Thai((ReceiptCategory)(i+1)),lx+16,ly,lw-58,rowHeight,13,ink,false);
            String^ pct=ratio<0.01 ? "<1%" : (ratio*100).ToString("0")+"%";
            Write(g,pct,lx+lw-42,ly,42,rowHeight,14,ink,true,ContentAlignment::MiddleRight);
            hitAreas[i]=Rectangle(lx,ly,lw,rowHeight);
            details[i]=CategoryLabels::Thai((ReceiptCategory)(i+1))+"   ฿"+Money(amount);
            row++;
        }
        Write(g,count.ToString(),ring.X,mid-33,diameter,39,28,ink,true,ContentAlignment::MiddleCenter);
        Write(g,"หมวด",ring.X,mid+4,diameter,24,14,muted,false,ContentAlignment::MiddleCenter);
    }
    void Week(Graphics^ g,int x,int w,int height,DateTime today) {
        Box(g,x,188,w,height,Color::White,12);
        LeftText(g,"รายจ่าย 7 วัน",x+18,199,w-130,30,18,ink,true);
        Write(g,"บาท",x+w-94,199,76,30,13,muted,false,ContentAlignment::MiddleRight);
        Decimal peak=Decimal::Zero, week=Decimal::Zero;
        if(data) for each(Decimal v in data->Daily) {
            peak=Math::Max(peak,v);
            week+=v;
        }
        LeftText(g, failure ? "—" : "รวม ฿"+Money(week),x+18,227,w-36,28,16,Accent(),true);
        int baseline=188+height-45, available=baseline-275;
        int step=(w-28)/7, start=x+(w-step*7)/2;
        Pen guide(line);
        for(int i=0;i<=3;i++) {
            int y=baseline-available*i/3;
            g->DrawLine(%guide,x+15,y,x+w-15,y);
        }
        for(int i=0;i<7;i++) {
            Decimal value=data ? data->Daily[i] : Decimal::Zero;
            int bar=peak>Decimal::Zero ? (int)Math::Round(available*Decimal::ToDouble(value/peak)) : 0;
            int px=start+i*step;
            if(value>Decimal::Zero) {
                bar=Math::Max(bar,3);
                Box(g,px+step/5,baseline-bar,step-2*(step/5),bar,i==6?Accent():Color::FromArgb(107,195,178),5);
                String^ number=value>=Decimal(1000000) ? (value/Decimal(1000000)).ToString("0.#")+"M" :
                    (value>=Decimal(1000) ? (value/Decimal(1000)).ToString("0.#")+"k" : value.ToString("0.##"));
                Write(g,number,px,baseline-bar-20,step,19,12,ink,false,ContentAlignment::MiddleCenter);
            }
            DateTime date=today.AddDays(i-6);
            Write(g,i==6?"วันนี้":ThaiDate(date,"d MMM"),px,baseline+6,step,26,12,i==6?Accent():muted,i==6,ContentAlignment::MiddleCenter);
            hitAreas[10+i]=Rectangle(px,255,step,baseline-220);
            if(data) details[10+i]=ThaiDate(date,"d MMMM yyyy")+"   ฿"+Money(value);
        }
        if(peak==Decimal::Zero)
            Write(g,failure?"โหลดข้อมูลไม่ได้":"ยังไม่มีรายจ่ายในช่วงนี้",x+10,baseline-available/2-18,w-20,32,15,muted,false,ContentAlignment::MiddleCenter);
    }
    void Latest(Graphics^ g,int w,int y,int height) {
        Box(g,28,y,w,height,Color::White,12);
        LeftText(g,"ใบเสร็จล่าสุด",47,y+8,w-200,32,18,ink,true);
        if(!data || !data->Recent->Count) {
            Write(g,failure ? "กลับมาหน้านี้เพื่อลองใหม่" : "ยังไม่มีใบเสร็จ  กด + เพิ่มใบเสร็จ เพื่อเริ่มต้น",
                  48,y+height/2-5,w-40,40,16,muted,false,ContentAlignment::MiddleCenter);
            return;
        }
        int rowHeight=(height-52)/5;
        Pen separator(line);
        for(int i=0;i<data->Recent->Count;i++) {
            auto receipt=data->Recent[i];
            int top=y+45+i*rowHeight;
            int col=28+w/3;
            int cat=(int)receipt->Category-1;
            g->DrawLine(%separator,47,top,w+8,top);
            LeftText(g,receipt->Store,48,top,w/3-28,rowHeight,15,ink,true);
            Box(g,col,top+rowHeight/2-4,9,9,palette[cat],4);
            LeftText(g,CategoryLabels::Thai(receipt->Category),col+17,top,198,rowHeight,14,ink,false);
            LeftText(g,ThaiDate(receipt->Purchased,"d MMM yyyy"),col+220,top,126,rowHeight,14,muted,false);
            Write(g,"฿"+Money(receipt->Amount),col+345,top,w-col-338,rowHeight,15,ink,true,ContentAlignment::MiddleRight);
            hitAreas[17+i]=Rectangle(46,top,w-40,rowHeight);
            details[17+i]=receipt->Store+"   ฿"+Money(receipt->Amount);
        }
    }
 protected:
    virtual void OnPaint(PaintEventArgs^ e) override {
        BaseForm::OnPaint(e);
        auto g=e->Graphics;
        g->SmoothingMode=Drawing2D::SmoothingMode::AntiAlias;
        int w=Math::Max(870,ClientSize.Width)-56;
        int h=Math::Max(720,ClientSize.Height);
        int chartH=268+(h-720)/2;
        int cardW=(w-28)/3;
        int leftW=(int)(w*0.54);
        auto today=data?data->Today:DateTime::Today;
        Array::Clear(hitAreas,0,hitAreas->Length);
        LeftText(g,"ภาพรวมค่าใช้จ่าย",28,10,w-220,40,26,ink,true);
        LeftText(g,failure?failure:ThaiDate(today,"dddd d MMMM yyyy"),29,45,w-205,25,14,
                 failure?Color::Firebrick:muted,false);
        Metric(g,28,cardW,"ใบเสร็จทั้งหมด",data?data->Summary->Count.ToString("N0")+" ใบ":"—",false);
        Metric(g,42+cardW,cardW,"รายจ่ายเดือนนี้",data?"฿"+Money(data->Summary->MonthTotal):"—",true);
        Metric(g,56+2*cardW,w-2*cardW-28,"รายจ่ายสะสม",data?"฿"+Money(data->Summary->Total):"—",false);
        Categories(g,28,leftW,chartH);
        Week(g,42+leftW,w-leftW-14,chartH,today);
        Latest(g,w,202+chartH,h-222-chartH);
    }
    virtual void OnMouseMove(MouseEventArgs^ e) override {
        BaseForm::OnMouseMove(e);
        int index=-1;
        if(data) for(int i=0;i<hitAreas->Length;i++)
            if(hitAreas[i].Contains(e->Location)) { index=i; break; }
        if(index!=hovered) {
            hovered=index;
            hints->SetToolTip(this,index<0?String::Empty:details[index]);
        }
    }
 private:
    void LayoutDashboard(Object^,EventArgs^) {
        int w=Math::Max(870,ClientSize.Width);
        int chartH=268+(Math::Max(720,ClientSize.Height)-720)/2;
        add->SetBounds(w-202,17,174,46);
        history->SetBounds(w-166,208+chartH,126,33);
    }
    void AddReceipt(Object^,EventArgs^) { Go(Page::Upload); }
    void ViewHistory(Object^,EventArgs^) { Go(Page::History); }
 public:
    HomeForm() {
        DoubleBuffered=true;
        ResizeRedraw=true;
        AutoScroll=false;
        ink=ForeColor;
        muted=Color::FromArgb(78,100,117);
        line=Color::FromArgb(227,236,239);
        palette=gcnew array<Color>{Accent(),Color::FromArgb(65,137,215),Color::FromArgb(237,158,49),
            Color::FromArgb(196,84,72),Color::FromArgb(125,98,195),Color::FromArgb(218,106,155),
            Color::FromArgb(62,177,180),Color::FromArgb(122,157,67),Color::FromArgb(104,71,53),Color::SlateGray};

        hints=gcnew ToolTip();
        hitAreas=gcnew array<Rectangle>(22);
        details=gcnew array<String^>(22);
        hovered=-1;
        add=Primary(this,"+  เพิ่มใบเสร็จ",0,0,174);
        add->Click+=gcnew EventHandler(this,&HomeForm::AddReceipt);
        history=Primary(this,"ดูทั้งหมด  →",0,0,126);
        history->BackColor=Color::FromArgb(230,246,241);
        history->ForeColor=Accent();
        history->Click+=gcnew EventHandler(this,&HomeForm::ViewHistory);
        Resize+=gcnew EventHandler(this,&HomeForm::LayoutDashboard);
        LayoutDashboard(nullptr,EventArgs::Empty);
    }
    ~HomeForm() { delete hints; }
    void RefreshDashboard() {
        data=nullptr;
        failure=nullptr;
        hovered=-1;
        hints->SetToolTip(this,String::Empty);
        try { data=ReceiptRepository::GetDashboard(DateTime::Today); }
        catch(Exception^ e) { failure="อ่านข้อมูลไม่ได้ • "+e->Message; }
        Invalidate();
    }
 };
}
