#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
#include <optional>
#include <map>

namespace glass {
using Id = std::uint64_t;
using Str = std::wstring;
enum class Kind { empty, address, search, rejected };
struct Input { Kind kind; Str target; };
enum class Search { duck, bing, google, yandex };
enum class Theme { system, light, dark };
enum class Material { glass, tint, opaque };
struct Settings {
    Theme theme=Theme::system;
    Material material=Material::glass;
    Search search=Search::yandex;
    bool ask=false, restore=true, noMotion=false;
    int toolbar=48;
    int transparency=72;
    bool passwords=true, autofill=false;
    unsigned startFlags=0xff;
};
struct Entry {
    Str url, title, folder;
    std::int64_t timestamp{};
    bool operator==(const Entry&) const = default;
};
struct Session {
    std::vector<Str> urls;
    size_t selected{};
    std::map<size_t,Str> groups;
    bool operator==(const Session&) const = default;
};
struct Data {
    Settings settings;
    std::vector<Session> windows;
    std::vector<Entry> history, bookmarks;
    bool clean=true;
    void visited(const Str& url, const Str& title);
    bool toggleBookmark(const Str& url,const Str& title, const Str& folder=L"");
    bool bookmarked(const Str& url) const;
};
struct Tab {
    Id id{}, navigation{}, epoch{};
    Str url, title, pending, message, group;
    bool loading{}, failed{}, crashed{}, sound{}, canBack{}, canForward{}, ready{};
    double zoom=1;
    Str label() const;
};
struct Tabs {
    std::vector<Tab> items;
    std::vector<Str> closed;
    size_t selected{};
    Id next=1;
    Tab* find(Id id);
    Tab* active() { return selected<items.size()?&items[selected]:nullptr; }
    Id add(Str url={}, bool select=true);
    bool select(Id id);
    bool close(Id id, bool remember=true);
    bool reorder(size_t from, size_t to);
    Session snapshot() const;
};
struct Url {
    Str scheme, host, port, tail;
    Str origin() const { return scheme+L"://"+host+port; }
};
std::optional<Url> parse(const Str& url);
Input resolve(Str value, Search engine=Search::yandex);
// Explicit search never interprets a query as an address or URI scheme.
Input explicitSearch(Str query,Search engine=Search::yandex,bool preferYoutube=false);
std::string utf8(const Str& text);
Str cleanLabel(const Str& text, size_t limit=256);
Str trim(const Str& text);
Str lower(Str text);
bool includes(const Entry& item,const Str& query);
} // namespace glass
