#pragma once
#include <string>
#include <filesystem>
namespace glass::helly {
struct Job;
struct GoogleOAuth {
    std::wstring clientId,clientSecret,refreshToken,owner;
    ~GoogleOAuth();
    bool connected()const;
    bool save(const std::filesystem::path& directory)const;
    bool load(const std::filesystem::path& directory);
};
std::wstring importGoogleDesktopClient(const std::filesystem::path& path,GoogleOAuth& client);
std::wstring connectGoogleOAuth(GoogleOAuth& client,const std::wstring& expectedOwner,Job& job);
std::wstring refreshGoogleOAuth(const GoogleOAuth& client,Job& job,std::wstring& accessToken);
std::wstring disconnectGoogleOAuth(GoogleOAuth& client,Job& job);
bool googleOAuthCallbackValid(std::string_view raw,std::string_view state,std::string_view host);
bool googleOAuthScopes(std::wstring_view scopes);
std::string googlePkceChallenge(std::string_view verifier);
}
