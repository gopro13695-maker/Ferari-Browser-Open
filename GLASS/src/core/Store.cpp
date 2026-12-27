#include "core/Store.h"
#include <winsqlite/winsqlite3.h>
#include <memory>
#include <stdexcept>
#include <utility>
namespace glass {
namespace {
void require(bool ok) {
    if(!ok) throw std::runtime_error("GLASS storage integrity or I/O error");
}
void sql(sqlite3* db,const char* s) {
    require(sqlite3_exec(db,s,nullptr,nullptr,nullptr)==SQLITE_OK);
}
struct Query {
    sqlite3_stmt* stmt{};
    Query(sqlite3* db,const char* s) {require(sqlite3_prepare_v2(db,s,-1,&stmt,nullptr)==SQLITE_OK);}
    ~Query(){ sqlite3_finalize(stmt); }
    bool row() {
        int rc=sqlite3_step(stmt);
        require(rc==SQLITE_ROW || rc==SQLITE_DONE);
        return rc==SQLITE_ROW;
    }
    Str text(int i=0) {
        auto p=static_cast<const wchar_t*>(sqlite3_column_text16(stmt,i));
        return p?p:L"";
    }
    auto num(int i=0) {return sqlite3_column_int64(stmt,i);}
    void bind(int i,const Str& v) {
        require(sqlite3_bind_text16(stmt,i,v.c_str(),-1,SQLITE_TRANSIENT)==SQLITE_OK);
    }
    void bind(int i,std::int64_t v) {require(sqlite3_bind_int64(stmt,i,v)==SQLITE_OK);}
    void insert() {require(!row());require(sqlite3_reset(stmt)==SQLITE_OK);}
};
void writeList(sqlite3* db,bool history,const std::vector<Entry>& list) {
    sql(db,history?"DELETE FROM history":"DELETE FROM bookmarks");
    Query q(db,history?"INSERT INTO history(url,title,folder,visited) VALUES(?,?,?,?)":
                        "INSERT INTO bookmarks(url,title,folder,visited) VALUES(?,?,?,?)");
    for(auto& e:list) {
        require(parse(e.url).has_value());
        q.bind(1,e.url); q.bind(2,e.title); q.bind(3,e.folder); q.bind(4,e.timestamp); q.insert();
    }
}
}
// A directory of display names and random identifiers, deliberately separate
// from web form data. Neither the command line nor a path includes the name.
Accounts::~Accounts(){if(db)sqlite3_close_v2(db);}
bool Accounts::valid(const Str& key){
    return key==L"main" || (key.size()==32 && key.find_first_not_of(L"0123456789abcdef")==Str::npos);
}
std::filesystem::path Accounts::directory()const{
    if(!valid(active) || root.empty())return {};
    return active==L"main"?root:root/L"Profiles"/active;
}
bool Accounts::open(const std::filesystem::path& folder,const Str& key){
    if(db || folder.empty() || !folder.is_absolute() || (!key.empty() && !valid(key)))return false;
    try {
        root=folder;
        std::filesystem::create_directories(root);
        auto file=root/L"Accounts.sqlite";
        require(sqlite3_open16(file.c_str(),&db)==SQLITE_OK);
        sqlite3_busy_timeout(db,1200);
        sql(db,"PRAGMA trusted_schema=OFF;PRAGMA synchronous=FULL;"
               "CREATE TABLE IF NOT EXISTS profiles(k TEXT PRIMARY KEY, label TEXT NOT NULL);"
               "CREATE TABLE IF NOT EXISTS last(id INTEGER PRIMARY KEY CHECK(id=1), k TEXT NOT NULL);");
        Query initial(db,"INSERT OR IGNORE INTO profiles VALUES('main',?)");
        initial.bind(1,name);initial.insert();
        if(!key.empty())active=key;
        else{
            Query last(db,"SELECT k FROM last WHERE id=1");
            if(last.row() && valid(last.text()))active=last.text();
        }
        Query find(db,"SELECT label FROM profiles WHERE k=?");
        find.bind(1,active);
        if(!find.row())return false;
        name=cleanLabel(find.text(),40);
        return !name.empty();
    }catch(...){return false;}
}
std::vector<std::pair<Str,Str>> Accounts::list()const{
    std::vector<std::pair<Str,Str>> result;
    try{
        if(db){
            Query rows(db,"SELECT k,label FROM profiles ORDER BY rowid");
            while(rows.row())if(valid(rows.text()))result.emplace_back(rows.text(),cleanLabel(rows.text(1),40));
        }
    }catch(...){result.clear();}
    return result;
}
bool Accounts::setName(const Str& key,Str label,bool create){
    if(!db || !valid(key) || (!create && key!=active))return false;
    label=cleanLabel(trim(label),40);
    if(label.empty())return false;
    try{
        Query q(db,create?"INSERT INTO profiles(label,k) VALUES(?,?)":"UPDATE profiles SET label=? WHERE k=?");
        q.bind(1,label);q.bind(2,key);q.insert();
        if(sqlite3_changes(db)!=1)return false;
        if(key==active)name=label;
        return true;
    }catch(...){return false;}
}
bool Accounts::remember(const Str& key){
    if(!db || !valid(key))return false;
    try{
        Query q(db,"INSERT OR REPLACE INTO last SELECT 1,k FROM profiles WHERE k=?");
        q.bind(1,key);q.insert();return sqlite3_changes(db)==1;
    }catch(...){return false;}
}
Store::Store(const std::filesystem::path& path) {
    static_assert(sizeof(wchar_t)==2);
    try {
        require(sqlite3_open_v2(utf8(path.wstring()).c_str(),&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,nullptr)==SQLITE_OK);
        sqlite3_busy_timeout(db,2000);
        sqlite3_limit(db,SQLITE_LIMIT_LENGTH,2*1024*1024);
        sql(db,"PRAGMA trusted_schema=OFF; PRAGMA synchronous=FULL; PRAGMA foreign_keys=ON;");
        int version{};
        {
            Query check(db,"PRAGMA quick_check(1)");
            require(check.row() && check.text()==L"ok");
            Query v(db,"PRAGMA user_version");
            require(v.row());
            version=static_cast<int>(v.num());
            require(version>=0 && version<=6);
        }
        sql(db,"BEGIN IMMEDIATE");
        if(version==0) {
            Query objects(db,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'");
            require(objects.row() && !objects.num());
            sql(db,"CREATE TABLE state(id INTEGER PRIMARY KEY CHECK(id=1),clean INTEGER NOT NULL,"
                "theme INTEGER,material INTEGER,search INTEGER,ask INTEGER,restore INTEGER);"
                "INSERT INTO state VALUES(1,1,0,0,3,0,1);"
                "CREATE TABLE tabs(win INTEGER,pos INTEGER,url TEXT,active INTEGER,PRIMARY KEY(win,pos));"
                "CREATE TABLE history(url TEXT,title TEXT,visited INTEGER);"
                "CREATE TABLE bookmarks(url TEXT UNIQUE,title TEXT,visited INTEGER);"
                "PRAGMA user_version=1;");
        }
        if(version<2) sql(db,"ALTER TABLE state ADD COLUMN motion_off INTEGER NOT NULL DEFAULT 0;"
            "ALTER TABLE history ADD COLUMN folder TEXT NOT NULL DEFAULT '';"
            "ALTER TABLE bookmarks ADD COLUMN folder TEXT NOT NULL DEFAULT '';PRAGMA user_version=2;");
        if(version<3) sql(db,"ALTER TABLE state ADD COLUMN toolbar INTEGER NOT NULL DEFAULT 48;"
            "ALTER TABLE tabs ADD COLUMN group_name TEXT NOT NULL DEFAULT '';PRAGMA user_version=3;");
        if(version<4) sql(db,"ALTER TABLE state ADD COLUMN start_flags INTEGER NOT NULL DEFAULT 255;PRAGMA user_version=4;");
        // Apply the requested change once. Later explicit choices survive restarts.
        if(version<5) sql(db,"UPDATE state SET search=3 WHERE id=1;PRAGMA user_version=5;");
        if(version<6)sql(db,"ALTER TABLE state ADD COLUMN transparency INTEGER NOT NULL DEFAULT 72;"
            "ALTER TABLE state ADD COLUMN save_passwords INTEGER NOT NULL DEFAULT 1;"
            "ALTER TABLE state ADD COLUMN autofill INTEGER NOT NULL DEFAULT 0;PRAGMA user_version=6;");
        sql(db,"COMMIT");
    } catch(...) {
        sqlite3_close_v2(db);db=nullptr;
        throw;
    }
}
Store::~Store() {sqlite3_close_v2(db);}
Data Store::load() {
    Data d;
    {
        Query q(db,"SELECT clean,theme,material,search,ask,restore,motion_off,toolbar,start_flags,transparency,save_passwords,autofill FROM state WHERE id=1");
        require(q.row());
        d.clean=q.num(0)!=0;
        d.settings.theme=static_cast<Theme>(std::clamp<std::int64_t>(q.num(1),0,2));
        d.settings.material=static_cast<Material>(std::clamp<std::int64_t>(q.num(2),0,2));
        d.settings.search=static_cast<Search>(std::clamp<std::int64_t>(q.num(3),0,3));
        d.settings.ask=q.num(4)==1;
        d.settings.restore=q.num(5)!=0;
        d.settings.noMotion=q.num(6)!=0;
        if(q.num(7)==40 || q.num(7)==44 || q.num(7)==48)d.settings.toolbar=(int)q.num(7);
        d.settings.startFlags=(unsigned)q.num(8)&255;
        d.settings.transparency=(int)std::clamp<std::int64_t>(q.num(9),0,100);
        d.settings.passwords=q.num(10)==1;
        d.settings.autofill=q.num(11)==1;
    }
    Query tabs(db,"SELECT win,pos,url,active,group_name FROM tabs ORDER BY win,pos");
    while(tabs.row()) {
        auto w=static_cast<size_t>(tabs.num(0));
        require(w<=d.windows.size() && w<256);
        if(w==d.windows.size()) d.windows.emplace_back();
        auto& current=d.windows[w];
        require(current.urls.size()==static_cast<size_t>(tabs.num(1)) && current.urls.size()<4096);
        if(tabs.num(3)) current.selected=current.urls.size();
        auto url=tabs.text(2);
        auto group=cleanLabel(tabs.text(4),64);
        if(!group.empty())current.groups[current.urls.size()]=group;
        current.urls.push_back(parse(url)?url:L"");
    }
    for(bool hist:{true,false}) {
        Query list(db,hist?"SELECT url,title,folder,visited FROM history ORDER BY rowid LIMIT 3000":
                           "SELECT url,title,folder,visited FROM bookmarks ORDER BY rowid");
        while(list.row()) {
            auto url=list.text();
            if(parse(url)) (hist?d.history:d.bookmarks).push_back(
                {url,cleanLabel(list.text(1)),cleanLabel(list.text(2),64),list.num(3)});
        }
    }
    last=d;
    return d;
}
void Store::save(const Data& d) {
    sql(db,"BEGIN IMMEDIATE");
    try {
        Query state(db,"UPDATE state SET clean=?,theme=?,material=?,search=?,ask=?,restore=?,motion_off=?,toolbar=?,start_flags=?,transparency=?,save_passwords=?,autofill=? WHERE id=1");
        state.bind(1,d.clean); state.bind(2,(int)d.settings.theme); state.bind(3,(int)d.settings.material);
        state.bind(4,(int)d.settings.search); state.bind(5,d.settings.ask); state.bind(6,d.settings.restore);
        state.bind(7,d.settings.noMotion);state.bind(8,d.settings.toolbar);state.bind(9,d.settings.startFlags);
        state.bind(10,d.settings.transparency);state.bind(11,d.settings.passwords);state.bind(12,d.settings.autofill);
        state.insert();
        if (!last || last->windows!=d.windows) {
            sql(db,"DELETE FROM tabs");
            Query tab(db,"INSERT INTO tabs(win,pos,url,active,group_name) VALUES(?,?,?,?,?)");
            for(size_t w=0;w<d.windows.size();w++) {
                auto& win=d.windows[w];
                for(size_t i=0;i<win.urls.size();i++) {
                    require(win.urls[i].empty() || parse(win.urls[i]).has_value());
                    tab.bind(1,w);tab.bind(2,i);tab.bind(3,win.urls[i]);tab.bind(4,i==win.selected);
                    tab.bind(5,win.groups.contains(i)?win.groups.at(i):Str{});tab.insert();
                }
            }
        }
        if(!last || last->history!=d.history) writeList(db,true,d.history);
        if(!last || last->bookmarks!=d.bookmarks) writeList(db,false,d.bookmarks);
        sql(db,"COMMIT");
        last=d;
    } catch(...) {
        sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);
        throw;
    }
}
void Writer::start(std::filesystem::path path, Loaded loaded, Error failed, std::function<void()> stopped) {
    worker=std::thread([=,this]{
        bool initial=true;
        try {
            Store store(path);
            auto d=store.load();
            auto previous=d.clean;
            d.clean=false;
            store.save(d);
            d.clean=previous;
            loaded(std::move(d));
            initial=false;
            for(;;) {
                std::unique_lock lock(mutex);
                signal.wait(lock,[&]{return stop || pending.has_value();});
                auto frame=std::exchange(pending,{});
                bool final=stop;
                lock.unlock();
                if (frame) store.save(*frame);
                if (final) break;
            }
        } catch(...) {failed(initial);}
        stopped();
    });
}
void Writer::submit(Data d,bool final) {
    std::lock_guard lock(mutex);
    if(stop) return;
    pending=std::move(d);
    stop=final;
    signal.notify_one();
}
Writer::~Writer() {
    {std::lock_guard lock(mutex);stop=true;signal.notify_one();}
    if(worker.joinable())worker.join();
}
} // namespace glass
