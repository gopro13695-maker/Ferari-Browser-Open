#pragma once
#include "Agent.h"
#ifdef GLASS_GMAIL_MCP_TEST
#include <functional>
#endif

namespace glass::helly {

// Dedicated Gmail MCP transport. The caller must have verified OAuth identity
// and refreshed the access token. No recipient override or generic tool proxy.
Result exchangeGmailMcp(const Request&, Job&, const Str& accessToken, const Str& verifiedSender);

#ifdef GLASS_GMAIL_MCP_TEST
std::vector<std::string> gmailMcpFixtureHeaders(const std::string& data);
struct GmailMcpFixtureResponse {
    long status{200};
    std::string contentType{"application/json"},body;
};
using GmailMcpFixtureRpc=std::function<GmailMcpFixtureResponse(const std::string&)>;
Result exchangeGmailMcpFixture(const Request&,Job&,const Str& verifiedSender,
                               GmailMcpFixtureRpc,std::string nonce,unsigned timeoutMs=3000);
#endif
} // namespace glass::helly
