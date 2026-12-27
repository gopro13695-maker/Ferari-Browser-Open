#include "core/Model.h"
#include <chrono>
#include <cwctype>
#include <utility>

namespace glass {
namespace {
bool unsafe(wchar_t c) {
    return c<32 || (c>=127 && c<=159) || (c>=0x202a && c<=0x202e) ||
           (c>=0x2066 && c<=0x2069) || c==0x061c || (c>=0x200b && c<=0x200f) || c==0xfeff;
}
bool digits(const Str& s) {
    return !s.empty() && s.find_first_not_of(L"0123456789")==Str::npos;
}
void append(std::string& out, unsigned cp) {
    auto emit=[&](unsigned b){out.push_back(static_cast<char>(b));};
    auto cont=[&](unsigned b){emit(0x80|(b&63));};
    if (cp<128) emit(cp);
    else if (cp<2048) {emit(0xc0|(cp>>6));cont(cp);}
    else if (cp<65536) {emit(0xe0|(cp>>12));cont(cp>>6);cont(cp);}
    else {emit(0xf0|(cp>>18));cont(cp>>12);cont(cp>>6);cont(cp);}
}
Str encode(const Str& s) {
    constexpr wchar_t hex[] = L"0123456789ABCDEF";
    Str out;
    for (unsigned char c:utf8(s)) {
        if ((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||
            c=='-'||c=='_'||c=='.'||c=='~') out.push_back(c);
        else { out+=L'%'; out+=hex[c>>4];out+=hex[c&15]; }
    }
    return out;
}
std::int64_t now() {
    using namespace std::chrono;
    return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}
}
std::string utf8(const Str& text) {
    std::string result;
    for (size_t i=0;i<text.size();++i) {
        unsigned cp=text[i];
        if (cp>=0xd800 && cp<=0xdbff && i+1<text.size() && text[i+1]>=0xdc00 && text[i+1]<=0xdfff)
            cp=((cp-0xd800)<<10)+text[++i]-0xdc00+0x10000;
        else if(cp>=0xd800 && cp<=0xdfff) cp=0xfffd;
        append(result,cp);
    }
    return result;
}
Str trim(const Str& s) {
    auto a=s.find_first_not_of(L" \t\r\n");
    return a==Str::npos ? L"" : s.substr(a,s.find_last_not_of(L" \t\r\n")-a+1);
}
Str lower(Str s) {
    for(auto& c:s) {
        if (c>=L'А' && c<=L'Я') c+=32;
        else if (c==L'Ё') c=L'ё';
        else if (c>=L'A' && c<=L'Z') c+=32;
    }
    return s;
}
Str cleanLabel(const Str& text,size_t limit) {
    Str s=text.substr(0,limit);
    for(auto& c:s) if(unsafe(c)) c=L' ';
    if(!s.empty() && s.back()>=0xd800 && s.back()<=0xdbff) s.pop_back();
    return trim(s);
}
std::optional<Url> parse(const Str& s) {
    if(s.size()>32768 || std::any_of(s.begin(),s.end(),unsafe) || s.find(L'\\')!=Str::npos) return {};
    auto sep=s.find(L"://");
    if (sep!=4 && sep!=5) return {};
    Url u;
    u.scheme=lower(s.substr(0,sep));
    if(u.scheme!=L"http" && u.scheme!=L"https") return {};
    auto end=s.find_first_of(L"/?#",sep+3);
    auto authority=s.substr(sep+3,end-(sep+3));
    if(authority.empty() || authority.size()>268 || authority.find_first_of(L"@% \"<>|^{}")!=Str::npos
        || std::any_of(authority.begin(),authority.end(),[](auto c){return !!iswspace(c);})) return {};
    if(end!=Str::npos) u.tail=s.substr(end);
    size_t p=authority.find(L':');
    if(authority[0]==L'[') {
        auto r=authority.find(L']');
        if(r==Str::npos || r<3 || p==Str::npos || p>=r ||
           authority.substr(1,r-1).find_first_not_of(L"0123456789abcdefABCDEF:.")!=Str::npos) return {};
        p=r+1;
        if(p==authority.size()) p=Str::npos;
        else if(authority[p]!=L':') return {};
    } else if (authority.find_first_of(L"[]")!=Str::npos) return {};
    u.host=lower(authority.substr(0,p));
    if(u.host.empty() || u.host.front()==L'.' || u.host.find(L"..")!=Str::npos) return {};
    if (p!=Str::npos) {
        auto port=authority.substr(p+1);
        if(port.size()>5 || !digits(port)) return {};
        auto n=std::stoul(port);
        if (n>65535 || !n) return {};
        if ((n!=80 || u.scheme!=L"http") && (n!=443 || u.scheme!=L"https")) u.port=L":"+std::to_wstring(n);
    }
    return u;
}
Input resolve(Str text, Search engine) {
    text=trim(text);
    if(text.empty()) return {Kind::empty,{}};
    constexpr auto denied=Kind::rejected;
    if(text.size()>16384 || std::any_of(text.begin(),text.end(),unsafe) || text.find(L'\\')!=Str::npos)
        return {denied,{}};
    auto t=lower(text);
    bool explicitUrl=t.starts_with(L"https://") || t.starts_with(L"http://");
    auto first=t.substr(0,t.find_first_of(L"/?#"));
    auto colon=first.find(L':');
    bool local=first==L"localhost" || first.starts_with(L"localhost:") || first.starts_with(L"127.") ||
               first.starts_with(L"[::1]");
    bool dot=first.find(L'.')!=Str::npos;
    bool ip6=first.starts_with(L"[");
    bool port=colon!=Str::npos && digits(first.substr(colon+1)) && (local || dot);
    if (!explicitUrl && !ip6 && !port && colon!=Str::npos && first.substr(0,colon).find(L' ')==Str::npos)
        return {denied,{}};
    if(explicitUrl || ((local || dot || ip6) && first.find(L' ')==Str::npos)) {
        auto url = explicitUrl ? text : (local?L"http://":L"https://")+text;
        if(auto u=parse(url)) return {Kind::address,u->origin()+u->tail};
        return {denied,{}};
    }
    if(text.starts_with(L"//") || text.find(L"://")!=Str::npos) return {denied,{}};
    return explicitSearch(text,engine);
}
Input explicitSearch(Str text,Search engine,bool preferYoutube){
    text=trim(text);
    if(text.empty())return {Kind::empty,{}};
    if(text.size()>16384 || std::any_of(text.begin(),text.end(),unsafe) || text.find(L'\\')!=Str::npos)
        return {Kind::rejected,{}};
    // A service-scoped query is still a search, never a custom URL scheme.
    // Only exact known YouTube scope prefixes select the fixed public endpoint.
    if(preferYoutube){
        const auto query=lower(text);
        for(auto scope:{L"site:youtube.com",L"site:www.youtube.com",L"site:m.youtube.com"}){
            const size_t count=std::char_traits<wchar_t>::length(scope);
            if(query.starts_with(scope)&&query.size()>count&&query[count]==L' '){
                auto subject=trim(text.substr(count));
                if(!subject.empty()&&lower(subject).find(L"site:")==Str::npos)
                    return {Kind::search,L"https://www.youtube.com/results?search_query="+encode(subject)};
            }
        }
    }
    auto prefix = engine==Search::bing?L"https://www.bing.com/search?q=":
                  engine==Search::google?L"https://www.google.com/search?q=":
                  engine==Search::yandex?L"https://yandex.ru/search/?text=":L"https://duckduckgo.com/?q=";
    return {Kind::search,prefix+encode(text)};
}

bool includes(const Entry& entry,const Str& query) {
    auto q=lower(trim(query));
    return q.empty() || lower(entry.title).find(q)!=Str::npos ||
           lower(entry.url).find(q)!=Str::npos || lower(entry.folder).find(q)!=Str::npos;
}
void Data::visited(const Str& url,const Str& title) {
    if(!parse(url)) return;
    if(!history.empty() && history.front().url==url) history.erase(history.begin());
    history.insert(history.begin(),Entry{url,cleanLabel(title),{},now()});
    if(history.size()>3000) history.resize(3000);
}
bool Data::bookmarked(const Str& url) const {
    return std::any_of(bookmarks.begin(),bookmarks.end(),[&](auto& e){return e.url==url;});
}
bool Data::toggleBookmark(const Str& url,const Str& title,const Str& folder) {
    if(!parse(url)) return false;
    if (std::erase_if(bookmarks,[&](auto& e){return e.url==url;})) return false;
    bookmarks.insert(bookmarks.begin(),Entry{url,cleanLabel(title),cleanLabel(folder,64),now()});
    return true;
}
Str Tab::label() const {
    if(!title.empty()) return title;
    if(auto u=parse(url.empty()?pending:url)) return u->host;
    return L"Новая вкладка";
}
Tab* Tabs::find(Id id) {
    for (auto& i:items) if(i.id==id) return &i;
    return nullptr;
}
Id Tabs::add(Str url,bool focus) {
    auto& t=items.emplace_back();
    t.id=next++;
    t.pending=std::move(url);
    if (focus) selected=items.size()-1;
    return t.id;
}
bool Tabs::select(Id id) {
    for(size_t i=0;i<items.size();i++) if(items[i].id==id) {selected=i;return true;}
    return false;
}
bool Tabs::close(Id id,bool remember) {
    auto* t=find(id);
    if(!t) return false;
    if(remember && parse(t->url)) {
        closed.push_back(t->url);
        if(closed.size()>32) closed.erase(closed.begin());
    }
    size_t i=t-items.data();
    items.erase(items.begin()+i);
    if (selected && (selected>i || selected>=items.size())) --selected;
    if(items.empty()) add();
    return true;
}
bool Tabs::reorder(size_t from,size_t to) {
    if(from>=items.size() || to>=items.size() || from==to) return false;
    auto id=active()->id;
    auto tab=std::move(items[from]);
    items.erase(items.begin()+from);
    items.insert(items.begin()+to,std::move(tab));
    return select(id);
}
Session Tabs::snapshot() const {
    Session result;
    for(auto& t:items) {
        if(!t.group.empty())result.groups[result.urls.size()]=t.group;
        auto& url=t.url.empty()?t.pending:t.url;
        result.urls.push_back(parse(url)?url:L"");
    }
    result.selected=selected;
    return result;
}
} // namespace glass
