// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <chrono>
#include <memory>
#include <vector>
#include <algorithm>

namespace PokeLink {
namespace fs = std::filesystem;
inline std::string utf8(const fs::path& p) {
    auto u = p.generic_u8string();
    return {u.begin(),u.end()};
}
inline void require(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}
inline void plain(const fs::path& p) {
    require(!fs::is_symlink(fs::symlink_status(p)), "Enlace no permitido");
}
inline std::string stamp() {
    return std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
}
using Digest = std::string (*)(const fs::path&);
struct Profile {
    fs::path root;
    Digest digest;
    Profile(const fs::path& base, const fs::path& rom, Digest hash) : digest(hash) {
        require(fs::is_regular_file(rom) && fs::file_size(rom)>0,"ROM vacia o inaccesible");
        const auto id = digest(rom);
        require(id.size()==64 && id.find_first_not_of("0123456789abcdef")==std::string::npos,"SHA-256 invalido");
        root = base / id;
        fs::create_directories(base);
        plain(base);
        plain(root);
        fs::create_directories(root);
        require(fs::create_directory(root/"active.lock"),"Perfil en uso o cierre anterior incompleto");
        try {
            for(auto name: {"live","states","backups"}) {
                plain(root/name);
                fs::create_directories(root/name);
            }
            require(!fs::exists(root/"restore.pending"),"Restauracion interrumpida. Revisar restore.pending");
        } catch (...) { release(); throw; }
    }
    Profile(const Profile&) = delete;
    void release() noexcept {
        std::error_code ec;
        fs::remove(root/"active.lock",ec);
    }
    ~Profile(){release();}
    std::string manifest(const fs::path& tree) const {
        plain(tree);
        std::vector<std::string> lines;
        for(const auto& e:fs::recursive_directory_iterator(tree)){
            plain(e.path());
            auto name=utf8(e.path().lexically_relative(tree));
            require(name.find_first_of("\r\n")==std::string::npos,"Nombre invalido");
            if(e.is_directory()) lines.push_back("D "+name);
            else {
                require(e.is_regular_file(),"Archivo especial");
                lines.push_back(digest(e.path())+" "+name);
            }
        }
        std::sort(lines.begin(),lines.end());
        std::string m=utf8(root.filename())+"\n";
        for(auto& line:lines) m+=line+"\n";
        return m;
    }
    fs::path backup() const {
        const auto live=root/"live";
        require(!fs::is_empty(live),"Todavia no hay datos para copiar");
        const auto m=manifest(live);
        const auto key=stamp();
        auto tmp=root/("tmp-"+key);
        require(fs::create_directory(tmp),"No se pudo reservar la copia");
        try {
            fs::copy(live,tmp/"data",fs::copy_options::recursive);
            require(manifest(tmp/"data")==m && manifest(live)==m,"Copia inconsistente");
            std::ofstream f(tmp/"manifest.txt",std::ios::binary);
            f<<m; f.close(); require(bool(f),"No se pudo escribir el manifiesto");
            fs::rename(tmp,root/"backups"/key);
        } catch (...) {std::error_code ec;fs::remove_all(tmp,ec);throw;}
        return root/"backups"/key;
    }
    void restore(const fs::path& src) const {
        plain(src); plain(src/"manifest.txt");
        std::ifstream f(src/"manifest.txt",std::ios::binary);
        const std::string m((std::istreambuf_iterator<char>(f)),{});
        require(!m.empty() && manifest(src/"data")==m,"Copia alterada o de otra ROM");
        auto tmp=root/("import-"+stamp());
        require(!fs::exists(tmp),"Importacion ocupada");
        fs::copy(src/"data",tmp,fs::copy_options::recursive);
        require(manifest(tmp)==m,"Error al verificar la importacion");
        auto live=root/"live", old=root/"restore.pending";
        if (!fs::is_empty(live)) backup();
        fs::rename(live,old);
        try { fs::rename(tmp,live); }
        catch (...) { fs::rename(old,live);throw; }
        fs::rename(old,root/("previous-"+stamp()));
    }
};
inline std::unique_ptr<Profile> active;
inline std::string data(const std::string& fallback){
    return active ? utf8(active->root/"live")+"/" : fallback;
}
inline std::string states(const std::string& fallback){
    return active ? utf8(active->root/"states")+"/" : fallback;
}
}
