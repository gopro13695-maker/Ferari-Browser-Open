#pragma once
#include "Agent.h"
namespace glass::helly {
// Serialize only the already-filtered public source excerpt; omit the page URL and controls.
Str deliberationEvidence(const Context& context);
// Owner-grounded public comparison queries, in deterministic search order.
std::vector<Str> comparisonResearchQueries(const Str& request);
std::optional<Action> matchingComparisonResult(const Config&,const Context&,const Str& currentUrl,const Str& request,bool fixture=false,const std::vector<Str>& visited={},const std::vector<Context>& readSources={});
bool comparisonSearchContext(const Config&,const Context&,const Str& currentUrl,const Str& request,bool fixture=false);
// Deterministic public research only for explicit general research or a comparison;
// ordinary answers, navigation and current-page requests do not opt into this flow.
std::vector<Str> publicResearchQueries(const Str& request);
std::vector<Str> publicResearchReformulations(const Str& request,bool hasEvidence);
// A model may omit links; append verifiable provenance locally. An invented
// HTTP(S) citation is rejected instead of being shown as a verified source.
std::optional<Str> checkedResearchAnswer(const Str& answer,const std::vector<Context>& sources,bool russian);
Str researchEvidenceFallback(const std::vector<Context>& sources,bool russian);
bool newResearchEvidence(const Context& source,const std::vector<Context>& alreadyRead);
bool verifiedResearchSource(const Context& context);
Str verifiedResearchLink(const Context& context,const Str& target);
}
