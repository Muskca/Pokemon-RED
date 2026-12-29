#include "common/red_native_data.h"
#include <cassert>
#include <iostream>
using namespace RedNative;
void W16(Bytes&b,size_t at,unsigned v){pk::put16(b.data()+at,v);}
void W32(Bytes&b,size_t at,U32 v){W16(b,at,v);W16(b,at+2,v>>16);}
void W64(Bytes&b,size_t at,U64 v){W32(b,at,v);W32(b,at+4,v>>32);}
void TagAt(Bytes&b,size_t at,const char*s){memcpy(b.data()+at,s,strlen(s));}
Bytes mon(U32 ec,int species,int hp){
 Bytes d(pk::SLOT);W32(d,0,ec);W16(d,8,species);W16(d,10,17);W32(d,12,112233);d[20]=65;W32(d,24,ec^0x12345678);d[0x1c]=1;W16(d,0x40,'T');W16(d,0x42,'e');W16(d,0x5a,85);d[0x62]=12;d[0xec]=40;W16(d,0xf0,hp);W16(d,0xf2,100);for(int i=0;i<5;i++)W16(d,0xf4+i*2,65+i);W16(d,6,pk::sum(d.data()));auto p=pk::permutation((ec>>13)&31);auto old=d;for(int i=0;i<4;i++)memcpy(d.data()+8+p[i]*pk::BLOCK,old.data()+8+i*pk::BLOCK,pk::BLOCK);pk::crypt(d.data()+8,pk::STORED-8,ec);pk::crypt(d.data()+pk::STORED,pk::SLOT-pk::STORED,ec);return d;}
Bytes ram(U32 addr){Bytes b(RamPartySize);b[0x18]=2;for(int i=0;i<6;i++){int slot=i==0?1:i==1?0:i;W32(b,i*4,addr-HeaderAhead+slot*Stride);W32(b,Lead-HeaderAhead+i*Stride+4,addr+i*Stride);W32(b,Lead-HeaderAhead+i*Stride+8,addr+i*Stride+StatsAt);}for(int i=0;i<2;i++){auto m=mon(0x12340001+(i<<13),i==0?25:6,i==0?40:70);memcpy(b.data()+Lead+i*Stride,m.data(),pk::STORED);memcpy(b.data()+Lead+i*Stride+StatsAt,m.data()+pk::STORED,pk::SLOT-pk::STORED);}return b;}
Bytes make6(int species){Bytes b(0x30+0x178);W32(b,0x10,0x20);W16(b,0x30,species);b[0x32]=3;b[0x33]=6;return b;}
Bytes garc(const std::vector<Bytes>&files){
 size_t hs=0x1c,fato=12+files.size()*4,fatb=12+files.size()*16,data=hs+fato+fatb+12;Bytes b(data);TagAt(b,0,"CRAG");W32(b,4,hs);W32(b,0x10,data);TagAt(b,hs,"OTAF");W32(b,hs+4,fato);W32(b,hs+8,files.size());TagAt(b,hs+fato,"BTAF");W32(b,hs+fato+4,fatb);W32(b,hs+fato+8,files.size());size_t at=hs+fato+12;
 for(auto&f:files){W32(b,at,1);W32(b,at+4,b.size()-data);W32(b,at+8,b.size()-data+f.size());W32(b,at+12,f.size());at+=16;b.insert(b.end(),f.begin(),f.end());}return b;
}
Bytes mini(const char* tag,const std::vector<Bytes>&files){Bytes b(8+files.size()*4);TagAt(b,0,tag);W16(b,2,files.size());for(size_t i=0;i<files.size();i++){W32(b,4+4*i,b.size());b.insert(b.end(),files[i].begin(),files[i].end());}W32(b,4+4*files.size(),b.size());return b;}
Bytes make7(int species){Bytes table(4+0x2c8);for(int i=0;i<2;i++){size_t at=4+i*0x164;table[at]=8;table[at+1]=12;W16(table,at+0xc,species+i);}return mini("EA",{table});}
// Fabricate only metadata and synthetic numeric Pokémon/route records, never a game ROM.
Bytes fs(const std::map<std::string,Bytes>&source){
 struct Node{U32 dir=0;std::map<std::string,Node>children;std::map<std::string,Bytes> files;};Node root;
 for(auto&[name,data]:source){Node*n=&root;size_t at=0;while(true){size_t next=name.find('/',at);if(next==std::string::npos){n->files[name.substr(at)]=data;break;}n=&n->children[name.substr(at,next-at)];at=next+1;}}
 Bytes dirs,files,data;
 std::function<U32(Node&,const std::string&)> add=[&](Node&node,const std::string&name){U32 d=dirs.size();size_t len=name.size()*2;dirs.resize(d+24+((len+3)&~3ULL));W32(dirs,d+4,0xffffffff);W32(dirs,d+8,0xffffffff);W32(dirs,d+12,0xffffffff);W32(dirs,d+20,len);for(size_t i=0;i<name.size();i++)W16(dirs,d+24+2*i,name[i]);U32 prev=0xffffffff;for(auto&[k,c]:node.children){U32 off=add(c,k);if(prev==0xffffffff)W32(dirs,d+8,off);else W32(dirs,prev+4,off);prev=off;}prev=0xffffffff;for(auto&[k,v]:node.files){U32 off=files.size();files.resize(off+32+((2*k.size()+3)&~3ULL));W32(files,off+4,0xffffffff);W64(files,off+8,data.size());W64(files,off+16,v.size());W32(files,off+28,k.size()*2);for(size_t i=0;i<k.size();i++)W16(files,off+32+2*i,k[i]);if(prev==0xffffffff)W32(dirs,d+12,off);else W32(files,prev+4,off);prev=off;data.insert(data.end(),v.begin(),v.end());}return d;};add(root,"");
 Bytes b(0x28);W32(b,0,0x28);W32(b,0xc,b.size());W32(b,0x10,dirs.size());b.insert(b.end(),dirs.begin(),dirs.end());W32(b,0x1c,b.size());W32(b,0x20,files.size());b.insert(b.end(),files.begin(),files.end());W32(b,0x24,b.size());b.insert(b.end(),data.begin(),data.end());return b;
}
ReadAt reader(const Bytes&b){return[&b](U64 at,std::span<Byte> out){if(at>b.size()||out.size()>b.size()-at)return false;memcpy(out.data(),b.data()+at,out.size());return true;};}
int main(){
 auto g=Identify(0x0004000000055D00ULL);auto r=ram(g.parties[0]);int zone=0;
 auto read=[&](U32 a,std::span<Byte>b){if(a==g.parties[0]-Lead&&b.size()==r.size()){std::copy(r.begin(),r.end(),b.begin());return true;}if(a==g.zone&&b.size()==2){pk::put16(b.data(),zone);return true;}return false;};
 auto live=ReadLive(g,read,2);assert(live.valid&&live.party.size()==2&&live.party[0].species==6&&live.party[1].species==25&&live.zone==0);zone=1;assert(ReadLive(g,read,2).zone==1);zone=2;assert(ReadLive(g,read,2).zone==-1);auto corrupt=r;corrupt[0]=0;r=corrupt;assert(!ReadLive(g,read,2).valid);std::cout<<"OK guest party validation, pointer order and automatic map changes\n";
 Bytes zones(112);W16(zones,0x1c,8);W16(zones,56+0x1c,12);auto rom6=fs({{"a/0/1/2",garc({make6(25),make6(6),zones})}});
 Catalog c;assert(c.Init(g,reader(rom6),rom6.size()));assert(c.zones.size()==2&&c.zones[1].place==12);assert(c.ForZone(0)->at(0).species==25&&c.ForZone(1)->at(0).species==6);assert(!c.ForZone(2));std::cout<<"OK RomFS + GARC + XY encounter extraction and exact zone mapping\n";
 Bytes z7(0x54*2),zw(4),world(0x10+8);W32(z7,0x1c,6);W32(z7,0x54+0x1c,10);W32(world,8,0x10);W16(world,0x10,0);W16(world,0x12,1);W16(world,0x14,1);W16(world,0x16,0);
 std::vector<Bytes>wild(22);wild[9]=make7(6);wild[20]=make7(25);auto rom7=fs({{"a/0/7/7",garc({z7,zw})},{"a/0/9/1",garc({mini("WD",{world})})},{"a/0/8/2",garc(wild)}});
 Catalog c7;assert(c7.Init(Identify(0x0004000000164800ULL),reader(rom7),rom7.size()));assert(c7.zones[0].area==1&&c7.zones[1].area==0);assert(c7.ForZone(0)->at(0).species==25&&c7.ForZone(1)->at(0).species==6);assert(c7.ForZone(0)->at(1).species==26);std::cout<<"OK Gen VII zone -> world -> encounter area, day/night tables\n";
 auto lz=LZ11({0x11,0x06,0,0,0x10,'a','b','c',0x20,0x02});assert(std::string(lz.begin(),lz.end())=="abcabc");assert(LZ11({0x11,1,0,0,0x80,0x20,0xff}).empty());std::cout<<"OK bounded LZ11 and malformed input rejection\n";
}
