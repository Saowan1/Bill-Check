#pragma once
using namespace System;
using namespace System::Drawing;
using namespace System::Windows::Forms;
namespace ReceiptOCR {
 public enum class Page { Home, Upload, Analyze, History };
 public ref class BaseForm : Form {
 public:
    event Action<Page>^ Navigate;
    void Go(Page page) { Navigate(page); }
    BaseForm() {
        TopLevel=false; FormBorderStyle=Windows::Forms::FormBorderStyle::None;
        Dock=DockStyle::Fill; ClientSize=Drawing::Size(870,720);
        BackColor=Color::FromArgb(243,247,249);
        ForeColor=Color::FromArgb(22,43,61);
        Font=gcnew Drawing::Font("Leelawadee UI",10);
        AutoScroll=true;
    }
    static Color Accent() { return Color::FromArgb(0,114,103); }
    static Label^ Caption(Control^ parent,String^ value,int x,int y,int w,int h,float size,bool bold) {
        auto l=gcnew Label();
        l->Text=value; l->SetBounds(x,y,w,h);
        l->Font=gcnew Drawing::Font("Leelawadee UI",size,bold?FontStyle::Bold:FontStyle::Regular);
        l->TextAlign=ContentAlignment::MiddleLeft;
        parent->Controls->Add(l); return l;
    }
    static Button^ Primary(Control^ parent,String^ value,int x,int y,int w) {
        auto b=gcnew Button(); b->Text=value; b->SetBounds(x,y,w,48);
        b->BackColor=Accent(); b->ForeColor=Color::White;
        b->FlatStyle=FlatStyle::Flat; b->FlatAppearance->BorderSize=0;
        b->Cursor=Cursors::Hand; parent->Controls->Add(b); return b;
    }
 protected:
    void Heading(String^ title,String^ subtitle) {
        Caption(this,title,36,32,760,56,22,true);
        Caption(this,subtitle,38,91,760,36,11,false)->ForeColor=Color::SlateGray;
    }
    Panel^ Card(int x,int y,int w,int h) {
        auto p=gcnew Panel(); p->BackColor=Color::White;
        p->SetBounds(x,y,w,h); Controls->Add(p); return p;
    }
 };
}
