#include "platform/RuntimeSecurity.h"
#include <iostream>
#include <string>
#include <string_view>
using namespace glass::runtimeSecurity;
int main(int argc,char** argv){
 int failures=0;
 const auto check=[&](bool good,const char* name){if(!good){std::cerr<<name<<'\n';++failures;}};
 constexpr std::uint64_t t=1800000000000ull;
 constexpr std::uint64_t old=t-60*dayMs;
 const auto row=[](int milestone,std::uint64_t time,std::string channel="Stable",std::string platform="Windows",std::string version={}){
    if(version.empty())version=std::to_string(milestone)+".0.1234.5";
    return "{\"channel\":\""+channel+"\",\"platform\":\""+platform+"\",\"version\":\""+version+"\",\"milestone\":"+std::to_string(milestone)+",\"time\":"+std::to_string(time)+"}";
 };
 check(stableMajor(L"159.0.4402.78")==159,"stable");
 check(sdkBuildCompatible(L"159.0.4402.78",L"1.0.4402.50"),"current SDK build");
 check(!sdkBuildCompatible(L"158.0.4370.33",L"1.0.4402.50"),"older SDK build");
 check(!sdkBuildCompatible(L"159.0.4402.78 beta",L"1.0.4402.50"),"preview rejected");
 check(!sdkBuildCompatible(L"159.0.4402.78",L"1.0.0.0"),"invalid SDK build");
 check(!stableMajor(L"160.0.1.2 beta"),"preview");
 check(!stableMajor(L"159.0.9")&&!stableMajor(L"159.0.1.2.3"),"bad version");
 check(!stableMajor(L"0.0.0.0")&&!stableMajor(L"159.0.0.a"),"bad number");
 check(currentWindowsStableMajor("["+row(159,t)+","+row(160,t-dayMs)+"]",t)==160,"max milestone, not first row");
 check(currentWindowsStableMajor("["+row(160,t)+","+row(162,t,"Beta")+","+row(165,t,"Stable","Linux")+"]",t)==160,"exclude other channels/platforms");
 check(currentWindowsStableMajor("["+row(160,t)+","+row(160,t,"Stable","Windows","999.0.0.0")+"]",t)==160,"exclude mismatched version");
 check(!currentWindowsStableMajor("["+row(160,old)+"]",t),"stale release");
 check(!currentWindowsStableMajor("["+row(160,t+2*dayMs)+"]",t),"future release");
 check(!currentWindowsStableMajor("[]",t)&&!currentWindowsStableMajor("{]",t),"malformed or empty");
 check(referenceFresh({160,t},t+7*dayMs),"cache fresh");
 check(!referenceFresh({160,t},t+7*dayMs+1)&&!referenceFresh({160,t},t-1),"cache stale/clock rollback");
 check(withinStoreEngineWindow(L"158.0.4402.78",{160,t},t),"within 2");
 check(withinStoreEngineWindow(L"160.0.4402.78",{160,t},t),"current");
 check(!withinStoreEngineWindow(L"157.0.4402.78",{160,t},t),"too old");
 check(!withinStoreEngineWindow(L"160.0.4402.78",{160,t},t+8*dayMs),"unknown current baseline");
 // Ordinary direct-download startup may be offline. No cache => no network
 // lookup and no claim of a freshly verified upstream floor.
 const auto absent=std::filesystem::temp_directory_path()/L"Ferari-RuntimeSecurity-Test-NONEXISTENT-084C701F";
 check(!std::filesystem::exists(absent)&&enforceKnownReference(absent,L"159.0.4402.78"),"direct release no cache is offline-compatible");
 check(!knownRuntimeProblem(),"no invented known runtime problem");
 if(argc==2&&std::string_view(argv[1])=="--check-public-source"){
  const auto major=fetchCurrentWindowsStableMajor();
  if(!major){std::cerr<<"Public metadata check unavailable\n";return 2;}
  std::cout<<"Current highest Windows Stable Chromium milestone: "<<*major<<'\n';
 }
 std::cout<<"Runtime security policy checks: "<<(failures?"FAILED":"PASS")<<'\n';
 return failures?1:0;
}
