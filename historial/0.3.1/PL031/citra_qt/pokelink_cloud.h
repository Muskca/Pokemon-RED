// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "citra_qt/pokelink_qt.h"
#include <QtWidgets>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QUrlQuery>
#include <QtEndian>
#ifdef _WIN32
#include <windows.h>
#include <dpapi.h>
#pragma comment(lib,"Crypt32.lib")
#endif

namespace PokeLink::Cloud {
inline QString str(const char* s){return QString::fromUtf8(s);}
inline QByteArray sha(const QByteArray& b){return QCryptographicHash::hash(b,QCryptographicHash::Sha256);}
inline QByteArray b64(const QByteArray& b){return b.toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals);}
inline QString nonce(){
    QByteArray bytes;
    for(int i=0;i<10;++i){quint32 v=QRandomGenerator::system()->generate();bytes.append(reinterpret_cast<const char*>(&v),4);}
    return QString::fromLatin1(b64(bytes));
}
inline QByteArray form(const QMap<QString,QString>& args){
    QByteArray result;
    for(auto it=args.cbegin();it!=args.cend();++it){
        if(!result.isEmpty())result.append('&');
        result+=QUrl::toPercentEncoding(it.key())+'='+QUrl::toPercentEncoding(it.value());
    }
    return result;
}
inline void putFile(const QString& path,const QByteArray& body){
    QSaveFile file(path);
    require(file.open(QIODevice::WriteOnly) && file.write(body)==body.size() && file.commit(),"No se pudo guardar el archivo.");
}
inline QByteArray readFile(const QString& path,qint64 limit){
    QFile f(path);
    require(f.open(QIODevice::ReadOnly) && f.size()<=limit,"Archivo inaccesible o demasiado grande.");
    auto bytes=f.read(limit+1);
    require(bytes.size()==f.size() && bytes.size()<=limit && f.error()==QFileDevice::NoError,"Lectura incompleta.");
    return bytes;
}
inline bool safeName(const QString& relative){
    if(relative.isEmpty() || relative.size()>400)return false;
    auto parts=relative.split(QLatin1Char('/'));
    if(parts.size()>25)return false;
    static const QRegularExpression legal(QStringLiteral("^[a-zA-Z0-9_. -]{1,150}\\z"));
    static const QRegularExpression device(QStringLiteral("^(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9]) *($|\\.)"),QRegularExpression::CaseInsensitiveOption);
    for(const auto& part:parts)
        if(!legal.match(part).hasMatch() || part.endsWith(QLatin1Char('.')) || part.endsWith(QLatin1Char(' ')) || device.match(part).hasMatch())return false;
    return true;
}
constexpr int MaxUpload=4800000, MaxArchive=32*1024*1024;
inline QString idFor(const Profile& profile){return QString::fromStdString(utf8(profile.root.filename()));}
inline QByteArray snapshotBytes(const fs::path& path,qint64 limit){
    const auto length=fs::file_size(path);
    require(limit>=0 && length<=static_cast<std::uintmax_t>(limit),"Archivo de partida demasiado grande.");
    std::ifstream stream(path,std::ios::binary);
    QByteArray bytes(static_cast<qsizetype>(length),Qt::Uninitialized);
    require(stream.is_open() && stream.read(bytes.data(),bytes.size()) && stream.peek()==std::char_traits<char>::eof() && !stream.bad(),"Lectura incompleta.");
    return bytes;
}
inline QByteArray pack(const Profile& profile,const fs::path& snapshot){
    auto tree=snapshot/"data";
    auto manifest=snapshotBytes(snapshot/"manifest.txt",1024*1024);
    require(profile.manifest(tree)==manifest.toStdString(),"La partida cambio durante la copia.");
    QJsonArray files;
    qint64 left=20*1024*1024;
    for(const auto& ent:fs::recursive_directory_iterator(tree)){
        plain(ent.path());
        QString rel=QString::fromStdString(utf8(ent.path().lexically_relative(tree)));
        require(safeName(rel) && files.size()<4096,"Carpeta de partida no compatible.");
        QJsonObject row{{str("p"),rel}};
        if(!ent.is_directory()){
            require(ent.is_regular_file(),"Tipo de archivo no valido.");
            auto b=snapshotBytes(ent.path(),left);
            left-=b.size();
            row.insert(str("b"),QString::fromLatin1(b.toBase64()));
        }
        files.append(row);
    }
    QJsonObject payload{{str("format"),1},{str("rom"),idFor(profile)},{str("manifest"),QString::fromUtf8(manifest)},{str("files"),files}};
    auto body=QJsonDocument(payload).toJson(QJsonDocument::Compact);
    require(body.size()<=MaxArchive,"Partida demasiado grande.");
    auto result=qCompress(body,6);
    require(result.size()<=MaxUpload,"La copia comprimida supera 4,8 MB. Se conserva la copia local.");
    return result;
}
inline void unpack(const Profile& profile,const QByteArray& data,const QString& expected,const fs::path& dir){
    require(data.size()>4 && data.size()<=MaxUpload && QString::fromLatin1(sha(data).toHex())==expected,"Copia incompleta o modificada.");
    auto size=qFromBigEndian<quint32>(data.constData());
    require(size>0 && size<=MaxArchive,"Tamano no valido.");
    auto raw=qUncompress(data);
    require(raw.size()==int(size),"Error al descomprimir.");
    auto obj=QJsonDocument::fromJson(raw).object();
    require(obj.value(str("format")).toInt()==1 && obj.value(str("rom")).toString()==idFor(profile),"La copia pertenece a otra ROM.");
    auto files=obj.value(str("files")).toArray();
    require(!files.isEmpty() && files.size()<=4096 && fs::is_empty(dir),"Copia no valida.");
    QSet<QString> seen;
    auto tree=dir/"data";
    fs::create_directory(tree);
    for(const auto& value:files){
        auto row=value.toObject();
        auto rel=row.value(str("p")).toString();
        require(safeName(rel) && !seen.contains(rel.toLower()),"Ruta no valida o duplicada.");
        seen.insert(rel.toLower());
        auto dest=tree/rel.toStdString();
        if(row.contains(str("b"))){
            require(row.value(str("b")).isString(),"Datos de partida no validos.");
            auto b=QByteArray::fromBase64Encoding(row.value(str("b")).toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
            require(bool(b) && !fs::exists(dest),"Datos de partida no validos.");
            fs::create_directories(dest.parent_path());
            putFile(QString::fromStdString(utf8(dest)),b.decoded);
        }else fs::create_directories(dest);
    }
    auto manifest=obj.value(str("manifest")).toString().toUtf8();
    require(profile.manifest(tree)==manifest.toStdString(),"La verificacion de los archivos fallo.");
    putFile(QString::fromStdString(utf8(dir/"manifest.txt")),manifest);
}
inline QByteArray protect(const QByteArray& input,bool encrypt){
#ifdef _WIN32
    DATA_BLOB src{static_cast<DWORD>(input.size()),reinterpret_cast<BYTE*>(const_cast<char*>(input.constData()))},dst{};
    BOOL ok=encrypt?CryptProtectData(&src,L"PokeLink",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&dst)
                   :CryptUnprotectData(&src,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&dst);
    require(ok!=FALSE,"Windows no pudo acceder a la sesion. Volve a conectar Google.");
    QByteArray result(reinterpret_cast<char*>(dst.pbData),dst.cbData);
    SecureZeroMemory(dst.pbData,dst.cbData);LocalFree(dst.pbData);return result;
#else
    Q_UNUSED(input);Q_UNUSED(encrypt);
    throw std::runtime_error("La sesion persistente requiere Windows.");
#endif
}
inline QJsonObject desktop(const QByteArray& raw){
    const auto obj=QJsonDocument::fromJson(raw).object().value(str("installed")).toObject();
    require(obj.value(str("client_id")).toString().endsWith(str(".apps.googleusercontent.com")) && !obj.value(str("client_secret")).toString().isEmpty(),"Elegi el JSON de un cliente OAuth de escritorio de Google.");
    return obj;
}
inline QString location(){
    QString dir=QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    require(!dir.isEmpty(),"No hay directorio de datos.");
    dir+=str("/PokeLink/Google/")+QString::fromLatin1(sha(QCoreApplication::applicationDirPath().toUtf8()).toHex().left(20));
    require(QDir().mkpath(dir),"No se pudo abrir la carpeta de cuenta.");
    return dir;
}
inline QString tokenPath(){return location()+str("/sesion.bin");}
inline QString configPath(){return location()+str("/desktop.json");}
inline QString drive(){return str("https://www.googleapis.com/drive/v3/files");}
inline QString scope(){return str("https://www.googleapis.com/auth/drive.appdata");}
inline QString identifier(const QString& sub){return QString::fromLatin1(sha((str("PokeLink:v1:")+sub).toUtf8()).toHex().left(16).toUpper());}
inline QString oauthUrl(const QString& client,const QString& redirect,const QString& state,const QString& verifier){
    auto query=form({{str("client_id"),client},{str("redirect_uri"),redirect},{str("response_type"),str("code")},
     {str("scope"),str("openid email ")+scope()},{str("code_challenge"),QString::fromLatin1(b64(sha(verifier.toLatin1())))},
     {str("code_challenge_method"),str("S256")},{str("state"),state},{str("access_type"),str("offline")},{str("prompt"),str("select_account consent")}});
    return str("https://accounts.google.com/o/oauth2/v2/auth?")+QString::fromLatin1(query);
}
class Account final : public QDialog {
    QNetworkAccessManager net;
    QTcpServer loop;
    QTimer expiry;
    QJsonObject cfg;
    QString token,subject,mail,rom,verifier,state,redirect,refresh,previous;
    QPushButton *setup,*login,*logout,*upload,*list,*restore,*saveName;
    QLabel *identity,*status,*source;
    QLineEdit* trainer;
    QListWidget* history;
    QCheckBox* remember;
    bool working=false;
    using Handler=std::function<void(QByteArray)>;
    void controls(){
        const bool ready=!token.isEmpty()&&!subject.isEmpty();
        login->setEnabled(!working && !ready && !cfg.isEmpty());
        setup->setEnabled(!working && !ready);
        logout->setEnabled(!working && (ready || QFileInfo::exists(tokenPath())));
        remember->setEnabled(!working && !ready);
        upload->setEnabled(!working && ready && !rom.isEmpty());
        list->setEnabled(upload->isEnabled());
        restore->setEnabled(list->isEnabled() && history->currentItem());
        trainer->setEnabled(!working && ready);
        saveName->setEnabled(!working && ready);
        identity->setText(ready?mail+str("    ·    PL-")+identifier(subject):tr("Modo local"));
    }
    void showStatus(QString msg,bool busy=false){
        working=busy;status->setText(msg);controls();
    }
    template<class F>void guard(F f){
        try{f();}catch(const std::exception& e){showStatus(QString::fromUtf8(e.what()));}
    }
    void request(const QUrl& url,Handler done,const QByteArray& body={},const QByteArray& mime={},bool auth=true,qint64 cap=MaxUpload){
        require(url.scheme()==str("https"),"Solo se admite HTTPS.");
        QNetworkRequest req(url);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
        req.setTransferTimeout(30000);
        if(auth)req.setRawHeader("Authorization","Bearer "+token.toLatin1());
        if(!mime.isEmpty())req.setRawHeader("Content-Type",mime);
        QNetworkReply* r=body.isEmpty()?net.get(req):net.post(req,body);
        connect(r,&QIODevice::readyRead,r,[r,cap]{if(r->bytesAvailable()>cap)r->abort();});
        connect(r,&QNetworkReply::finished,this,[this,r,done,cap]{
            r->deleteLater();
            guard([&]{
                int code=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                if(r->error()!=QNetworkReply::NoError || code<200 || code>=300){
                    if(code==400 || code==401){
                        token.clear();subject.clear();history->clear();
                        showStatus(tr("Google rechazó la solicitud (%1). Revisá el cliente o volvé a conectar.").arg(code));
                    }else if(code==403)showStatus(tr("Acceso denegado. Revisá Drive API, los permisos y los usuarios de prueba."));
                    else showStatus(tr("No se completó la operación (%1). Verificá la conexión y consultá el historial antes de repetir.").arg(code));
                    return;
                }
                auto bytes=r->readAll();
                require(bytes.size()<=cap,"Respuesta demasiado grande.");
                done(bytes);
            });
        });
    }
    void exchange(QMap<QString,QString> args){
        showStatus(tr("Verificando la cuenta con Google…"),true);
        args.insert(str("client_id"),cfg.value(str("client_id")).toString());
        args.insert(str("client_secret"),cfg.value(str("client_secret")).toString());
        request(QUrl(str("https://oauth2.googleapis.com/token")),[this](QByteArray data){
            auto response=QJsonDocument::fromJson(data).object();
            token=response.value(str("access_token")).toString();
            require(!token.isEmpty() && !token.contains(QLatin1Char('\n')) && !token.contains(QLatin1Char('\r')),"Google no devolvio una sesion valida.");
            auto granted=response.value(str("scope")).toString();
            require(granted.isEmpty() || granted.split(QLatin1Char(' ')).contains(scope()),"Falta permiso para la carpeta privada de Drive.");
            if(response.contains(str("refresh_token")))refresh=response.value(str("refresh_token")).toString();
            request(QUrl(str("https://openidconnect.googleapis.com/v1/userinfo")),[this](QByteArray bytes){
                auto user=QJsonDocument::fromJson(bytes).object();
                auto sub=user.value(str("sub")).toString();
                require(!sub.isEmpty() && (previous.isEmpty() || previous==sub) && user.value(str("email_verified")).toBool(),"No se pudo verificar la identidad de Google.");
                mail=user.value(str("email")).toString();subject=sub;
                trainer->setText(QSettings().value(str("PokeLink/Trainer/")+identifier(subject)).toString());
                if(remember->isChecked() && !refresh.isEmpty()){
                    QJsonObject secrets{{str("refresh"),refresh},{str("sub"),sub},{str("client"),cfg.value(str("client_id"))}};
                    putFile(tokenPath(),protect(QJsonDocument(secrets).toJson(QJsonDocument::Compact),true));
                }
                showStatus(remember->isChecked() && !refresh.isEmpty()?tr("Cuenta conectada. Elegí una acción para esta ROM."):tr("Cuenta conectada hasta cerrar este panel."));
            });
        },form(args),"application/x-www-form-urlencoded",false);
    }
    void start(){
        require(loop.listen(QHostAddress::LocalHost,0),"No se pudo iniciar el retorno local de Google.");
        state=nonce();verifier=nonce();
        redirect=str("http://127.0.0.1:%1/").arg(loop.serverPort());
        refresh.clear();previous.clear();
        if(QFileInfo::exists(tokenPath()) && !QFile::remove(tokenPath())){loop.close();throw std::runtime_error("No se pudo quitar la sesion anterior.");}
        expiry.start(180000);
        showStatus(tr("Completá el acceso en tu navegador. Podés cancelar cerrando este panel."),true);
        if(!QDesktopServices::openUrl(QUrl(oauthUrl(cfg.value(str("client_id")).toString(),redirect,state,verifier)))){
            expiry.stop();loop.close();showStatus(tr("No se pudo abrir el navegador."));
        }
    }
    void incoming(){
        while(loop.hasPendingConnections()){
            auto* s=loop.nextPendingConnection();
            connect(s,&QTcpSocket::disconnected,s,&QObject::deleteLater);
            s->setReadBufferSize(16384);
            QTimer::singleShot(7000,s,[s]{s->abort();});
            connect(s,&QTcpSocket::readyRead,this,[this,s]{
                if(!s->canReadLine())return;
                const auto fields=s->readLine().trimmed().split(' ');
                const QUrl target=QUrl::fromEncoded(fields.value(1),QUrl::StrictMode);
                QUrlQuery query(target);
                const bool ok=loop.isListening() && fields.value(0)=="GET" && target.path()==str("/") && !state.isEmpty() &&
                    query.queryItemValue(str("state"),QUrl::FullyDecoded)==state;
                if(!ok){s->write("HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\n");s->disconnectFromHost();return;}
                s->write("HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\n\r\nVolver a PokeLink para ver el resultado. Ya podes cerrar esta ventana.");
                s->disconnectFromHost();expiry.stop();loop.close();state.clear();
                auto code=query.queryItemValue(str("code"),QUrl::FullyDecoded);
                if(code.isEmpty()){showStatus(tr("Acceso cancelado o denegado."));return;}
                guard([&]{exchange({{str("code"),code},{str("code_verifier"),verifier},{str("redirect_uri"),redirect},{str("grant_type"),str("authorization_code")}});});
            });
        }
    }
    std::unique_ptr<Profile> selectedProfile(){
        require(!PokeLink::active && cartridge(rom),"Detene el juego y selecciona un cartucho valido.");
        return std::make_unique<Profile>(baseDir(),QFile(rom).filesystemFileName(),qtHash);
    }
    void uploadSave(){
        if(QMessageBox::question(this,tr("Nueva copia"),tr("¿Subir la partida local de %1 a %2? El guardado local se comparte entre cuentas de este equipo.").arg(QFileInfo(rom).fileName(),mail),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        auto profile=selectedProfile();
        auto packed=pack(*profile,profile->backup());
        QString key=idFor(*profile);
        QString digest=QString::fromLatin1(sha(packed).toHex());
        QJsonObject props{{str("rom"),key},{str("sha"),digest},{str("v"),str("1")}};
        QJsonObject meta{{str("name"),QString(str("PL-")+key.left(12)+str("-")+QString::number(QDateTime::currentMSecsSinceEpoch())+str(".pls"))},
            {str("parents"),QJsonArray{str("appDataFolder")}},{str("appProperties"),props}};
        QByteArray boundary=nonce().toLatin1();
        QByteArray body="--"+boundary+"\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n"+QJsonDocument(meta).toJson(QJsonDocument::Compact)
            +"\r\n--"+boundary+"\r\nContent-Type: application/octet-stream\r\n\r\n"+packed+"\r\n--"+boundary+"--\r\n";
        showStatus(tr("Subiendo una nueva versión…"),true);
        request(QUrl(str("https://www.googleapis.com/upload/drive/v3/files?uploadType=multipart&fields=id,size,sha256Checksum")),[this,digest](QByteArray data){
            auto obj=QJsonDocument::fromJson(data).object();
            require(!obj.value(str("id")).toString().isEmpty() && obj.value(str("sha256Checksum")).toString().toLower()==digest,"No se pudo verificar la copia remota. Consulta el historial.");
            showStatus(tr("Copia verificada en Drive. Actualizá el historial para verla."));
        },body,"multipart/related; boundary="+boundary);
    }
    void versions(){
        auto profile=selectedProfile();
        auto key=idFor(*profile);
        history->clear();
        auto params=form({{str("spaces"),str("appDataFolder")},{str("q"),str("trashed=false and appProperties has { key='rom' and value='")+key+str("' }")},
            {str("orderBy"),str("createdTime desc")},{str("pageSize"),str("100")},{str("fields"),str("files(id,createdTime,size,appProperties,sha256Checksum),nextPageToken")}});
        showStatus(tr("Buscando versiones…"),true);
        request(QUrl(str("https://www.googleapis.com/drive/v3/files?")+QString::fromLatin1(params)),[this,key](QByteArray bytes){
            auto doc=QJsonDocument::fromJson(bytes).object();
            require(doc.value(str("files")).isArray(),"Respuesta inesperada de Drive.");
            for(auto value:doc.value(str("files")).toArray()){
                auto file=value.toObject();auto props=file.value(str("appProperties")).toObject();
                auto id=file.value(str("id")).toString();auto digest=props.value(str("sha")).toString();
                if(props.value(str("rom")).toString()!=key || props.value(str("v")).toString()!=str("1") ||
                   digest.isEmpty() || digest!=file.value(str("sha256Checksum")).toString().toLower() ||
                   !QRegularExpression(str("^[A-Za-z0-9_-]+$")).match(id).hasMatch())continue;
                auto date=QDateTime::fromString(file.value(str("createdTime")).toString(),Qt::ISODate).toLocalTime();
                auto* item=new QListWidgetItem(date.toString(str("dd/MM/yyyy   HH:mm:ss"))+str("     ·     ")+QLocale().formattedDataSize(file.value(str("size")).toString().toLongLong()),history);
                item->setData(Qt::UserRole,id);item->setData(Qt::UserRole+1,digest);
            }
            showStatus(history->count()?tr("Elegí una versión para restaurar. Se muestran hasta 100 copias recientes."):tr("Sin copias verificables para esta ROM."));
        });
    }
    void restoreSave(){
        auto* entry=history->currentItem();if(!entry)return;
        auto id=entry->data(Qt::UserRole).toString(),digest=entry->data(Qt::UserRole+1).toString();
        if(QMessageBox::question(this,tr("Restaurar partida"),tr("¿Reemplazar la partida local de %1 con la versión %2? Se respaldará la actual si tiene datos.").arg(QFileInfo(rom).fileName(),entry->text()),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        showStatus(tr("Verificando la copia antes de restaurar…"),true);
        request(QUrl(drive()+str("/")+id+str("?alt=media")),[this,digest](QByteArray data){
            auto profile=selectedProfile();
            QTemporaryDir temp;
            require(temp.isValid(),"No se pudo crear el directorio temporal.");
            auto path=QFile(temp.path()).filesystemFileName();
            unpack(*profile,data,digest,path);
            profile->restore(path);
            showStatus(tr("Partida restaurada. Abrí el juego y continuá desde su menú."));
        });
    }
public:
    Account(QString selected,QWidget* parent):QDialog(parent),rom(std::move(selected)){
        if(!cartridge(rom))rom.clear();
        setWindowTitle(tr("PokeLink · Cuenta y Drive"));
        resize(625,470);
        setStyleSheet(str("QDialog{background:#101723} QLabel,QCheckBox{color:#dce6f1} QPushButton,QListWidget,QLineEdit{background:#203044;color:#e8eff7;border:1px solid #344559;border-radius:6px;padding:8px} QPushButton:hover{border-color:#5cdecc} QPushButton:disabled,QLineEdit:disabled{color:#8291a3} QListWidget::item:selected{background:#29655f}"));
        auto* box=new QVBoxLayout(this);
        box->setSpacing(10);
        auto label=[box](){auto* l=new QLabel;l->setTextFormat(Qt::PlainText);l->setWordWrap(true);box->addWidget(l);return l;};
        auto row=[box](){auto* h=new QHBoxLayout;box->addLayout(h);return h;};
        auto btn=[](QHBoxLayout* h,QString t){auto* b=new QPushButton(t);b->setAutoDefault(false);h->addWidget(b);return b;};
        identity=label();identity->setStyleSheet(str("font-size:16px;color:#69dece;font-weight:bold"));
        auto* authRow=row();
        setup=btn(authRow,tr("Importar JSON"));login=btn(authRow,tr("Ingresar con Google"));logout=btn(authRow,tr("Cerrar sesión"));
        remember=new QCheckBox(tr("Recordar en este usuario de Windows"));box->addWidget(remember);
#ifndef _WIN32
        remember->hide();
#endif
        auto* aliasRow=row();trainer=new QLineEdit;trainer->setMaxLength(20);trainer->setPlaceholderText(tr("Alias local de PokeLink"));aliasRow->addWidget(trainer);
        saveName=btn(aliasRow,tr("Guardar alias"));
        source=label();source->setText(rom.isEmpty()?tr("Seleccioná una ROM en la biblioteca para gestionar copias."):tr("Partida local · %1").arg(QFileInfo(rom).fileName()));
        auto* actions=row();upload=btn(actions,tr("Subir copia"));list=btn(actions,tr("Ver copias en Drive"));restore=btn(actions,tr("Restaurar selección"));
        history=new QListWidget;box->addWidget(history);
        status=label();status->setMinimumHeight(45);
        expiry.setSingleShot(true);
        connect(&expiry,&QTimer::timeout,this,[this]{loop.close();state.clear();showStatus(tr("El acceso venció. Volvé a intentarlo."));});
        connect(&loop,&QTcpServer::newConnection,this,&Account::incoming);
        connect(history,&QListWidget::currentRowChanged,this,[this]{controls();});
        connect(setup,&QPushButton::clicked,this,[this]{guard([this]{
            auto path=QFileDialog::getOpenFileName(this,tr("Cliente OAuth de escritorio"),{},str("JSON (*.json)"));
            if(path.isEmpty())return;
            auto raw=readFile(path,65536);auto client=desktop(raw);
            putFile(configPath(),raw);cfg=client;showStatus(tr("Cliente configurado. Ingresá con Google."));
        });});
        connect(login,&QPushButton::clicked,this,[this]{guard([this]{start();});});
        connect(upload,&QPushButton::clicked,this,[this]{guard([this]{uploadSave();});});
        connect(list,&QPushButton::clicked,this,[this]{guard([this]{versions();});});
        connect(restore,&QPushButton::clicked,this,[this]{guard([this]{restoreSave();});});
        connect(saveName,&QPushButton::clicked,this,[this]{
            QSettings settings;settings.setValue(str("PokeLink/Trainer/")+identifier(subject),trainer->text().trimmed());settings.sync();
            showStatus(settings.status()==QSettings::NoError?tr("Alias guardado en este equipo."):tr("No se pudo guardar el alias."));
        });
        connect(logout,&QPushButton::clicked,this,[this]{
            token.clear();subject.clear();mail.clear();refresh.clear();previous.clear();history->clear();trainer->clear();
            showStatus(!QFileInfo::exists(tokenPath())||QFile::remove(tokenPath())?tr("Sesión local cerrada."):tr("No se pudo eliminar la sesión del disco."));
        });
        (void)location();
        guard([this]{
            if(!QFileInfo::exists(configPath())){showStatus(tr("Importá el JSON de escritorio de Google Cloud para empezar. Las copias son manuales."));return;}
            cfg=desktop(readFile(configPath(),65536));
            showStatus(tr("Ingresá para guardar y recuperar copias privadas."));
            if(QFileInfo::exists(tokenPath())){
                auto o=QJsonDocument::fromJson(protect(readFile(tokenPath(),65536),false)).object();
                require(o.value(str("client"))==cfg.value(str("client_id")),"Cambio el cliente. Inicia sesion nuevamente.");
                previous=o.value(str("sub")).toString();refresh=o.value(str("refresh")).toString();
                require(!previous.isEmpty()&&!refresh.isEmpty(),"Sesion invalida.");
                remember->setChecked(true);
                exchange({{str("grant_type"),str("refresh_token")},{str("refresh_token"),refresh}});
            }
        });
    }
};
}
