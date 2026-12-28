// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "common/pokelink.h"
#include <QCryptographicHash>
#include <QStandardPaths>
#include <QFile>
namespace PokeLink {
inline std::string qtHash(const fs::path& p) {
    std::ifstream stream(ioPath(p),std::ios::binary);
    require(stream.is_open(),"No se pudo abrir el archivo");
    QCryptographicHash h(QCryptographicHash::Sha256);
    QByteArray block(256*1024,Qt::Uninitialized);
    while(stream.read(block.data(),block.size()) || stream.gcount()>0)
        h.addData(QByteArrayView(block.constData(),stream.gcount()));
    require(stream.eof() && !stream.bad(),"No se pudo leer el archivo");
    return h.result().toHex().toStdString();
}
inline fs::path baseDir() {
    auto base=QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    require(!base.isEmpty(),"Falta la carpeta de datos");
    return QFile(base).filesystemFileName()/"PokeLink"/"Profiles";
}
inline bool cartridge(const QString& name) {
    for(const auto& ext: {".3ds",".cci",".zcci",".bcci"})
        if(name.endsWith(QString::fromLatin1(ext),Qt::CaseInsensitive)) return true;
    return false;
}
}
