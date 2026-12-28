// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "citra_qt/pokelink_cloud.h"
#include <QtWidgets>
#include <mutex>
#include <QtNetwork/QNetworkInterface>
#include "citra_qt/game_list_p.h"
#include "network/network.h"
#include "network/room.h"
#include "network/room_member.h"

namespace PokeLink {
inline QString invite(quint32 ip,quint16 port){
    return QStringLiteral("PL-%1-%2").arg(ip,8,16,QLatin1Char('0')).arg(port,4,16,QLatin1Char('0')).toUpper();
}
inline bool decode(QString str,QString& host,quint16& port){
    auto match=QRegularExpression(QStringLiteral("^PL-([0-9A-F]{8})-([0-9A-F]{4})$")).match(str.trimmed().toUpper());
    if(!match.hasMatch()) return false;
    auto ip=match.captured(1).toUInt(nullptr,16);
    port=match.captured(2).toUShort(nullptr,16);
    host=QHostAddress(ip).toString();
    return port && ip && (ip>>24)<224;
}

inline void styleRoom(QDialog* dialog,bool hosting){
    dialog->setWindowTitle(hosting?QObject::tr("PokeLink · Crear sala"):QObject::tr("PokeLink · Conexión directa"));
    dialog->setStyleSheet(QStringLiteral(R"(
QDialog {background:#111925;}
QWidget {color:#eaf3ff; font-size:14px; font-family:"Segoe UI","DejaVu Sans";}
QLineEdit,QTextEdit,QSpinBox,QComboBox,QAbstractItemView {background:#1c293a;border:1px solid #34485f;border-radius:6px;padding:6px;selection-background-color:#25605e;}
QLineEdit:read-only {color:#91b2c6;}
QPushButton {background:#71e2cb;color:#092c2a;font-weight:700;border:none;border-radius:7px;padding:9px 18px;}
QPushButton:disabled {background:#35465a;color:#c8d3e0;}
)"));
    auto set=[dialog](const char* name,QString text){
        if(auto* item=dialog->findChild<QLabel*>(QString::fromLatin1(name)))item->setText(text);
    };
    if(hosting){
        set("label",QObject::tr("Nombre de sala"));set("label_2",QObject::tr("Jugadores"));
        set("label_3",QObject::tr("Juego"));set("label_4",QObject::tr("Puerto"));
        set("label_5",QObject::tr("Contraseña"));set("label_6",QObject::tr("Jugador"));
        set("label_7",QObject::tr("Descripción"));
        if(auto* item=dialog->findChild<QCheckBox*>(QStringLiteral("load_ban_list")))item->setText(QObject::tr("Usar la lista de bloqueos anterior"));
        if(auto* type=dialog->findChild<QComboBox*>(QStringLiteral("host_type"))){
            type->setItemText(0,QObject::tr("Pública"));type->setItemText(1,QObject::tr("No publicada"));
        }
    }else{
        set("label",QObject::tr("Contraseña"));set("label_2",QObject::tr("Dirección IP"));
        set("label_3",QObject::tr("Puerto"));set("label_5",QObject::tr("Jugador"));
    }
    if(auto* b=dialog->findChild<QPushButton*>(hosting?QStringLiteral("host"):QStringLiteral("connect")))
        b->setText(hosting?QObject::tr("Crear sala"):QObject::tr("Conectar"));
    if(auto* field=dialog->findChild<QLineEdit*>(QStringLiteral("password"))){
        field->setEchoMode(QLineEdit::Password);
        field->setPlaceholderText(hosting?QObject::tr("Vacía permite acceso sin clave"):QObject::tr("Si la sala tiene clave"));
    }
    dialog->resize(hosting?740:560,hosting?380:205);
}

class Landscape final : public QWidget {
public:
    using QWidget::QWidget;
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(rect()),16,16);
        p.setClipPath(clip);
        QLinearGradient sky(0,0,width(),height());
        sky.setColorAt(0,QColor(16,34,47));
        sky.setColorAt(1,QColor(39,132,139));
        p.fillRect(rect(),sky);
        p.setPen(Qt::NoPen);
        p.translate(width(),height());
        p.scale(height()/160.,height()/160.);
        p.setBrush(QColor(255,206,120));
        p.drawEllipse(QPointF(-105,-94),34,34);
        for(int layer=0;layer<3;++layer){
            QPainterPath path;
            path.moveTo(-420,0);
            for(int i=0;i<19;++i){
                int x=-414+i*24;
                int y=-22-(2-layer)*16-((i*13+layer*11)%5)*8;
                path.lineTo(x,y);
            }
            path.lineTo(20,0);
            p.fillPath(path,QColor(17,81-layer*17,92-layer*14));
        }
        for(int i=0;i<19;i++){
            const int x=-i*19;
            int h=22+(i*29)%54;
            for(int j=0;j<3;j++){
                int y=-h+j*h/5,w=6+j*4;
                p.setBrush(QColor(11,35,45));
                p.drawPolygon(QPolygonF{QPointF(x,y),QPointF(x-w,y+h*.6),QPointF(x+w,y+h*.6)});
            }
        }
        p.resetTransform();
        QLinearGradient fade(0,0,width(),0);
        fade.setColorAt(0,QColor(16,32,46));
        fade.setColorAt(.43,QColor(16,32,46,245));
        fade.setColorAt(.85,QColor(16,32,46,0));
        p.fillRect(rect(),fade);
    }
};

class Home final : public QWidget {
    QListWidget* list;
    QLineEdit* search;
    QLabel *empty,*title,*caption,*roomName,*players,*count;
    QPushButton *play,*host,*join,*chat,*leave,*copy;
    QString last;
    struct Roster {
        std::mutex mutex;
        Network::RoomInformation info{};
        Network::RoomMember::MemberList members;
        std::string nickname;
    };
    std::shared_ptr<Roster> roster=std::make_shared<Roster>();
    QTimer* refresh;
    QStandardItemModel* model;
    std::function<void(QString)> launch;
public:
    QString selected() const {
        return list->currentItem()?list->currentItem()->data(Qt::UserRole).toString():QString{};
    }
    void updateChoice(){
        const auto path=selected();
        auto f=QFileInfo(path);
        const bool valid=!path.isEmpty() && f.isFile();
        title->setText(QFontMetrics(title->font()).elidedText(valid?f.completeBaseName():tr("Elegí tu juego"),Qt::ElideMiddle,qMax(180,int(width()*.36))));
        title->setToolTip(path);
        caption->setText(!valid?tr("PRIMEROS PASOS"):path==last?tr("ÚLTIMA PARTIDA"):tr("JUEGO SELECCIONADO"));
        play->setText(valid && path==last?tr("Continuar"):tr("Jugar"));
        play->setEnabled(valid);
    }
    void reload(){
        const QString before=selected();
        list->clear();
        QSet<QString> seen;
        last.clear();
        int chosen=-1;
        auto add=[&](const QString& path,const QIcon& icon){
            QFileInfo f(path);
            if(!f.isFile() || seen.contains(path))return;
            seen.insert(path);
            if(!search->text().isEmpty() && !f.fileName().contains(search->text(),Qt::CaseInsensitive))return;
            auto* item=new QListWidgetItem(icon,f.completeBaseName()+QStringLiteral("   ·   ")+f.suffix().toUpper(),list);
            item->setData(Qt::UserRole,path);
            item->setToolTip(path);
            item->setSizeHint(QSize(0,54));
            if(path==before || (chosen<0 && path==last))chosen=list->count()-1;
        };
        QHash<QString,QIcon> icons;
        QStringList paths;
        for(int i=0;i<model->rowCount();i++){
            auto* group=model->item(i,0);
            if(!group) continue;
            for(int j=0;j<group->rowCount();j++){
                auto* row=group->child(j);
                if(!row || row->type()!=int(GameListItemType::Game))continue;
                auto path=row->data(GameListItemPath::FullPathRole).toString();
                if(path.isEmpty())continue;
                paths<<path;
                icons.insert(path,row->icon());
            }
        }
        for(auto path:UISettings::values.recent_files){
            if(!QFileInfo(path).isFile())continue;
            if(last.isEmpty()) last=path;
            add(path,icons.value(path));
        }
        paths.sort(Qt::CaseInsensitive);
        for(auto path:paths)add(path,icons.value(path));
        if(list->count())list->setCurrentRow(qMax(0,chosen));
        count->setText(QString::number(list->count()));
        list->setVisible(list->count()>0);
        empty->setVisible(!list->count());
        empty->setText(search->text().isEmpty()?tr("Tu biblioteca está vacía\n\nUsá + Carpeta para buscar juegos en tu PC."):tr("Sin resultados para esa búsqueda."));
        updateChoice();
    }
    void updateRoom(){
        auto member=Network::GetRoomMember().lock();
        auto server=Network::GetRoom().lock();
        bool roomConnected=member && member->IsConnected();
        bool hosting=server && server->GetState()==Network::Room::State::Open;
        host->setVisible(!roomConnected && !hosting);
        join->setVisible(!roomConnected && !hosting);
        leave->setVisible(roomConnected || hosting);
        chat->setVisible(roomConnected);
        copy->setVisible(hosting);
        if(!roomConnected){
            roomName->setText(hosting?tr("Abriendo sala…"):tr("Fuera de sala"));
            players->setText(tr("Cada jugador elige su ROM. Usá un nombre de jugador distinto en cada PC. Para entrar, pegá el código o indicá IP y puerto."));
            return;
        }
        Network::RoomInformation info;
        Network::RoomMember::MemberList members;
        std::string local;
        {
            std::scoped_lock lock(roster->mutex);
            info=roster->info;
            members=roster->members;
            local=roster->nickname;
        }
        if(!info.member_slots) return;
        roomName->setText(QString::fromStdString(info.name)+QStringLiteral("   %1/%2").arg(int(members.size())).arg(info.member_slots));
        QStringList lines;
        for(const auto& m:members){
            auto name=QString::fromStdString(m.nickname);
            if(m.nickname==local)name+=tr("  (vos)");
            lines<<name+(m.game_info.name.empty()?tr("  ·  En espera"):QStringLiteral("  ·  ")+QString::fromStdString(m.game_info.name));
        }
        players->setText(lines.join(QStringLiteral("\n\n")));
    }
    void copyInvite(){
        auto room=Network::GetRoom().lock();
        if(!room || room->GetState()!=Network::Room::State::Open)return;
        const quint16 port=room->GetRoomInformation().port;
        QStringList ips;
        for(auto ip:QNetworkInterface::allAddresses())
            if(!ip.isLoopback() && ip.protocol()==QAbstractSocket::IPv4Protocol)ips<<ip.toString();
        bool ok=false;
        auto ip=QInputDialog::getItem(this,tr("Invitación directa"),tr("IPv4 accesible desde la otra PC. Puerto UDP %1.\nEl código incluye tu IP. Compartilo solo con gente de confianza.").arg(port),ips,0,true,&ok);
        if(!ok)return;
        auto addr=QHostAddress(ip.trimmed());
        if(addr.protocol()!=QAbstractSocket::IPv4Protocol || addr.isLoopback() || !addr.toIPv4Address() || addr.isMulticast() || !port){
            QMessageBox::warning(this,tr("Invitación"),tr("Revisá la dirección IPv4 y el puerto."));return;
        }
        auto code=invite(addr.toIPv4Address(),port);
        QApplication::clipboard()->setText(code);
        QMessageBox::information(this,tr("Código copiado"),code+tr("\n\nLa contraseña se comparte por separado. El código no abre puertos ni crea un túnel."));
    }
    Home(QStandardItemModel* source,QWidget* parent):QWidget(parent),model(source){
        setObjectName(QStringLiteral("plHome"));
        setAttribute(Qt::WA_StyledBackground);
        setStyleSheet(QStringLiteral(R"(
#plHome { background:#0d121b; }
#plHome QWidget { color:#eff5ff; font-family:"Segoe UI","DejaVu Sans"; font-size:14px; }
#plHome QLabel { background:transparent; }
#plHome #brand { font-size:24px; font-weight:800; }
#plHome #sub { color:#97aabd; font-size:13px; }
#plHome #tag { color:#71e2cb; font-weight:700; font-size:12px; }
#plHome #heroTitle { font-size:24px; font-weight:700; }
#plHome #heading { font-size:18px; font-weight:700; }
#plHome #rail {background:#161f2c; border:1px solid #273444; border-radius:16px;}
#plHome QPushButton, #plHome QLineEdit { background:#202c3d; border:1px solid #324157; padding:9px 13px; border-radius:9px; }
#plHome QPushButton:hover {background:#304159; border-color:#74dbc7;}
#plHome #primary { background:#71e2cb; color:#092c2a; font-weight:700; border:none; padding:10px 21px; }
#plHome #primary:hover {background:#a1fae6;}
#plHome #primary:disabled {background:#33495a; color:#a0b4c3;}
#plHome QListWidget {background:#101722; border:1px solid #283648; border-radius:12px; padding:5px; outline:none;}
#plHome QListWidget::item {padding-left:10px; border-radius:8px;}
#plHome QListWidget::item:hover {background:#1d2c3d;}
#plHome QListWidget::item:selected {background:#1c4146;color:#a1fae6;}
)"));
        auto label=[](QString text,const char* id){
            auto* l=new QLabel(text);l->setTextFormat(Qt::PlainText);
            l->setObjectName(QString::fromLatin1(id));return l;
        };
        auto button=[](QString text,const char* id="btn"){
            auto* b=new QPushButton(text);b->setCursor(Qt::PointingHandCursor);
            b->setObjectName(QString::fromLatin1(id));return b;
        };
        auto* body=new QVBoxLayout(this);body->setContentsMargins(24,16,24,18);body->setSpacing(15);
        auto* nav=new QHBoxLayout;body->addLayout(nav);
        nav->addWidget(label(tr("PokeLink"),"brand"));nav->addSpacing(10);
        nav->addWidget(label(tr("INICIO"),"tag"));nav->addStretch();
        auto* classic=button(tr("Lista clásica"));auto* opts=button(tr("Configuración"));
        auto* accountBtn=button(tr("Cuenta y Drive"));nav->addWidget(accountBtn);
        connect(accountBtn,&QPushButton::clicked,this,[this]{
            try{
                if(PokeLink::active){QMessageBox::information(this,tr("Cuenta"),tr("Detené el juego primero."));return;}
                Cloud::Account panel(selected(),window());panel.exec();
            }catch(const std::exception& e){QMessageBox::warning(this,tr("Cuenta"),QString::fromUtf8(e.what()));}
        });
        nav->addWidget(classic);nav->addWidget(opts);
        auto* row=new QHBoxLayout;row->setSpacing(18);body->addLayout(row,1);
        auto* library=new QVBoxLayout;library->setSpacing(12);row->addLayout(library,1);
        auto* hero=new Landscape;hero->setFixedHeight(152);library->addWidget(hero);
        auto* detail=new QVBoxLayout(hero);detail->setContentsMargins(22,17,16,16);
        caption=label({},"tag");title=label({},"heroTitle");
        title->setMinimumWidth(0);title->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        detail->addWidget(caption);detail->addWidget(title);detail->addStretch();
        auto* buttons=new QHBoxLayout;detail->addLayout(buttons);
        play=button(tr("Jugar"),"primary");auto* open=button(tr("Abrir ROM"));
        buttons->addWidget(play);buttons->addWidget(open);buttons->addStretch();
        auto* tools=new QHBoxLayout;library->addLayout(tools);
        tools->addWidget(label(tr("Biblioteca"),"heading"));count=label({},"tag");tools->addWidget(count);tools->addStretch();
        auto* folder=button(tr("+ Carpeta"));tools->addWidget(folder);
        search=new QLineEdit;search->setPlaceholderText(tr("Buscar por nombre de archivo"));search->setClearButtonEnabled(true);
        library->addWidget(search);
        list=new QListWidget;list->setIconSize(QSize(38,38));list->setTextElideMode(Qt::ElideMiddle);library->addWidget(list,1);
        empty=label({},"sub");empty->setAlignment(Qt::AlignCenter);empty->setWordWrap(true);
        empty->setStyleSheet(QStringLiteral("QLabel#sub {background:#101722;border:1px dashed #34485f;border-radius:12px;padding:20px;}"));
        library->addWidget(empty,1);
        auto* rail=new QFrame;rail->setObjectName(QStringLiteral("rail"));rail->setFixedWidth(274);row->addWidget(rail);
        auto* panel=new QVBoxLayout(rail);panel->setContentsMargins(18,20,18,18);panel->setSpacing(12);
        panel->addWidget(label(tr("MULTIJUGADOR"),"tag"));
        roomName=label({},"heading");roomName->setWordWrap(true);panel->addWidget(roomName);
        auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
        scroll->setStyleSheet(QStringLiteral("background:transparent;"));players=label({},"sub");players->setWordWrap(true);
        players->setAlignment(Qt::AlignTop|Qt::AlignLeft);scroll->setWidget(players);panel->addWidget(scroll,1);
        host=button(tr("Crear sala"),"primary");join=button(tr("Unirse a una sala"));chat=button(tr("Sala y chat"),"primary");
        copy=button(tr("Copiar invitación"));leave=button(tr("Salir de la sala"));
        for(auto* b:{host,join,chat,copy,leave})panel->addWidget(b);
        auto* foot=label(tr("Conexión directa · LAN / VPN"),"sub");panel->addWidget(foot);
        auto link=[](QPushButton* b,const char* key){b->setProperty("plKey",QString::fromLatin1(key));};
        link(classic,"classic");link(opts,"opts");link(folder,"folder");link(open,"open");
        link(host,"host");link(join,"join");link(chat,"chat");link(leave,"leave");
        connect(copy,&QPushButton::clicked,this,[this]{copyInvite();});
        connect(search,&QLineEdit::textChanged,this,[this]{reload();});
        connect(list,&QListWidget::currentRowChanged,this,[this]{updateChoice();});
        connect(list,&QListWidget::itemActivated,this,[this]{play->click();});
        connect(play,&QPushButton::clicked,this,[this]{auto file=selected();if(launch&&!file.isEmpty())launch(file);});
        if(auto peer=Network::GetRoomMember().lock()){
            std::weak_ptr<Network::RoomMember> weak=peer;
            peer->BindOnRoomInformationChanged([weak,cache=roster](const Network::RoomInformation& info){
                if(auto member=weak.lock()){
                    std::scoped_lock lock(cache->mutex);
                    cache->info=info;
                    cache->members=member->GetMemberInformation();
                    cache->nickname=member->GetNickname();
                }
            });
        }
        refresh=new QTimer(this);
        connect(refresh,&QTimer::timeout,this,[this]{if(isVisible())updateRoom();});
        refresh->start(950);
        reload();updateRoom();
    }
    void on(const QString& id,std::function<void()> f){
        for(auto* b:findChildren<QPushButton*>())
            if(b->property("plKey").toString()==id)connect(b,&QPushButton::clicked,this,f);
    }
    void setLaunch(std::function<void(QString)> cb){launch=std::move(cb);}
    void showEvent(QShowEvent* e) override {QWidget::showEvent(e);reload();updateRoom();}
    void resizeEvent(QResizeEvent* e) override {QWidget::resizeEvent(e);updateChoice();}
};
}
