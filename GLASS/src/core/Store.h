#pragma once
#include "Model.h"
#include <filesystem>
#include <functional>
#include <condition_variable>
#include <mutex>
#include <thread>
struct sqlite3;
namespace glass {
struct Accounts {
    sqlite3* db{};
    Str active=L"main";
    Str name=L"Личный";
    std::filesystem::path root;
    Accounts()=default;
    Accounts(const Accounts&)=delete;
    ~Accounts();
    static bool valid(const Str& key);
    bool open(const std::filesystem::path& directory,const Str& key={});
    bool remember(const Str& key);
    bool setName(const Str& key,Str label,bool create=false);
    std::vector<std::pair<Str,Str>> list()const;
    std::filesystem::path directory()const;
};
struct Store {
    explicit Store(const std::filesystem::path& path);
    Store(const Store&)=delete;
    ~Store();
    Data load();
    void save(const Data& data);
private:
    sqlite3* db=nullptr;
    std::optional<Data> last;
};
class Writer {
    std::mutex mutex;
    std::condition_variable signal;
    std::optional<Data> pending;
    bool stop=false;
    std::thread worker;
public:
    using Loaded = std::function<void(Data)>;
    using Error = std::function<void(bool initial)>;
    void start(std::filesystem::path path, Loaded loaded, Error failed, std::function<void()> stopped);
    void submit(Data data,bool final=false);
    ~Writer();
};
} // namespace glass
