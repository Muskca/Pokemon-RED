#include "citra_qt/bootmanager.h"
#include "citra_qt/red_native_widget.h"
#include <QApplication>
#include <QTimer>
#include <cassert>
#include <iostream>
int main(int argc,char**argv){
 QApplication app(argc,argv);
 auto& core=Core::System::GetInstance();
 Settings::values.graphics_api.SetValue(Settings::GraphicsAPI::Software);
 Settings::values.layout_option.SetValue(Settings::LayoutOption::SeparateWindows);
 QWidget host;host.resize(1440,900);
 auto* root=new QHBoxLayout(&host);
 auto s=std::make_shared<RedNative::LiveSession>(0x0004000000055D00ULL);
 auto* panel=new RedNative::NativePanel(&host,s);root->addWidget(panel);
 auto* p=new GRenderWindow(&host,nullptr,core,false);
 auto* b=new GRenderWindow(&host,nullptr,core,true);
 panel->Attach(p,b);
 assert(p->parentWidget()==panel&&b->parentWidget()==panel&&!p->isWindow()&&!b->isWindow());
 assert(p->InitRenderTarget()&&b->InitRenderTarget());
 panel->Begin();host.show();p->show();b->show();app.processEvents();
 auto* layout=panel->layout();assert(layout->count()==2&&p->width()>b->width()&&b->height()>0);
 std::cout<<"OK real GRenderWindow objects and native software targets share one Qt window; size "<<p->width()<<"x"<<p->height()<<" / "<<b->width()<<"x"<<b->height()<<std::endl;
 panel->End();p->ReleaseRenderTarget();b->ReleaseRenderTarget();panel->Detach(p,b);
 assert(p->parentWidget()==nullptr&&b->parentWidget()==nullptr);delete p;delete b;delete panel;
 std::cout<<"OK release and detach native targets"<<std::endl;
 return 0;
}
