#include "core/Store.h"
#include <winsqlite/winsqlite3.h>
#include <chrono>
#include <fstream>
#include <iostream>
using namespace glass;
namespace fs=std::filesystem;
static int checks=0;
#define EXPECT(x) do{ ++checks; if(!(x)) {std::cerr<<"FAIL line "<<__LINE__<<": " #x "\n";return 1;} }while(false)
int main() {
    EXPECT(resolve(L"  \r\n").kind==Kind::empty);
    EXPECT(resolve(L"example.org").target==L"https://example.org");
    EXPECT(resolve(L"localhost:9123/x").target==L"http://localhost:9123/x");
    EXPECT(resolve(L"[::1]:8000").kind==Kind::address);
    EXPECT(resolve(L"пример.рф/a?q=1").target==L"https://пример.рф/a?q=1");
    EXPECT(resolve(L" A b+я &🌱 ").target==L"https://yandex.ru/search/?text=A%20b%2B%D1%8F%20%26%F0%9F%8C%B1");
    EXPECT(resolve(L"погода в москве").target.starts_with(L"https://yandex.ru/search/?text="));
    EXPECT(resolve(L"test",Search::duck).target==L"https://duckduckgo.com/?q=test");
    EXPECT(resolve(L"site:youtube.com channel").kind==Kind::rejected);
    EXPECT(explicitSearch(L"site:youtube.com channel",Search::google).target==L"https://www.google.com/search?q=site%3Ayoutube.com%20channel");
    EXPECT(explicitSearch(L"site:youtube.com Эксайла канал",Search::yandex,true).target==L"https://www.youtube.com/results?search_query=%D0%AD%D0%BA%D1%81%D0%B0%D0%B9%D0%BB%D0%B0%20%D0%BA%D0%B0%D0%BD%D0%B0%D0%BB");
    EXPECT(explicitSearch(L"a&b?x=2",Search::duck,true).target==L"https://duckduckgo.com/?q=a%26b%3Fx%3D2");
    EXPECT(explicitSearch(L"site:youtube.com.evil channel",Search::bing,true).target.starts_with(L"https://www.bing.com/"));
    EXPECT(explicitSearch(L"unsafe\nquery").kind==Kind::rejected);
    EXPECT(resolve(L"HTTP://EXAMPLE.COM:80/a#b").target==L"http://example.com/a#b");
    for(auto s:{L"file:///tmp",L"javascript:alert(1)",L"DATA:text/plain,foo",L"mailto:person@host",
        L"ftp://example.com",L"glass://native",L"//host",L"https://",L"https://x:70000",
        L"http://a@b",L"https://a:b@c",L"https://a\\b",L"HTTPS://hello world",L"https://a\u202eb",
        L"abc\nxyz", L"example.org:xyz",L"file:c:\\test",L"https://%40example.org",L"blob:https://example.org/1"})
        EXPECT(resolve(s).kind==Kind::rejected);
    EXPECT(parse(L"https://host:8123/p")->origin()==L"https://host:8123");
    EXPECT(parse(L"https://host/p")->origin()!=parse(L"http://host/p")->origin());
    EXPECT(!parse(L"https://[invalid:22]/"));
    EXPECT(cleanLabel(L"abc\u202eabc")==L"abc abc");
    EXPECT(includes({L"https://a",L"Ёжик",L""},L"ёж"));
    Tabs tabs;
    auto a=tabs.add(L"https://one.local");
    auto b=tabs.add(L"https://two.local");
    tabs.add(L"https://three.local");
    EXPECT(tabs.select(b) && tabs.reorder(1,0) && tabs.active()->id==b);
    tabs.find(a)->url=L"https://one.local";
    EXPECT(tabs.close(a) && tabs.active()->id==b && tabs.closed.size()==1);
    EXPECT(!tabs.close(a));
    auto path=fs::temp_directory_path() / ("GLASS-storage-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(path);
    {
        Accounts acc;Str other=L"01a0102030405060708090a0b0c0d0e0";
        EXPECT(!Accounts::valid(L"..\\Profile") && !Accounts::valid(L"{00000000-0000-0000-0000-000000000000}"));
        EXPECT(acc.open(path) && acc.active==L"main" && acc.directory()==path);
        EXPECT(acc.setName(L"main",L"  Личный  ") && acc.name==L"Личный");
        EXPECT(!acc.setName(other,L"  ",true) && !acc.setName(L"..",L"Неверно",true));
        EXPECT(acc.setName(other,L"Рабочий",true) && !acc.setName(other,L"Дубликат",true));
        EXPECT(acc.list().size()==2 && acc.remember(other));
        Accounts fresh;
        EXPECT(fresh.open(path) && fresh.active==other && fresh.name==L"Рабочий");
        EXPECT(fresh.directory()==path/L"Profiles"/other && fresh.directory()!=acc.directory());
        fs::create_directories(fresh.directory());
        Store separate(fresh.directory()/L"Glass.sqlite");
        auto privateBook=separate.load();privateBook.settings.transparency=94;separate.save(privateBook);
        EXPECT(Store(acc.directory()/L"Glass.sqlite").load().settings.transparency==72);
        EXPECT(!fresh.remember(L"00000000000000000000000000000000"));
    }
    auto db=path/L"profile.sqlite";
    Data d;
    {
        Store first(db);
        d=first.load();
        EXPECT(d.clean && d.windows.empty());
        EXPECT(d.settings.search==Search::yandex);
        tabs.active()->group=L"Проверка";
        d.windows={tabs.snapshot(),Session{{L"",L"https://пример.рф"},1}};
        d.settings.toolbar=40;d.settings.transparency=86;d.settings.passwords=false;d.settings.autofill=true;
        d.clean=false;
        d.settings.material=Material::opaque;
        d.settings.search=Search::yandex;
        d.visited(L"https://a",L"Заголовок");
        d.visited(L"file:///x",L"no");
        EXPECT(d.toggleBookmark(L"https://test/a",L"Сайт",L"Важное"));
        EXPECT(d.bookmarked(L"https://test/a") && d.history.size()==1);
        first.save(d);
        Data invalid=d;
        invalid.clean=true;
        invalid.windows[0].urls[0]=L"javascript:void(0)";
        try { first.save(invalid); EXPECT(false); }catch(std::exception&){}
    }
    {
        Store second(db);
        auto read=second.load();
        EXPECT(read.windows==d.windows && !read.clean && read.history==d.history && read.bookmarks==d.bookmarks);
        EXPECT(read.settings.transparency==86 && !read.settings.passwords && read.settings.autofill);
        EXPECT(read.settings.material==Material::opaque && read.settings.search==Search::yandex);
        EXPECT(read.windows.front().groups.at(0)==L"Проверка" && read.settings.toolbar==40);
        read.clean=true; read.history.clear();
        second.save(read);
    }
    {Store s(db);auto data=s.load();EXPECT(data.clean && data.history.empty() && data.bookmarks.size()==1);}
    sqlite3* v1{};
    auto old=path/L"v1.sqlite";
    EXPECT(sqlite3_open16(old.c_str(),&v1)==SQLITE_OK);
    EXPECT(sqlite3_exec(v1,"CREATE TABLE state(id PRIMARY KEY,clean,theme,material,search,ask,restore);"
        "INSERT INTO state VALUES(1,1,1,1,1,0,1);CREATE TABLE tabs(win,pos,url,active);"
        "CREATE TABLE history(url,title,visited); CREATE TABLE bookmarks(url,title,visited);"
        "INSERT INTO bookmarks VALUES('https://example.org','Example',10); PRAGMA user_version=1;",
        nullptr,nullptr,nullptr)==SQLITE_OK);
    sqlite3_close(v1);
    {Store s(old);auto data=s.load();EXPECT(data.bookmarks.size()==1 && data.bookmarks[0].folder.empty() && !data.settings.noMotion);
        EXPECT(data.settings.transparency==72 && data.settings.passwords && !data.settings.autofill);
        EXPECT(data.settings.search==Search::yandex);data.settings.search=Search::google;s.save(data);}
    {Store s(old);EXPECT(s.load().settings.search==Search::google);}
    auto damaged=path/L"damaged.sqlite";
    std::ofstream(damaged)<<"Keep this damaged file intact";
    try {Store s(damaged); EXPECT(false);}catch(std::exception&){}
    std::string line;std::getline(std::ifstream(damaged),line);
    EXPECT(line=="Keep this damaged file intact");
    EXPECT(tabs.close(b) && tabs.close(tabs.active()->id) && tabs.items.size()==1 && tabs.active()->url.empty());
    std::cout<<"PASS "<<checks<<" checks, including rollback, migration, corruption and tab order\n";
}
