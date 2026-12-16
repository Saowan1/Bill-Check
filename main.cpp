#include "MainForm.h"
#include "ImageProcessor.h"
[STAThread]
int main(array<String^>^ args){
    Application::EnableVisualStyles();
    Application::SetCompatibleTextRenderingDefault(false);
    if(args->Length && args[0]=="--test"){
        try {
            auto testForm = gcnew ReceiptOCR::MainForm();
            // Create the parent window before navigating embedded child forms.
            testForm->ShowInTaskbar = false;
            testForm->Opacity = 0;
            try {
                testForm->Show();
                ReceiptOCR::checkOpenCV();
                testForm->Smoke();
            } finally {
                testForm->Close();
                if(!testForm->IsDisposed) delete testForm;
            }
            return 0;
        } catch(Exception^ e){
            IO::File::WriteAllText("test-error.log",e->ToString());
            return 1;
        }
    }
    ReceiptOCR::MainForm form;
    Application::Run(%form);
    return 0;
}
