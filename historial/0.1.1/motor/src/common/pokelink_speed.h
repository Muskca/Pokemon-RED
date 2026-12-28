// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace PokeLink {
struct Triggers {
    bool lt=false,rt=false;
    static bool down(bool prev,int value) {return value >= (prev ? 9000 : 18000);}
    int sample(int left,int right,int speed,bool online){
        bool a=down(lt,left),b=down(rt,right);
        int result=speed;
        if(online || (a && b)) result=100;
        else if(a && !lt) result=speed>50 ? speed-25 : 25;
        else if(b && !rt) result=speed>=375 ? 400 : speed+25;
        lt=a;rt=b;
        return result;
    }
};
}
