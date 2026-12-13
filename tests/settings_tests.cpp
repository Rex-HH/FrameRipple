#include "config/settings.hpp"
#include <iostream>
#include <stdexcept>

using namespace ripple;
void check(bool ok){if(!ok)throw std::runtime_error("settings contract failed");}
int main()try{
    auto cfg=defaults();
    check(cfg.tiles.size()==9 && cfg.game[0].key=="gpu.busy");
    check(cfg.target==144 && cfg.hz==4 && !cfg.light);
    check(!cfg.archive);
    auto s=encodeDefault();
    check(parseSettings(s.substr(0,1)+"\"archive\":true,"+s.substr(1)).archive);
    auto change=[&](std::string key,std::string value){
        auto copy=s;
        auto at=copy.find(key);
        check(at!=std::string::npos);
        copy.replace(at,key.size(),value);
        return copy;
    };
    auto invalid=[&](std::string key,std::string value){
        try{auto t=parseSettings(change(key,value));(void)t;}
        catch(const std::exception&){return;}
        throw std::runtime_error("invalid data accepted");
    };
    invalid("gpu.busy","unknown");
    invalid("\"x\":48","\"x\":-20");
    invalid("\"y\":128","\"y\":1199");
    invalid("\"kind\":\"line\"","\"kind\":\"code\"");
    invalid("\"w\":574","\"w\":7000");
    invalid("\"version\":1","\"version\":2");
    invalid("\"target\":144","\"target\":0");
    invalid("\"background\":\"\"","\"background\":\"bad\"");
    auto alternate=parseSettings(change("ocean","ice"));
    check(alternate.light);
    check(parseSettings(change("gpu.busy","cpu.thread.0")).tiles[0].metric.key=="cpu.thread.0");
    std::cout<<"OK\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
