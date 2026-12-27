#include "Agent.h"
#include <windows.h>
#include <wincrypt.h>
#include <cctype>
#include <sstream>

namespace glass::helly {
namespace {
using String=std::string;
using Headers=std::map<String,String>;
String stripped(String s){
    auto start=s.find_first_not_of(" \t\r\n");
    return start==s.npos?"":s.substr(start,s.find_last_not_of(" \t\r\n")-start+1);
}
String ascii(String s){
    for(auto& c:s)if(c>='A' && c<='Z')c+='a'-'A';
    return s;
}
bool split(const String& raw,Headers& h,String& body){
    auto end=raw.find("\r\n\r\n");int amount=4;
    if(end==String::npos){end=raw.find("\n\n");amount=2;}
    if(end==String::npos || end>32768)return false;
    String line,key;
    std::istringstream input(raw.substr(0,end));
    while(std::getline(input,line)){
        if(line.empty() || line.find('\0')!=String::npos)return false;
        if(line.front()==' ' || line.front()=='\t'){
            if(key.empty())return false;
            h[key]+=" "+stripped(line);continue;
        }
        auto p=line.find(':');if(!p || p==String::npos)return false;
        key=ascii(line.substr(0,p));
        if((key=="from" || key=="in-reply-to" || key=="subject" || key=="reply-to" ||
            key=="content-type" || key=="content-transfer-encoding" || key=="content-disposition") && h.contains(key))return false;
        h[key]=stripped(line.substr(p+1));
    }
    body=raw.substr(end+amount);return true;
}
String param(const String& type,const String& name){
    auto value=ascii(type);size_t start=0;
    while((start=value.find(';',start))!=String::npos){
        start=value.find_first_not_of(" \t",start+1);
        if(start==String::npos || value.compare(start,name.size(),name))continue;
        auto at=value.find_first_not_of(" \t",start+name.size());
        if(at==String::npos || value[at]!='=')continue;
        at=value.find_first_not_of(" \t",at+1);
        if(at==String::npos)return {};
        if(type[at]=='"'){
            auto p=type.find('"',at+1);
            return p==String::npos?"":type.substr(at+1,p-at-1);
        }
        return type.substr(at,type.find_first_of("; \t",at)-at);
    }
    return {};
}
int hex(char c){
    if(c>='0' && c<='9')return c-'0';
    if(c>='a' && c<='f')return c-'a'+10;
    if(c>='A' && c<='F')return c-'A'+10;
    return -1;
}
String unpack(const String& in,const String& encoding){
    if(encoding=="base64"){
        DWORD size=DWORD(in.size()); String decoded(size,0);
        if(!CryptStringToBinaryA(in.c_str(),DWORD(in.size()),CRYPT_STRING_BASE64|CRYPT_STRING_STRICT,
                reinterpret_cast<BYTE*>(decoded.data()),&size,nullptr,nullptr))return {};
        decoded.resize(size);return decoded;
    }
    if(encoding!="quoted-printable")
        return encoding.empty() || encoding=="7bit" || encoding=="8bit" || encoding=="binary"?in:String{};
    String decoded;
    for(size_t i=0;i<in.size();i++){
        if(in[i]!='='){decoded+=in[i];continue;}
        if(i+1==in.size())return {};
        if(in[i+1]=='\n'){++i;continue;}
        if(i+2>=in.size())return {};
        if(in[i+1]=='\r' && in[i+2]=='\n'){i+=2;continue;}
        auto a=hex(in[i+1]),b=hex(in[i+2]);if(a<0 || b<0)return {};
        decoded+=char(a*16+b);i+=2;
    }
    return decoded;
}
// Decode only text entities once. Never interpret decoded markup or href.
Str htmlEntities(const Str& source){
    Str out;
    for(size_t i=0;i<source.size();++i){
        if(source[i]!=L'&'){out+=source[i];continue;}
        auto end=source.find(L';',i+1);
        if(end==Str::npos||end-i>20){out+=L'&';continue;}
        auto name=source.substr(i+1,end-i-1);uint32_t cp=0;
        if(name==L"quot")cp=34;else if(name==L"apos")cp=39;else if(name==L"amp")cp=38;
        else if(name==L"lt")cp=60;else if(name==L"gt")cp=62;else if(name==L"nbsp")cp=32;
        else if(name==L"lbrace")cp=123;else if(name==L"rbrace")cp=125;
        else if(name==L"mdash")cp=0x2014;else if(name==L"ndash")cp=0x2013;
        else if(name.starts_with(L"#")){
            size_t at=1;unsigned base=10;if(at<name.size()&&(name[at]==L'x'||name[at]==L'X')){++at;base=16;}
            if(at==name.size()){out+=L'&';continue;}
            bool valid=true;for(;at<name.size();++at){
                auto c=name[at];int v=c>=L'0'&&c<=L'9'?int(c-L'0'):c>=L'a'&&c<=L'f'?10+int(c-L'a'):c>=L'A'&&c<=L'F'?10+int(c-L'A'):-1;
                if(v<0||unsigned(v)>=base||cp>0x10ffff/base){valid=false;break;}
                cp=cp*base+unsigned(v);
            }
            if(!valid)cp=0;
        }
        if(cp==0||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||(cp<32&&cp!=9&&cp!=10&&cp!=13)){
            out+=L'&';continue;
        }
        if(cp<=0xffff)out+=wchar_t(cp);
        else{cp-=0x10000;out+=wchar_t(0xd800+(cp>>10));out+=wchar_t(0xdc00+(cp&1023));}
        i=end;
    }
    return out;
}
bool suspiciousHtmlTag(const Str& tag){
    auto compact=tag;compact.erase(std::remove_if(compact.begin(),compact.end(),[](wchar_t c){return c==L' '||c==L'\t'||c==L'\r'||c==L'\n'||c==39||c==34;}),compact.end());
    for(const auto* marker:{L"display:none",L"visibility:hidden",L"opacity:0",L"font-size:0",L"aria-hidden=true",L"hidden=",L"content-visibility:hidden"})
        if(compact.find(marker)!=Str::npos)return true;
    return tag.ends_with(L" hidden")||tag.find(L" hidden ")!=Str::npos;
}
Str plain(const String& bytes,const String& charset,bool html,bool oauth=false){
    Str s;
    if(charset=="windows-1251" || charset=="koi8-r" || charset=="iso-8859-1"){
        UINT cp=charset=="koi8-r"?20866:charset=="windows-1251"?1251:28591;
        s.resize(bytes.size());
        auto n=MultiByteToWideChar(cp,0,bytes.data(),int(bytes.size()),s.data(),int(s.size()));s.resize(n);
    }else s=wide(bytes);
    if(html){
        // Extract inert text only. Never display markup, fetch remote resources
        // or interpret a rich-text message as a browser action.
        Str result;
        for(size_t i=0;i<s.size();i++){
            if(s[i]==L'<'){
                if(oauth&&s.compare(i,4,L"<!--")==0){
                    auto close=s.find(L"-->",i+4);if(close==Str::npos)return {};
                    i=close+2;continue;
                }
                auto end=s.find(L'>',i+1);
                if(oauth){
                    wchar_t quote=0;end=Str::npos;
                    for(size_t j=i+1;j<s.size();++j){
                        auto ch=s[j];if(quote){if(ch==quote)quote=0;continue;}
                        if(ch==34||ch==39){quote=ch;continue;}
                        if(ch==L'>'){end=j;break;}
                        if(ch==L'<')return {};
                    }
                    if(end==Str::npos)return {};
                }else if(end==Str::npos)break;
                auto tag=lower(trim(s.substr(i+1,end-i-1)));
                if(oauth&&(suspiciousHtmlTag(tag)||tag.starts_with(L"template")||tag.starts_with(L"noscript")||tag.starts_with(L"iframe")||tag.starts_with(L"svg")))return {};
                if(tag.starts_with(L"blockquote") || tag.find(L"gmail_quote")!=Str::npos)break;
                if(tag.starts_with(L"br") || tag==L"/p" || tag==L"/div")result+=L'\n';
                if(tag==L"head" || tag.starts_with(L"style") || tag.starts_with(L"script")){
                    auto name=tag.substr(0,tag.find_first_of(L"\t \n"));
                    auto close=L"</"+name+L">";
                    auto stop=lower(s.substr(end+1)).find(close);
                    if(stop==Str::npos){if(oauth)return {};break;}
                    end+=stop+close.size();
                }
                i=end;
            }else result+=s[i];
        }
        s=trim(oauth?htmlEntities(result):result);
        if(!oauth&&(s.starts_with(L"{") || s.starts_with(L"\x60\x60\x60")))s=L"HTML\n"+s;
    }
    std::wistringstream input(s);Str out,line;
    while(std::getline(input,line)){
        auto cut=trim(line);
        if(cut.starts_with(L">") || cut==L"--" || cut.starts_with(L"-----Original Message") ||
           cut.starts_with(L"GLASS / Helly ") || (cut.starts_with(L"On ") && cut.ends_with(L"wrote:")))break;
        out+=line+L'\n';
        if(out.size()>49152)return {};
    }
    return trim(out);
}
Str part(Headers& h,const String& body,int depth,int& count,bool& html,bool oauth=false){
    if(depth>4 || ++count>24 || ascii(h["content-disposition"]).starts_with("attachment"))return {};
    auto type=ascii(h["content-type"]);
    if(type.starts_with("multipart/")){
        auto token=param(h["content-type"],"boundary");
        if(token.empty() || token.size()>80)return {};
        auto separator="--"+token;
        auto cursor=body.find(separator);Str backup;
        while(cursor!=String::npos && count<24){
            cursor+=separator.size();
            if(body.compare(cursor,2,"--")==0)break;
            cursor=body.find('\n',cursor);if(cursor==String::npos)break;
            ++cursor;
            auto next=body.find("\n"+separator,cursor);
            if(next==String::npos)break;
            Headers nested;String payload;
            if(split(body.substr(cursor,next-cursor),nested,payload)){
                bool markup=false;
                auto value=part(nested,payload,depth+1,count,markup,oauth);
                if(!value.empty()){
                    if(!markup){html=false;return value;}
                    backup=value;
                }
            }
            cursor=next+1;
        }
        html=true;return backup;
    }
    html=type.starts_with("text/html");
    if(!html && !type.empty() && !type.starts_with("text/plain"))return {};
    return plain(unpack(body,ascii(h["content-transfer-encoding"])),param(type,"charset"),html,oauth);
}
bool exactAddress(String address,const Str& expected){
    auto from=ascii(stripped(std::move(address)));auto start=from.find('<');
    if(start!=String::npos){
        if(!from.ends_with(">") || from.find_first_of(",;<>")!=start)return false;
        from=from.substr(start+1,from.size()-start-2);
    }
    return from==ascii(utf8(expected));
}
bool matching(const Headers& headers,const String& tag,const Str& sender,const String& suppliedNonce){
    String nonce;
    if(suppliedNonce.empty()){
        if(!tag.starts_with("<glass.") || !tag.ends_with(">"))return false;
        auto at=tag.find('@',7);
        if(at==String::npos || at!=43)return false;
        nonce=ascii(tag.substr(7,36));
    }else{
        if(tag.size()<5||tag.size()>998||tag.front()!='<'||tag.back()!='>'||tag.find('@')==String::npos)return false;
        auto middle=tag.substr(1,tag.size()-2);
        if(middle.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.!#$%&'*+-/=?^_@|~")!=String::npos)return false;
        auto at=middle.find('@');
        if(at==0||at==middle.size()-1||middle.find('@',at+1)!=String::npos)return false;
        nonce=ascii(suppliedNonce);
    }
    if(nonce.size()!=36)return false;
    for(size_t i=0;i<nonce.size();++i){
        if(i==8||i==13||i==18||i==23){if(nonce[i]!='-')return false;}
        else if(hex(nonce[i])<0)return false;
    }
    auto header=[&](const String& name){
        auto it=headers.find(name);return it==headers.end()?String{}:stripped(it->second);
    };
    if(header("in-reply-to")!=tag || !exactAddress(header("from"),sender))return false;
    auto subject=ascii(header("subject"));
    for(int i=0;i<3 && subject.starts_with("re:");++i)subject=stripped(subject.substr(3));
    if(subject!="glass / helly "+nonce)return false;
    // If a reply-to address is present, it may not switch to another sender.
    auto replyTo=header("reply-to");
    return replyTo.empty() || exactAddress(replyTo,sender);
}
}
bool matchesEmailHeaders(const std::string& raw,const std::string& tag,const Str& sender,const std::string& nonce){
    if(raw.empty() || raw.size()>512*1024 || tag.empty() || sender.empty())return false;
    Headers h;String payload;
    return split(raw,h,payload) && matching(h,tag,sender,nonce);
}
Str readEmail(const std::string& raw,const std::string& tag,const Str& sender,const std::string& nonce){
    if(raw.empty() || raw.size()>512*1024 || tag.empty())return {};
    Headers h;String payload;
    if(!split(raw,h,payload) || !matching(h,tag,sender,nonce))return {};
    int count=0;bool html=false;
    return part(h,payload,0,count,html);
}
Str readEmailOAuth(const std::string& raw,const std::string& tag,const Str& sender,const std::string& nonce,bool& html){
    html=false;
    if(raw.empty()||raw.size()>512*1024||tag.empty())return {};
    Headers h;String body;
    if(!split(raw,h,body)||!matching(h,tag,sender,nonce))return {};
    int count=0;return part(h,body,0,count,html,true);
}

}
