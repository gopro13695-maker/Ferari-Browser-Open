#pragma once
#include "Engine.h"
#include <thread>
#include <memory>
#include <atomic>
namespace glass {
namespace fs=std::filesystem;
fs::path localRoot();
std::wstring token();
struct Profile {
    fs::path home;
    bool transient{};
    wv::ComPtr<wv::Environment> environment;
    bool starting{};
    HRESULT status=S_OK;
    std::vector<std::function<void(HRESULT)>> waiters;
};
class Profiles {
    HANDLE lock=INVALID_HANDLE_VALUE;
    std::vector<std::jthread> workers;
    std::atomic_int tasks{};
public:
    fs::path base;
    std::shared_ptr<Profile> normal,incognito;
    bool acquire(const fs::path& dir);
    std::shared_ptr<Profile> get(bool ephemeral);
    void ensure(std::shared_ptr<Profile> p,std::function<void(HRESULT)> ready);
    void retire();
    bool idle()const{return tasks.load()==0;}
    ~Profiles();
};
} // namespace glass
