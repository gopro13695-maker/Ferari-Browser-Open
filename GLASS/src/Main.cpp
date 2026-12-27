#include "Browser.h"
#include <stdexcept>
namespace {
bool previewEnabled(){
    wchar_t value[4]{};return GetEnvironmentVariableW(L"FERARI_AUTONOMY_PREVIEW",value,4)==1&&value[0]==L'1';
}
void migratePreviewConfig(const glass::fs::path& destination){
    // Explicit one-time transfer of the encrypted DPAPI container only.
    // Production/ordinary profiles never call this function.
    if(!previewEnabled())return;
    DWORD count=GetEnvironmentVariableW(L"FERARI_PREVIEW_HELLY_CONFIG",nullptr,0);
    if(!count)return;
    if(count>32767)throw std::runtime_error("preview configuration path");
    std::wstring value(count,L'\0');DWORD length=GetEnvironmentVariableW(L"FERARI_PREVIEW_HELLY_CONFIG",value.data(),count);
    if(!length||length>=count)throw std::runtime_error("preview configuration path");
    value.resize(length);namespace fs=glass::fs;
    fs::path source(value),parent=source.parent_path(),temp=fs::temp_directory_path();
    const auto dir=parent.filename().wstring();
    const auto attributes=GetFileAttributesW(source.c_str()),folder=GetFileAttributesW(parent.c_str());
    if(!source.is_absolute()||source.filename()!=L"Helly.dat"||
       !dir.starts_with(L"GLASS-Local-{")||dir.size()!=50||!dir.ends_with(L"}")||
       !fs::equivalent(parent.parent_path(),temp)||
       attributes==INVALID_FILE_ATTRIBUTES||attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)||
       folder==INVALID_FILE_ATTRIBUTES||!(folder&FILE_ATTRIBUTE_DIRECTORY)||folder&FILE_ATTRIBUTE_REPARSE_POINT||
       fs::file_size(source)==0||fs::file_size(source)>65536)
        throw std::runtime_error("preview configuration must be an isolated temporary file");
    if(!fs::create_directory(destination)||!CopyFileW(source.c_str(),(destination/L"Helly.dat").c_str(),TRUE))
        throw std::runtime_error("preview configuration copy");
}
}
int APIENTRY wWinMain(HINSTANCE module,HINSTANCE,LPWSTR args,int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32|LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
    if(FAILED(OleInitialize(nullptr)))return 1;
    int result=1;
    try {
        glass::App app;
        auto base=glass::localRoot();
        std::wstring_view options(args);
        // Optional local-symbol test mode may accompany the existing launch modes.
        if(options==L"--local-symbols")options={};
        else if(options.starts_with(L"--local-symbols "))options.remove_prefix(16);
        else if(options.ends_with(L" --local-symbols"))options.remove_suffix(16);
        if(options==L"--temporary"){
            app.temporary=true;
            auto unique=glass::token();
            if(unique.empty())return 2;
            base=glass::fs::temp_directory_path()/(L"GLASS-Local-"+unique);
            migratePreviewConfig(base);
        }else if(options==L"--helly-preview"){
            if(!previewEnabled()||base.empty()||!base.is_absolute())return 2;
            app.temporary=true;app.hellyPreview=true;
            // Deliberate persistent test profile: independent from GlassBrowser,
            // and never reused by a normal launch or the random --temporary mode.
            base=base.parent_path()/L"FerariHellyPreview";
        }else if(options.starts_with(L"--profile ")){
            app.requestedAccount=options.substr(10);
            if(!glass::Accounts::valid(app.requestedAccount))return 2;
        }
        result=app.run(module,base);
    }catch(...){
        MessageBox(nullptr,L"Ferari не удалось продолжить работу. При следующем запуске можно восстановить вкладки.",L"Ferari",MB_ICONERROR);
    }
    OleUninitialize();
    return result;
}
