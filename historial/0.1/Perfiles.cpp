// SPDX-License-Identifier: GPL-3.0-or-later
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <bcrypt.h>
#include <shlobj.h>
#include <commdlg.h>
#include "tests.h"
using namespace PokeLink;

std::string sha(const fs::path& p){
    std::ifstream in(p,std::ios::binary);
    require(bool(in),"No se pudo abrir el archivo");
    struct Handles {
        BCRYPT_ALG_HANDLE alg{};
        BCRYPT_HASH_HANDLE h{};
        ~Handles(){if(h) BCryptDestroyHash(h); if(alg) BCryptCloseAlgorithmProvider(alg,0);}
    } ctx;
    require(BCryptOpenAlgorithmProvider(&ctx.alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)==0 &&
        BCryptCreateHash(ctx.alg,&ctx.h,nullptr,0,nullptr,0,0)==0,"SHA-256 no disponible");
    std::vector<unsigned char> buf(1024*1024);
    while(in) {
        in.read(reinterpret_cast<char*>(buf.data()),buf.size());
        if(in.gcount()) require(BCryptHashData(ctx.h,buf.data(),static_cast<ULONG>(in.gcount()),0)==0,"Error de SHA-256");
    }
    unsigned char bytes[32];
    require(in.eof() && !in.bad() && BCryptFinishHash(ctx.h,bytes,32,0)==0,"Lectura incompleta");
    std::string key;
    for(auto b:bytes){key+="0123456789abcdef"[b>>4];key+="0123456789abcdef"[b&15];}
    return key;
}
fs::path pick(bool rom,const fs::path& base={}){
    wchar_t buf[32768]={};
    OPENFILENAMEW f{};
    f.lStructSize=sizeof(f);
    f.lpstrFile=buf;f.nMaxFile=32768;
    f.lpstrTitle=rom?L"Elegi una ROM para identificar su perfil":L"Elegi el manifest.txt de la copia";
    f.lpstrFilter=rom?L"Cartuchos 3DS\0*.3ds;*.cci;*.zcci;*.bcci\0\0":L"Manifiesto\0manifest.txt\0\0";
    f.lpstrInitialDir=base.empty()?nullptr:base.c_str();
    f.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
    if(!GetOpenFileNameW(&f))return {};
    return buf;
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR cmd,int){
    const bool test=std::wstring(cmd)==L"--test";
    try {
        if(test){
            auto dir=fs::temp_directory_path()/("PL-check-"+stamp());
            tests(dir,sha);fs::remove_all(dir);return 0;
        }
        auto rom=pick(true);
        if(rom.empty())return 0;
        wchar_t path[MAX_PATH];
        require(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,path)),"Sin AppData");
        SetCursor(LoadCursorW(nullptr,IDC_WAIT));
        Profile profile(fs::path(path)/"PokeLink"/"Profiles",rom,sha);
        SetCursor(LoadCursorW(nullptr,IDC_ARROW));
        const auto title=rom.filename().wstring();
        const auto body=L"Perfil  "+profile.root.filename().wstring().substr(0,16)+
            (fs::is_empty(profile.root/"live") ? L"   |   Sin partida" : L"   |   Con datos");
        const TASKDIALOG_BUTTON options[]={
            {101,L"Crear copia verificada\nGuardar la partida y abrir la copia."},
            {102,L"Restaurar una copia\nElegir manifest.txt de esta misma ROM."},
            {103,L"Abrir carpeta del perfil\nVer partidas, estados y copias."}};
        TASKDIALOGCONFIG dialog{};
        dialog.cbSize=sizeof(dialog);
        dialog.pszWindowTitle=L"PokeLink   |   Perfiles";
        dialog.dwFlags=TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION;
        dialog.dwCommonButtons=TDCBF_CANCEL_BUTTON;
        dialog.pszMainInstruction=title.c_str();
        dialog.pszContent=body.c_str();
        dialog.cButtons=3;dialog.pButtons=options;dialog.nDefaultButton=103;
        int answer=0;
        require(SUCCEEDED(TaskDialogIndirect(&dialog,&answer,nullptr,nullptr)),"No se pudo abrir el menu");
        if(answer==IDCANCEL)return 0;
        auto dir=profile.root;
        if(answer==101)dir=profile.backup();
        if(answer==102){
            auto src=pick(false,profile.root/"backups");
            if(src.empty() || src.filename()!=L"manifest.txt")return 0;
            if(MessageBoxW(nullptr,L"Se respaldara la partida actual antes de restaurar. Continuar?",L"Confirmar",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return 0;
            profile.restore(src.parent_path());
            MessageBoxW(nullptr,L"Partida restaurada.",L"PokeLink",MB_OK);
        }
        ShellExecuteW(nullptr,L"open",dir.c_str(),nullptr,nullptr,SW_SHOW);
        return 0;
    } catch(const std::exception& e){
        if(!test)MessageBoxA(nullptr,e.what(),"PokeLink | Perfiles",MB_ICONERROR);
        return 1;
    }
}
