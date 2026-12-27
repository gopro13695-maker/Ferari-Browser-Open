#pragma once
#include "Agent.h"
#include <json.hpp>
namespace glass::helly {
using Json=nlohmann::json;
inline Json decode(std::string_view content){
    if(content.empty() || content.size()>2*1024*1024)return {};
    try {
        bool deep=false;
        auto data=Json::parse(content,[&](int level,Json::parse_event_t,Json&){
            if(level>32)deep=true;
            return !deep;
        },false);
        if(!deep && !data.is_discarded())return data;
    } catch(...) {}
    return {};
}
inline Str field(const Json& j,const std::string& name){
    auto i=j.find(name);
    if(i==j.end() || !i->is_string())return {};
    return wide(i->get_ref<const std::string&>());
}
inline int number(const Json& j,const std::string& name,int fallback=0){
    auto i=j.find(name);
    if(i==j.end() || !i->is_number_integer() || *i < -100000 || *i > 100000)return fallback;
    return i->get<int>();
}
inline Result failure(const Str& info){return {{},info,{}};}
}
