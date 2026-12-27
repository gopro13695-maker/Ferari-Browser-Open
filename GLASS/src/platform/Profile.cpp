#include "Profile.h"
#include <fstream>
#include <shlobj.h>
#include <chrono>
#include <cwctype>
namespace glass {
namespace {
constexpr auto marker=L"GLASS-TRANSIENT-v1";
constexpr auto identity=L"GLASS-ENGINE-PID";
ULONGLONG born(HANDLE h){
    FILETIME creation{},exit{},kernel{},user{};
    if(!GetProcessTimes(h,&creation,&exit,&kernel,&user))return 0;
    return (ULONGLONG(creation.dwHighDateTime)<<32)|creation.dwLowDateTime;
}
DWORD engine(const std::shared_ptr<Profile>& p){
    for(auto& [pid,kind]:wv::processes(p->environment.Get()))
        if(kind==COREWEBVIEW2_PROCESS_KIND_BROWSER)return pid;
    return 0;
}
void rememberBrowser(const std::shared_ptr<Profile>& p){
    DWORD pid=engine(p);
    if(!pid)return;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return;
    auto time=born(process);
    CloseHandle(process);
    auto file=p->home.parent_path()/identity;
    if(time){
        auto msg=std::to_string(pid)+' '+std::to_string(time);
        auto h=CreateFile(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(h!=INVALID_HANDLE_VALUE){
            DWORD wrote{};
            WriteFile(h,msg.data(),(DWORD)msg.size(),&wrote,nullptr);CloseHandle(h);
        }
    }
}
bool ordinaryFolder(const fs::path& p) {
    DWORD a=GetFileAttributes(p.c_str());
    return a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_DIRECTORY) && !(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
bool validName(const std::wstring& name) {
    if(name.size()!=38 || name[0]!=L'{' || name.back()!=L'}')return false;
    GUID id{};
    return CLSIDFromString(name.c_str(),&id)==S_OK;
}
std::string stamp(const fs::path& p){return "GLASS WebView2 InPrivate v1 "+p.filename().string();}
bool tagged(const fs::path& p){
    if(!ordinaryFolder(p) || !validName(p.filename().wstring()))return false;
    DWORD a=GetFileAttributes((p/marker).c_str());
    if(a==INVALID_FILE_ATTRIBUTES || (a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return false;
    std::ifstream in(p/marker,std::ios::binary);
    std::string s;std::getline(in,s);
    return in && s==stamp(p);
}
bool discard(const fs::path& folder,const fs::path& p){
    if(p.parent_path()!=folder || !ordinaryFolder(folder) || !tagged(p))return false;
    std::error_code ec;
    // Refuse to traverse any link, including a junction inside a browser profile.
    for(fs::recursive_directory_iterator it(p,ec),end;!ec && it!=end;it.increment(ec)){
        auto attr=GetFileAttributes(it->path().c_str());
        if(attr==INVALID_FILE_ATTRIBUTES || (attr&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    }
    if(ec)return false;
    for(fs::directory_iterator it(p,ec),end;!ec && it!=end;it.increment(ec)){
        if(it->path().filename()!=marker)fs::remove_all(it->path(),ec);
        if(ec)return false;
    }
    if(ec)return false;
    fs::remove(p/marker,ec);
    return !ec && fs::remove(p,ec) && !ec;
}
void clean(const fs::path& folder,const fs::path& p, DWORD browser=0){
    ULONGLONG expected=0;
    if(!browser){
        auto record=p/identity;
        DWORD flags=GetFileAttributes(record.c_str());
        if(flags!=INVALID_FILE_ATTRIBUTES){
            if(flags&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))return;
            std::ifstream in(record);
            if(!(in>>browser>>expected) || !browser || !expected)return;
        }
    }
    if(browser){
        HANDLE process=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,browser);
        if(process){
            auto actual=born(process);
            if(!actual){CloseHandle(process);return;}
            auto status=expected && actual!=expected?WAIT_OBJECT_0:WaitForSingleObject(process,22000);CloseHandle(process);
            if(status!=WAIT_OBJECT_0)return;
        }else if(GetLastError()!=ERROR_INVALID_PARAMETER)return;
    }
    for(int tryNo=0;tryNo<20;tryNo++) {
        try {
            if(!tagged(p) || discard(folder,p))return;
        }catch(...){return;}
        std::this_thread::sleep_for(std::chrono::milliseconds(350));
    }
}
}
fs::path localRoot() {
    wv::Text local;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local.p)))return {};
    return fs::path(local.str())/L"GlassBrowser";
}
std::wstring token(){
    GUID g{};wchar_t text[40]{};
    if(FAILED(CoCreateGuid(&g)) || !StringFromGUID2(g,text,40))return {};
    return text;
}
bool Profiles::acquire(const fs::path& dir) {
    if(dir.empty() || !dir.is_absolute())return false;
    std::error_code ec;
    base=dir;
    fs::create_directories(base,ec);
    if(ec || !ordinaryFolder(base))return false;
    lock=CreateFile((base/L"instance.lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL,nullptr);
    if(lock==INVALID_HANDLE_VALUE)return false;
    fs::create_directories(base/L"Engine",ec);
    if(ec || !ordinaryFolder(base/L"Engine"))return false;
    auto folder=base/L"Private";
    fs::create_directories(folder,ec);
    if(ec || !ordinaryFolder(folder))return false;
    std::vector<fs::path> retired;
    for(fs::directory_iterator it(folder,ec),end;!ec && it!=end;it.increment(ec))
        if(tagged(it->path()))retired.push_back(it->path());
    if(!retired.empty()){
        ++tasks;
        workers.emplace_back([this,folder,list=std::move(retired)]{
            for(auto& path:list)clean(folder,path);
            --tasks;
        });
    }
    normal=std::make_shared<Profile>();normal->home=base/L"Engine";
    return true;
}
std::shared_ptr<Profile> Profiles::get(bool ephemeral){
    if(!ephemeral)return normal;
    if(!incognito){
        auto id=token();
        if(id.empty())return {};
        auto dir=base/L"Private"/id;
        std::error_code ec;
        if(!ordinaryFolder(base/L"Private") || !fs::create_directory(dir,ec) || ec)return {};
        {std::ofstream f(dir/marker,std::ios::binary);f<<stamp(dir);if(!f)return {};}
        fs::create_directory(dir/L"Engine",ec);
        if(ec)return {};
        incognito=std::make_shared<Profile>();incognito->transient=true;
        incognito->home=dir/L"Engine";
    }
    return incognito;
}
void Profiles::ensure(std::shared_ptr<Profile> p,std::function<void(HRESULT)> ready) {
    if(p->environment){ready(S_OK);return;}
    p->waiters.emplace_back(std::move(ready));
    if(p->starting)return;
    p->starting=true;
    auto finish=[p](HRESULT hr,wv::ComPtr<wv::Environment> env){
        p->starting=false;p->status=hr;p->environment=std::move(env);
        if(p->transient && p->environment)rememberBrowser(p);
        auto copy=std::move(p->waiters);p->waiters.clear();
        for(auto& callback:copy)callback(hr);
    };
    HRESULT hr=wv::create(p->home,finish);
    if(FAILED(hr))finish(hr,{});
}
void Profiles::retire(){
    if(!incognito)return;
    auto p=std::move(incognito);
    ++tasks;
    auto release=[this,p](HRESULT){
        auto pid=engine(p);
        auto target=p->home.parent_path();
        p->environment.Reset();
        workers.emplace_back([this,target,pid,folder=base/L"Private"]{clean(folder,target,pid);--tasks;});
    };
    if(p->starting)p->waiters.emplace_back(release);
    else release(S_OK);
}
Profiles::~Profiles(){
    incognito.reset();normal.reset();
    workers.clear();
    if(lock!=INVALID_HANDLE_VALUE)CloseHandle(lock);
}
} // namespace glass
