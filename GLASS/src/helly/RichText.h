#pragma once
#include "core/Model.h"
#include <cwctype>
#include <string_view>
namespace glass::helly {
// Presentation only: raw message remains unchanged; no HTML or executable links.
struct RichSpan {size_t start{},length{};bool bold{},italic{},code{};int heading{};bool strike{};};
struct RichText {Str text;std::vector<RichSpan> spans;};
inline RichText formatMessage(const Str& input){
 RichText out;
 // A model can produce a malformed table with a huge repeated header.
 // Keep layout work bounded even if it expands far beyond the raw message.
 const size_t displayLimit=std::max<size_t>(input.size(),std::min<size_t>(65536,input.size()*4+1024));
 bool overflow=false;
 auto add=[&](std::wstring_view s,bool b=false,bool it=false,bool code=false,int h=0,bool strike=false){
  if(s.empty()||overflow)return;
  if(s.size()>displayLimit-out.text.size()){overflow=true;return;}
  const size_t start=out.text.size();out.text.append(s);
  if(!b&&!it&&!code&&!h&&!strike)return;
  if(!out.spans.empty()){
   auto& r=out.spans.back();
   if(r.start+r.length==start&&r.bold==b&&r.italic==it&&r.code==code&&r.heading==h&&r.strike==strike){r.length+=s.size();return;}
  }
  out.spans.push_back({start,s.size(),b,it,code,h,strike});
 };
 auto in=[&](auto&& self,std::wstring_view s,bool b,bool it,int h,int depth,bool strike=false)->void{
  if(depth>5){add(s,b,it,false,h,strike);return;}
  for(size_t i=0;i<s.size();){
   if(s[i]==L'\\'&&i+1<s.size()&&(s[i+1]==96||std::wstring_view(L"\\*_{}[]()#+-.!>|~").find(s[i+1])!=std::wstring_view::npos)){
    add(s.substr(i+1,1),b,it,false,h,strike);i+=2;continue;
   }
   if(s[i]==96){
    size_t n=1;while(i+n<s.size()&&s[i+n]==96)++n;
    auto end=s.find(s.substr(i,n),i+n);
    if(end!=std::wstring_view::npos&&end>i+n){add(s.substr(i+n,end-i-n),b,it,true,h,strike);i=end+n;continue;}
   }
   if(s[i]==L'<'&&i+1<s.size()){
    const auto end=s.find(L'>',i+1);
    if(end!=std::wstring_view::npos){
     const auto url=s.substr(i+1,end-i-1);
     // Display ordinary web autolinks as text, never as executable HTML.
     if((url.starts_with(L"https://")||url.starts_with(L"http://"))&&
        url.find_first_of(L" \t\r\n<>") == std::wstring_view::npos){
      add(url,b,it,false,h,strike);i=end+1;continue;
     }
    }
   }
   if(i+2<s.size()&&s.substr(i,2)==L"~~"&&!std::iswspace(s[i+2])){
    const auto end=s.find(L"~~",i+2);
    if(end!=std::wstring_view::npos&&end>i+2&&!std::iswspace(s[end-1])){
     self(self,s.substr(i+2,end-i-2),b,it,h,depth+1,true);i=end+2;continue;
    }
   }
   if(s[i]==L'['){
    auto mid=s.find(L"](",i+1);auto end=mid==std::wstring_view::npos?mid:s.find(L')',mid+2);
    if(mid!=std::wstring_view::npos&&end!=std::wstring_view::npos&&mid>i+1){
     auto url=s.substr(mid+2,end-mid-2);
     if((url.starts_with(L"https://")||url.starts_with(L"http://"))&&url.find_first_of(L" \t\r\n")==std::wstring_view::npos){
      self(self,s.substr(i+1,mid-i-1),b,it,h,depth+1,strike);
      add(L" (",b,it,false,h,strike);add(url,b,it,false,h,strike);add(L")",b,it,false,h,strike);i=end+1;continue;
     }
    }
   }
   if(s[i]==L'*'||s[i]==L'_'){
    const auto ch=s[i];size_t n=1;while(n<3&&i+n<s.size()&&s[i+n]==ch)++n;
    if(!(ch==L'_'&&i&&std::iswalnum(s[i-1]))&&i+n<s.size()&&!std::iswspace(s[i+n])){
     auto marker=s.substr(i,n);auto end=s.find(marker,i+n);
     while(end!=std::wstring_view::npos&&(end==i+n||std::iswspace(s[end-1])||
          (ch==L'_'&&end+n<s.size()&&std::iswalnum(s[end+n]))||
          (n==1&&((end&&s[end-1]==ch)||(end+1<s.size()&&s[end+1]==ch)))))
      end=s.find(marker,end+1);
     if(end!=std::wstring_view::npos){
      self(self,s.substr(i+n,end-i-n),b||n>=2,it||n!=2,h,depth+1,strike);i=end+n;continue;
     }
    }
   }
   add(s.substr(i,1),b,it,false,h,strike);++i;
  }
 };
 // Tables become vertical labeled rows for a narrow native chat. Recognize
 // only a valid Markdown header/delimiter pair, not ordinary pipe text.
 auto cells=[](std::wstring_view line){
  std::vector<std::wstring_view> result;
  auto clean=[](std::wstring_view v){while(!v.empty()&&std::iswspace(v.front()))v.remove_prefix(1);while(!v.empty()&&std::iswspace(v.back()))v.remove_suffix(1);return v;};
  line=clean(line);if(line.empty()||line.find(L'|')==std::wstring_view::npos)return result;
  if(line.front()==L'|')line.remove_prefix(1);
  if(!line.empty()&&line.back()==L'|'&&(line.size()==1||line[line.size()-2]!=L'\\'))line.remove_suffix(1);
  size_t start=0,code=0;
  for(size_t j=0;j<line.size();++j){
   if(line[j]==L'\\'&&j+1<line.size()){++j;continue;}
   if(line[j]==96){
    size_t n=1;while(j+n<line.size()&&line[j+n]==96)++n;
    if(!code)code=n;else if(code==n)code=0;
    j+=n-1;continue;
   }
   if(line[j]==L'|'&&!code){result.push_back(clean(line.substr(start,j-start)));start=j+1;}
  }
  result.push_back(clean(line.substr(start)));return result;
 };
 auto delimiter=[](const auto& row){return row.size()>=2&&std::all_of(row.begin(),row.end(),[](std::wstring_view v){
  if(!v.empty()&&v.front()==L':')v.remove_prefix(1);
  if(!v.empty()&&v.back()==L':')v.remove_suffix(1);
  return !v.empty()&&v.find_first_not_of(L'-')==std::wstring_view::npos;});};
 auto getLine=[&](size_t pos){size_t end=input.find(L'\n',pos);if(end==Str::npos)end=input.size();return std::pair{std::wstring_view(input.data()+pos,end-pos),end};};
 bool fenced=false;wchar_t fence=0;size_t fenceLen=0;
 for(size_t offset=0;offset<input.size();){
  size_t next=input.find(L'\n',offset);if(next==Str::npos)next=input.size();
  std::wstring_view line(input.data()+offset,next-offset);
  if(!line.empty()&&line.back()==L'\r')line.remove_suffix(1);
  if(!fenced&&next<input.size()){
   auto headers=cells(line);auto [divider,dividerEnd]=getLine(next+1);
   auto sep=cells(divider);
   if(headers.size()>=2&&headers.size()==sep.size()&&delimiter(sep)){
    size_t pos=dividerEnd<input.size()?dividerEnd+1:dividerEnd;bool rendered=false;
    while(pos<input.size()){
     auto [rowLine,rowEnd]=getLine(pos);auto row=cells(rowLine);
     if(row.size()<2)break;
     if(rendered)add(L"\n");
     in(in,row[0],true,false,0,0);add(L"\n");
     // GFM permits shorter rows; label missing data explicitly. Preserve
     // any additional cells rather than dropping an unexpected value.
     for(size_t col=1;col<std::max(headers.size(),row.size());++col){
      add(L"  ");
      if(col<headers.size())in(in,headers[col],true,false,0,0);
      else add(L"#"+std::to_wstring(col+1),true);
      add(L": ");
      if(col<row.size()&&!row[col].empty())in(in,row[col],false,false,0,0);
      else add(L"—");
      add(L"\n");
     }
     if(overflow)return {input,{}};
     rendered=true;pos=rowEnd<input.size()?rowEnd+1:rowEnd;
    }
    if(rendered){offset=pos;continue;}
   }
  }
  auto body=line;size_t indent=0;while(indent<body.size()&&indent<3&&body[indent]==L' ')++indent;body.remove_prefix(indent);
  size_t ticks=0;if(!body.empty()&&(body.front()==96||body.front()==L'~'))while(ticks<body.size()&&body[ticks]==body.front())++ticks;
  if(fenced&&ticks>=fenceLen&&body.front()==fence&&body.substr(ticks).find_first_not_of(L" \t")==std::wstring_view::npos)fenced=false;
  else if(!fenced&&ticks>=3){fenced=true;fence=body.front();fenceLen=ticks;}
  else{
   if(fenced)add(line,false,false,true);
   else{
    int h=0;while(h<6&&size_t(h)<body.size()&&body[h]==L'#')++h;
    if(h&&size_t(h)<body.size()&&body[h]==L' '){
     body.remove_prefix(h+1);
     auto end=body.size();while(end&&std::iswspace(body[end-1]))--end;
     auto mark=end;while(mark&&body[mark-1]==L'#')--mark;
     if(mark<end&&mark&&std::iswspace(body[mark-1])){
      end=mark;while(end&&std::iswspace(body[end-1]))--end;
     }
     in(in,body.substr(0,end),true,false,h,0);
    }
    else if(body.size()>1&&(body[0]==L'-'||body[0]==L'*'||body[0]==L'+')&&body[1]==L' '){
     add(line.substr(0,indent));add(L"• ");in(in,body.substr(2),false,false,0,0);
    }else if(body.starts_with(L"> ")){add(L"│ ");in(in,body.substr(2),false,true,0,0);}
    else in(in,line,false,false,0,0);
   }
   if(next<input.size())add(L"\n");
  }
  if(overflow)return {input,{}};
  offset=next<input.size()?next+1:next;
 }
 return out;
}
}
