#pragma once
#include "common/pokelink.h"
#include "common/pokelink_speed.h"
namespace PokeLink {
inline void tests(const fs::path& dir,Digest hash){
    Triggers pad;
    require(pad.sample(0,20000,100,false)==125,"RT");
    require(pad.sample(0,15000,125,false)==125,"Repeticion");
    require(pad.sample(22000,22000,125,false)==100,"Reset");
    pad.sample(0,0,100,false);
    require(pad.sample(22000,0,100,false)==75,"LT");
    require(pad.sample(0,30000,250,true)==100,"Sala");
    require(fs::create_directory(dir),"Directorio de prueba ocupado");
    auto a=dir/"a.3ds", b=dir/"b.cci", c=dir/"c.cci",base=dir/"Profiles";
    std::ofstream(a)<<"abc"; std::ofstream(b)<<"abd"; fs::copy(a,c);
    require(hash(a)=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","SHA-256");
    auto reject=[](auto fn){try{fn();}catch(const std::exception&){return;}throw std::runtime_error("Falta rechazo");};
    require(data("orig")=="orig" && states("s")=="s","Rutas normales");
    active=std::make_unique<Profile>(base,a,hash);
    auto root=active->root;
    require(data("")==utf8(root/"live")+"/" && states("")==utf8(root/"states")+"/","Rutas de perfil");
    reject([&]{Profile locked(base,c,hash);});
    reject([&]{active->backup();});
    auto save=root/"live"/"Nintendo 3DS"/"title"/"main";
    fs::create_directories(save.parent_path());
    std::ofstream(save)<<"primera";
    auto snapshot=active->backup();
    Profile other(base,b,hash);
    require(other.root!=root,"Colision de perfiles");
    reject([&]{other.restore(snapshot);});
    std::ofstream(save)<<"segunda";
    active->restore(snapshot);
    require(hash(save)==hash(snapshot/"data"/"Nintendo 3DS"/"title"/"main"),"Restauracion");
    require(std::distance(fs::directory_iterator(root/"backups"),fs::directory_iterator{})==2,"Copia previa");
    std::ofstream(snapshot/"data"/"extra")<<"alterado";
    reject([&]{active->restore(snapshot);});
    require(!fs::exists(root/"live"/"extra"),"Cambio al rechazar");
    active.reset();
    Profile again(base,c,hash);
    require(again.root==root,"Cambio de nombre");
}
}
