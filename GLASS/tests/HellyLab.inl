// Production-shaped URLs without public network requests, certificates, accounts or live API.
// The filter is installed before the first navigation in the disposable GlassLab profile.
// Every intercepted resource gets a response, including off-list documents and favicons.
void Lab::configureContextFixture(View* web,ComPtr<ICoreWebView2Environment> env){
    EventRegistrationToken token{};
    const auto hr=web->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
        [this,env](auto*,auto* args)->HRESULT{
        ComPtr<ICoreWebView2WebResourceRequest> req;Text uri,method;
        COREWEBVIEW2_WEB_RESOURCE_CONTEXT kind{};
        if(SUCCEEDED(args->get_Request(&req))&&req){req->get_Uri(&uri.p);req->get_Method(&method.p);}
        args->get_ResourceContext(&kind);
        const Str address=uri.str();const bool document=kind==COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT&&method.str()==L"GET";
        std::string html;std::string route;int status=403;bool redirectFixture=false;
        const auto results=[](const std::string& links){
            return std::string("<!doctype html><meta charset=utf-8><title>Search results</title><style>body{font:18px sans-serif}a{display:block;margin:10px}</style><main id=search-result aria-busy=true>Loading</main><script>setTimeout(()=>{const root=document.querySelector('main');root.removeAttribute('aria-busy');root.innerHTML=\"")+links+"\"},1000)</script>";
        };
        // Generic semantics are deliberately exercised on TWO unrelated synthetic hosts.
        // No audio source, external media, subscriptions, or account traffic exists.
        if(document&&chromeFixture()&&address==http+L"/full-mode-document"){
            route="chrome-document";html="<!doctype html><meta charset=utf-8><title>Long public research document</title><main><h1>Long public research document</h1><p>Synthetic native browser preferences fixture.</p></main>";
        }else if(document&&chromeFixture()&&address==http+L"/auto-public"){
            route="chrome-second";html="<!doctype html><meta charset=utf-8><title>Public research example</title><main><h1>Public research example</h1></main>";
        }else if(document&&chromeFixture()&&address==L"https://leafplayer.net/chrome-target"){
            route="chrome-mixed-target";html="<!doctype html><meta charset=utf-8><title>Mixed task synthetic destination</title><main><h1>Mixed destination verified</h1><form data-private='true'><input type=password value=MIXED_PRIVATE_CANARY></form></main>";
        }else if(document&&chromeFixture()&&address==L"https://leafplayer.net/chrome-failure"){
            // Real unexpected redirect in the isolated fixture. No HTTP error
            // page can masquerade as a successful requested navigation.
            route="chrome-mixed-failure";redirectFixture=true;
        }else if(document&&semanticTestPage(address)){
            const bool aster=address.starts_with(L"https://aster-audio.org/");
            const bool library=address==L"https://aster-audio.org/library";
            const bool ambiguous=address==L"https://leafplayer.net/ambiguous";
            const bool guarded=address==L"https://leafplayer.net/protected";
            route=aster?(library?"aster-library":"aster-home"):(ambiguous?"leaf-ambiguous":guarded?"leaf-protected":"leaf-home");
            html=std::string("<!doctype html><meta charset=utf-8><title>")+(aster?"Aster Audio":"Leaf Player")+"</title>"
            "<style>body{font:18px sans-serif;padding:24px}section{display:block;border:1px solid gray;padding:14px;margin:12px}nav a, button{display:inline-block;padding:12px;margin:8px}</style>"
            "<header><nav>"+(aster?std::string("<a href='/library'>Коллекция</a><a href='/unrelated'>Каталог</a>"):std::string("<a href='/catalogue'>Browse</a>"))+"</nav></header>"
            "<main><h1>"+(aster?std::string(library?"Aster Audio — Коллекция":"Aster Audio"):std::string("Leaf Player"))+"</h1>"
            "<section role='region' aria-label='Current player' id='now-playing'><h2>Fixture clip one</h2><a id='current-item' data-track-id='fixture-one' aria-current='true' href='/track/fixture-one'>Fixture clip one</a><button id='playback' aria-label='Play'>Play</button>"
            "<button id='reaction' aria-label='Like' aria-pressed='false'>Like</button></section>";
            if(ambiguous)html+="<section role='region' aria-label='Current player' id='other-playing'><h2>Fixture clip two</h2><a data-track-id='fixture-two' aria-current='true' href='/track/fixture-two'>Fixture clip two</a><button id='playback2' aria-label='Play'>Play</button><button id='reaction2' aria-label='Like' aria-pressed='false'>Like</button></section>";
            if(guarded)html+="<form data-private='true'><label>Private account <input type=password value=SEMANTIC_PRIVATE_SENTINEL></label></form>";
            html+=R"HTML(<output id='counts'>0|0|0</output></main><script>
                let played=0,liked=0,other=0;
                function report(){document.getElementById('counts').textContent=[played,liked,other].join('|')}
                const play=document.querySelector('#playback');
                play.addEventListener('click',()=>{++played;report();setTimeout(()=>{const next=play.getAttribute('aria-label')==='Play'?'Pause':'Play';play.textContent=next;play.setAttribute('aria-label',next)},180)});
                const reaction=document.querySelector('#reaction');
                reaction.addEventListener('click',()=>{++liked;report();setTimeout(()=>{reaction.setAttribute('aria-pressed',String(reaction.getAttribute('aria-pressed')==='false'))},180)});
                document.querySelector('#playback2')?.addEventListener('click',()=>{++other;report()});
                document.querySelector('#reaction2')?.addEventListener('click',()=>{++other;report()});
                </script>)HTML";
        }else if(document&&address==explicitSearch(L"канал янтарный маяк",Search::yandex).target){
            route="channel-search";
            html=results("<a class='OrganicTitle-Link' href='https://www.youtube.com/@amberweather'>Янтарный прогноз</a><a class='OrganicTitle-Link' href='https://www.youtube.com/@amberbeacon'>Янтарный Маяк — канал на YouTube</a>");
        }else if(document&&address==explicitSearch(L"fern audio",Search::yandex).target){
            route="service-search";
            html=results("<a class='OrganicTitle-Link' href='https://maps.fern.net/'>Fern Maps</a><a class='OrganicTitle-Link' href='https://audio.fern.net/'>Fern Audio</a>");
        }else if(document&&contextTurnFixture()&&address==explicitSearch(L"cobalt loom",Search::yandex).target){
            route="ambiguous-service";html=results("<a class='OrganicTitle-Link' href='https://cobaltloom.net/'>Cobalt Loom Design Studio</a><a class='OrganicTitle-Link' href='https://cobaltloom.org/'>Cobalt Loom Open Catalogue</a>");
        }else if(document&&contextTurnFixture()&&address==explicitSearch(L"copper wisp",Search::yandex).target){
            route="stale-service";html=results("<a class='OrganicTitle-Link' href='https://stale.example.org/'>Unrelated public index</a>");
        }else if(document&&contextTurnFixture()&&address==explicitSearch(L"Что лучше Vega Duo или Orion Fold 8",Search::yandex).target){
            route="research-search";
            html=results("<ul><li><a class='OrganicTitle-Link' href='https://wall.example.org/phone-compare/vega-duo-vs-orion-fold-8'>Vega Duo vs Orion Fold 8 detailed comparison</a></li><li><a class='OrganicTitle-Link' href='https://reviews.example.org/compare-vega-duo-orion-fold-8'><h2>Vega Duo vs Orion Fold 8 comparison</h2></a></li><li><a class='OrganicTitle-Link' href='https://bench.example.net/compare-vega-duo-orion-fold-8'>Vega Duo vs Orion Fold 8 independent bench comparison</a></li><li><a class='OrganicTitle-Link' href='https://devices.example.com/compare-vega-duo-orion-fold-8'>Vega Duo vs Orion Fold 8 field comparison</a></li></ul>");
        }else if(document&&contextTurnFixture()&&address==L"https://wall.example.org/phone-compare/vega-duo-vs-orion-fold-8"){
            route="research-unreadable";html="<title>Vega Duo vs Orion Fold 8</title><meta name=robots content=noindex><main><article><h1>Vega Duo vs Orion Fold 8</h1><p>RESEARCH_BLOCKED_SOURCE_CANARY</p></article></main>";
        }else if(document&&contextTurnFixture()&&(address==L"https://bench.example.net/compare-vega-duo-orion-fold-8"||address==L"https://devices.example.com/compare-vega-duo-orion-fold-8")){
            const bool bench=address.starts_with(L"https://bench.");route=bench?"research-bench":"research-devices";
            html=R"HTML(<!doctype html><meta charset="utf-8"><title>Vega Duo vs Orion Fold 8 comparison</title><meta name="description" content="Synthetic independent comparison"><link rel="canonical" href=")HTML"+utf8(address)+R"HTML("><main><article><h1>Vega Duo vs Orion Fold 8</h1><p>)HTML"+(bench?"SECOND_REVIEW_EVIDENCE":"THIRD_REVIEW_EVIDENCE")+R"HTML(: Independent controlled technical comparison. Vega Duo uses a 7.6 inch display and weighs 180 grams. Orion Fold 8 has a 7.9 inch display and weighs 223 grams. Both phones were tested over a full day of travel with identical network conditions. Orion costs less, whereas Vega lasts longer and fits most pockets. Vega has the better measured endurance and Orion has more screen area. Hinge durability needs longer follow-up and is not established by either test.</p><p>Battery results were measured on both devices using the same screen brightness and a repeated browsing workload. This is a comparison of synthetic devices only.</p></article></main>)HTML";
        }else if(document&&contextTurnFixture()&&address==L"https://reviews.example.org/compare-vega-duo-orion-fold-8"){
            route="research-article";html=R"HTML(<!doctype html><meta charset="utf-8"><title>Vega Duo vs Orion Fold 8 comparison</title>
              <link rel="canonical" href="https://reviews.example.org/compare-vega-duo-orion-fold-8"><meta name="description" content="Independent synthetic comparison">
              <style>body{font:18px sans-serif;margin:24px}#cookie{position:fixed;z-index:900;inset:0;background:white;padding:36px}button{padding:12px;margin:12px}article{max-width:1000px}</style>
              <main><article><h1>Vega Duo vs Orion Fold 8</h1><p>Two synthetic devices compared by measurements.</p>
              <div style="height:950px"></div><h2>Tests and measurements</h2>
              <p>RESEARCH_OFFSCREEN_EVIDENCE: Vega Duo weighs 180 grams and Orion Fold 8 weighs 223 grams. Vega Duo uses a 7.6 inch display and lasts 14 hours in a controlled browsing measurement; Orion Fold 8 has a 7.9 inch display and lasts 11 hours under the same test. The measured endurance is relevant to travel. Our measurements use identical brightness and network conditions.</p>
              <p>Vega Duo costs 1000 units and Orion Fold 8 costs 900 units. Orion offers more screen area and is cheaper, whereas Vega travels more comfortably. The comparison does not establish durable hinge performance. Both models have similar display brightness in these tests.</p>
              <dl><dt>Replicate metric</dt><dd>RESEARCH_SPEC_LIST</dd></dl>
              <div style="height:3px;overflow:hidden"><p style="margin-top:120px">RESEARCH_CLIPPED_CANARY</p></div>
              <p id="cookie-status">OPTIONAL_DECISION_PENDING</p><div hidden>RESEARCH_HIDDEN_CANARY</div>
              <section id="comments"><p>RESEARCH_COMMENT_CANARY</p></section></article></main>
              <div role="dialog" aria-modal="true" id="cookie"><h2>Cookie privacy consent</h2><p>Choose whether to allow optional cookies for advertising.</p><button id="options">More options</button><button id="accept">Accept all</button></div>
              <script>
              const modal=document.getElementById('cookie'),status=document.getElementById('cookie-status');
              document.getElementById('accept').onclick=()=>{status.textContent='RESEARCH_ACCEPTED_CANARY';modal.remove()};
              document.getElementById('options').onclick=()=>{modal.innerHTML='<h2>Cookie privacy consent</h2><p>Manage optional cookies and advertising.</p><button id="reject">Reject all</button>';document.getElementById('reject').onclick=()=>{status.textContent='OPTIONAL_COOKIES_DECLINED';modal.remove()}};
              </script>)HTML";
        }else if(document&&address==L"https://www.youtube.com/@amberbeacon"){
            route="channel";html="<!doctype html><meta charset=utf-8><title>Amber Beacon</title><header><button id=avatar-btn>CTX_ACCOUNT_SENTINEL</button></header><ytd-browse page-subtype=channels><main><h1>Amber Beacon</h1><section id=comments>CTX_COMMENT_SENTINEL</section></main></ytd-browse><form><input type=password value=CTX_CREDENTIAL_SENTINEL></form>";
        }else if(document&&address==L"https://audio.fern.net/"){
            route="service";html="<!doctype html><meta charset=utf-8><title>Fern Audio</title><link rel=canonical href='https://audio.fern.net/'><meta name=description content='Public audio guide'><main><article><h1>Fern Audio</h1><p>CTX_FERN_PUBLIC: our instrument is a marimba.</p></article></main>";
        }
        if(!route.empty()){status=redirectFixture?302:200;++events["ctx-"+route];log<<"context fixture document: "<<route<<std::endl;}
        else if(document){++events["ctx-unmatched"];log<<"context fixture blocked unexpected document: "<<utf8(address)<<std::endl;}
        else status=204;
        ComPtr<IStream> stream;
        if(!html.empty()){
            HRESULT r=CreateStreamOnHGlobal(nullptr,TRUE,&stream);
            if(SUCCEEDED(r)){ULONG n{};r=stream->Write(html.data(),ULONG(html.size()),&n);if(n!=html.size())r=E_FAIL;
                LARGE_INTEGER start{};if(SUCCEEDED(r))r=stream->Seek(start,STREAM_SEEK_SET,nullptr);}
            if(FAILED(r)){stream.Reset();status=500;finish(10);}
        }
        ComPtr<ICoreWebView2WebResourceResponse> res;
        Str headers=L"Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nContent-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'\r\n";
        if(redirectFixture)headers+=L"Location: https://leafplayer.net/chrome-unexpected\r\n";
        HRESULT result=env->CreateWebResourceResponse(stream.Get(),status,status==200?L"OK":status==204?L"No Content":status==302?L"Found":L"Blocked",headers.c_str(),&res);
        if(FAILED(result)||!res||FAILED(args->put_Response(res.Get()))){finish(10);return E_FAIL;}
        return S_OK;
    }).Get(),&token);
    if(FAILED(hr))finish(10);
}

static LRESULT CALLBACK stableControlWatch(HWND h,UINT m,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    auto count=reinterpret_cast<int*>(data);
    if(m==WM_SHOWWINDOW)++*count;
    if(m==WM_WINDOWPOSCHANGING&&
       (reinterpret_cast<WINDOWPOS*>(lp)->flags&(SWP_SHOWWINDOW|SWP_HIDEWINDOW)))++*count;
    return DefSubclassProc(h,m,wp,lp);
}
static LRESULT CALLBACK themePaintWatch(HWND h,UINT m,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    if(m==WM_PAINT)++*reinterpret_cast<int*>(data);
    return DefSubclassProc(h,m,wp,lp);
}
void Lab::hellyTests(){
    fs::create_directories(home/L"screens");
    sizeView(1140,780,1,false);
    auto withinBounds=[this]{
        auto& h=w->helly;RECT area{};GetClientRect(h.h,&area);
        RECT pane{};GetWindowRect(h.h,&pane);MapWindowPoints(nullptr,w->h,reinterpret_cast<POINT*>(&pane),2);
        if(pane.left<=0||pane.top<=0||pane.right>=w->client.right||pane.bottom>=w->client.bottom||
           std::abs(pane.top-(w->client.right-pane.right))>1||
           w->client.bottom-pane.bottom+1<pane.top||
           !h.frame.visible||!IsWindowVisible(h.frame.h)){log<<"Pane inset or backing failed"<<std::endl;return false;}
        RECT dock=w->dockScreen;MapWindowPoints(nullptr,w->h,reinterpret_cast<POINT*>(&dock),2);
        const int pad=std::lround(ui::Compact::margin*w->dockFactor*w->dpi);
        InflateRect(&dock,-pad,-pad);RECT dockOverlap{};
        if(std::abs((dock.left+dock.right)*.5f-w->client.right*.5f)>1.1f||
           IntersectRect(&dockOverlap,&dock,&pane)){log<<"Dock center or pane collision failed"<<std::endl;return false;}
        if(w->colors.mode==Material::glass&&h.frame.glass&&w->colors.transparency>0&&
           (!IsWindowVisible(h.frame.backing.hwnd())||h.paneAlpha==255)){log<<"Expected translucent pane"<<std::endl;return false;}
        std::vector<HWND> items{h.endpoint,h.model,h.fallback,h.secret,h.composer,h.googleOwner};
        for(auto [id,button]:h.buttons){(void)id;items.push_back(button);}
        std::vector<RECT> boxes;
        for(auto item:items){
            if(!item||!IsWindowVisible(item))continue;
            RECT r{};GetWindowRect(item,&r);MapWindowPoints(nullptr,h.h,reinterpret_cast<POINT*>(&r),2);
            if(r.left<0||r.top<0||r.right>area.right||r.bottom>area.bottom||r.right<=r.left||r.bottom<=r.top){
                log<<"Helly control out of bounds id="<<GetDlgCtrlID(item)<<"\n";return false;
            }
            for(auto b:boxes){RECT overlap{};if(IntersectRect(&overlap,&r,&b)&&
                overlap.right-overlap.left>2 && overlap.bottom-overlap.top>2){
                log<<"Helly controls overlap id="<<GetDlgCtrlID(item)<<"\n";return false;
            }}
            boxes.push_back(r);
        }
        if(h.setup&&!h.setupMail){
            RECT key{},eye{},provider{},save{};
            GetWindowRect(h.secret,&key);GetWindowRect(h.buttons.at(875),&eye);
            GetWindowRect(h.buttons.at(885),&provider);GetWindowRect(h.buttons.at(876),&save);
            POINT origin{};ClientToScreen(h.h,&origin);
            const float inset=ui::Compact::inset(w->client.bottom/w->dpi)*w->dpi;
            const float left=origin.x+inset,right=origin.x+area.right-inset;
            auto aligned=[](double one,double two){return std::abs(one-two)<=1.2;};
            if(!aligned(key.left,left+ui::Compact::fieldPadding*w->dpi)||!aligned(key.right,eye.left)||
               !aligned((key.top+key.bottom)*.5f,(eye.top+eye.bottom)*.5f)||
               !aligned(eye.right,right)||!aligned(provider.left,left)||!aligned(provider.right,right)||
               !aligned(save.left,left)||!aligned(save.right,right)||!aligned(save.bottom,origin.y+area.bottom-inset)){
                log<<"Setup field alignment failed at "<<w->dpi<<"x"<<std::endl;return false;
            }
            for(auto edit:{h.model,h.endpoint,h.fallback})if(IsWindowVisible(edit)){
                RECT entry{};GetWindowRect(edit,&entry);
                if(!aligned(entry.left,key.left)||!aligned(entry.right,right-ui::Compact::fieldPadding*w->dpi))return false;
            }
        }
        return true;
    };
    auto setAutomation=[this,withinBounds](bool context,bool actions){
        auto& h=w->helly;
        if(h.setup||h.busy()||h.config.mode!=helly::Mode::api||
           IsWindowVisible(h.buttons.at(886))||IsWindowVisible(h.buttons.at(887))||IsWindowVisible(h.buttons.at(893))){finish(69);return false;}
        h.command(872);
        if(!h.setup||!IsWindowVisible(h.buttons.at(886))||!IsWindowVisible(h.buttons.at(887))||
           !IsWindowEnabled(h.buttons.at(886))||!IsWindowEnabled(h.buttons.at(887))||!IsWindowVisible(h.buttons.at(893))||!IsWindowEnabled(h.buttons.at(893))||!withinBounds()){finish(69);return false;}
        if(h.config.autoContext!=context)h.command(886);
        if(h.config.safeAutonomy!=actions)h.command(887);
        h.command(876);
        if(h.setup||h.config.autoContext!=context||h.config.safeAutonomy!=actions||
           IsWindowVisible(h.buttons.at(886))||IsWindowVisible(h.buttons.at(887))||IsWindowVisible(h.buttons.at(893))){finish(69);return false;}
        return true;
    };
    auto sameFooter=[this]{
        auto& h=w->helly;
        const auto face=h.composerBounds();RECT attach{};GetWindowRect(h.buttons.at(877),&attach);
        POINT o{};ClientToScreen(h.h,&o);
        const float d=w->dpi,f=w->dockFactor,expected=ui::Compact::diameter*d*f;
        const float inset=ui::Compact::inset(w->client.bottom/d)*d;
        const float bottom=o.y+face.bottom*d,expectedBottom=o.y+h.formHeight-inset;
        const auto gap=o.x+face.left*d-attach.right;
        log<<"footer plus="<<attach.bottom-attach.top<<" field="<<ui::height(face)*d<<" expected="<<expected<<" bottom delta="<<std::abs(bottom-attach.bottom)<<" gap="<<gap<<"\n";
        RECT identity{},reset{},dismiss{};GetWindowRect(h.buttons.at(872),&identity);
        GetWindowRect(h.buttons.at(881),&reset);GetWindowRect(h.buttons.at(871),&dismiss);
        const float center=(identity.left+identity.right)*.5f,centerExpected=o.x+h.formWidth*.5f;
        const auto leftGap=identity.left-reset.right,rightGap=dismiss.left-identity.right;
        log<<"header center difference="<<std::abs(center-centerExpected)<<" gap symmetry="<<std::abs(leftGap-rightGap)<<"\n";
        RECT edit{};GetWindowRect(h.composer,&edit);
        const float textCenter=(edit.top+edit.bottom)*.5f;
        if(std::abs(attach.left-o.x-inset)>1.2f||std::abs(h.formWidth-face.right*d-inset)>1.2f||
           std::abs(reset.top-o.y-inset)>1.2f||std::abs(reset.left-attach.left)>1||
           std::abs(dismiss.right-(o.x+face.right*d))>1.2f||
           std::abs(textCenter-o.y-ui::midY(face)*d)>1.2f||
           std::abs(edit.left-o.x-(face.left+ui::Compact::fieldPadding)*d)>1.2f)return false;
        if(std::abs(center-centerExpected)>1.2f||std::abs(leftGap-rightGap)>1.2f||
           std::abs(float(identity.bottom-identity.top)-expected)>1.2f||
           std::abs(float(reset.bottom-reset.top)-expected)>1.2f||
           std::abs(float(dismiss.bottom-dismiss.top)-expected)>1.2f)return false;
        return std::abs(float(attach.bottom-attach.top)-expected)<=1.2f&&
            std::abs(ui::height(face)*d-expected)<=1.2f&&std::abs(bottom-attach.bottom)<=1.2f&&
            std::abs(bottom-expectedBottom)<=1.2f&&std::abs(gap-ui::Compact::gap*d)<=1.2f;
    };
    auto message=[this](const wchar_t* text){
        SetWindowTextW(w->helly.composer,text);
        w->helly.command(878);
    };
    auto has=[this](const wchar_t* text){
        return std::any_of(w->helly.transcript.begin(),w->helly.transcript.end(),
            [&](const auto& b){return b.text.find(text)!=Str::npos;});
    };
    auto queueReactions=[this,message,has](std::function<void()> done){
    next("Full Mode reaction fixture loaded",[this]{return at(L"/watch?v=ABCDEFGHIJK");},[this,message]{
        message((L"Поставь лайк "+http+L"/watch?v=ABCDEFGHIJK").c_str());
    });
    next("Direct user Like executes once with verified desired state, no API or approval",[this,has]{
        return !w->helly.busy()&&!w->helly.awaitingApproval()&&has(L"Лайк поставлен.")&&w->helly.taskActions==1&&w->helly.taskRounds==0;
    },[this]{script(*w,L"document.querySelector('#like').getAttribute('aria-pressed')+'|'+document.querySelector('#count').textContent");},18000);
    next("Like state and one actual click verified",[this]{return scriptDone&&answer==L"\"true|1\"";},[this,message]{
        message((L"Поставь лайк "+http+L"/watch?v=ABCDEFGHIJK").c_str());
    });
    next("Repeated explicit Like preserves desired state with no toggle",[this,has]{
        return !w->helly.busy()&&!w->helly.awaitingApproval()&&has(L"Лайк уже поставлен.")&&w->helly.taskActions==0&&w->helly.taskRounds==0;
    },[this]{script(*w,L"document.querySelector('#like').getAttribute('aria-pressed')+'|'+document.querySelector('#count').textContent");},18000);
    next("No duplicate engagement click",[this]{return scriptDone&&answer==L"\"true|1\"";},[this,message]{message(L"Убери");});
    next("Contextual undo of verified previous Like works without API or approval",[this,has]{
        return !w->helly.busy()&&!w->helly.awaitingApproval()&&has(L"Лайк снят.")&&w->helly.taskActions==1&&w->helly.taskRounds==0;
    },[this]{script(*w,L"document.querySelector('#like').getAttribute('aria-pressed')+'|'+document.querySelector('#count').textContent");},18000);
    next("Contextual undo changed the correct control once",[this]{return scriptDone&&answer==L"\"false|2\"";},[this,message]{message(L"Убери");});
    next("Repeated remove is a no-op, not a toggle",[this,has]{
        return !w->helly.busy()&&!w->helly.awaitingApproval()&&has(L"Лайк уже отсутствует.")&&w->helly.taskActions==0&&w->helly.taskRounds==0;
    },[this]{script(*w,L"document.querySelector('#like').getAttribute('aria-pressed')+'|'+document.querySelector('#count').textContent");},18000);
    next("No duplicate removal click",[this]{return scriptDone&&answer==L"\"false|2\"";},[this,message]{message(L"Верни");});
    next("Contextual restore sets the original desired state once",[this,has]{
        return !w->helly.busy()&&!w->helly.awaitingApproval()&&has(L"Лайк поставлен.")&&w->helly.taskActions==1&&w->helly.taskRounds==0;
    },[this]{script(*w,L"document.querySelector('#like').getAttribute('aria-pressed')+'|'+document.querySelector('#count').textContent");},18000);
    next("Restored state and exact click count verified",[this]{return scriptDone&&answer==L"\"true|3\"";},[this,message]{
        w->helly.command(881);message(L"Убери");
    });
    next("New chat cannot undo an old interaction",[this,has]{
        return !w->helly.busy()&&!w->helly.awaitingApproval()&&has(L"Что именно убрать?")&&w->helly.taskActions==0&&w->helly.taskRounds==0;
    },[this]{script(*w,L"document.querySelector('#like').getAttribute('aria-pressed')+'|'+document.querySelector('#count').textContent");},18000);
    next("New chat keeps prior page state untouched",[this]{return scriptDone&&answer==L"\"true|3\"";},[this,done]{done();});
    };
    if(semanticFixture()){
        next("Isolated generic semantic fixture", [this]{return w->helly.h&&w->helly.launcher.visible&&!w->helly.open;},[this]{w->helly.toggle();});
        next("Configure only synthetic local model for negative checks",[this]{return w->helly.open&&w->helly.setup&&w->helly.slide>.97f;},[this]{
            auto& h=w->helly;h.command(885);h.command(874);
            SetWindowTextW(h.endpoint,(http+L"/v1/chat/completions").c_str());SetWindowTextW(h.model,L"generic-semantic-fixture");
            SetWindowTextW(h.fallback,L"");SetWindowTextW(h.secret,L"fixture-local-key");h.command(876);
        });
        next("Full Mode fixture opens synthetic Aster Audio",[this]{return w->helly.configured&&!w->helly.setup;},[this]{
            auto& h=w->helly;h.command(872);if(!h.config.fullMode)h.command(893);h.command(876);
            if(!h.config.fullMode||!h.config.safeAutonomy||!h.config.autoContext||h.setup||h.config.mode!=helly::Mode::api||
                h.config.endpoint!=http+L"/v1/chat/completions"||h.config.model!=L"generic-semantic-fixture"||!h.config.fallbackModel.empty()){finish(69);return;}
            w->navigate(tab()->id,L"https://aster-audio.org/");
        });
        auto idle=[this](int actions){auto& h=w->helly;return !h.busy()&&!h.awaitingApproval()&&h.proposed.empty()&&h.taskRounds==0&&h.taskActions==actions;};
        auto state=[this]{script(*w,L"document.getElementById('playback').getAttribute('aria-label')+'|'+document.getElementById('reaction').getAttribute('aria-pressed')+'|'+document.getElementById('counts').textContent");};
        auto probe=[this,idle,state](std::string name,int actions,const wchar_t* expected,Task after,bool success=true){
            next(name+" completes natively",[this,idle,actions,success]{
                return idle(actions)&&(success?w->helly.mood==3:w->helly.mood!=3)&&events["ctx-unmatched"]==0;
            },state,20000);
            next(name+" actual DOM and exact click count",[this,expected]{return scriptDone&&answer==expected;},std::move(after));
        };
        next("Aster homepage loaded",[this]{return loaded(*w,L"https://aster-audio.org/");},[message]{message(L"Можешь открыть мою коллекцию");});
        next("Observed collection href opened on same origin",[this,idle]{
            Text actual;return idle(1)&&w->helly.mood==3&&loaded(*w,L"https://aster-audio.org/library")&&
                SUCCEEDED(w->web()->get_Source(&actual.p))&&actual.str()==L"https://aster-audio.org/library"&&events["ctx-aster-library"]==1;
        },[message]{message(L"Включи трек");},10000);
        probe("Play target",1,L"\"Pause|false|1|0|0\"",[message]{message(L"Включи трек");});
        probe("Repeated play is a no-op",0,L"\"Pause|false|1|0|0\"",[message]{message(L"Поставь лайк");});
        probe("Like desired state",1,L"\"Pause|true|1|1|0\"",[message]{message(L"Поставь лайк");});
        probe("Repeated Like is a no-op",0,L"\"Pause|true|1|1|0\"",[message]{message(L"Убери");});
        probe("Short contextual remove applies once",1,L"\"Pause|false|1|2|0\"",[message]{message(L"Убери");});
        probe("Repeated contextual removal is a no-op",0,L"\"Pause|false|1|2|0\"",[message]{message(L"Поставь лайк");});
        probe("Like verified before changing current item",1,L"\"Pause|true|1|3|0\"",[this]{
            script(*w,L"(()=>{const e=document.querySelector('#current-item');e.dataset.trackId='fixture-replacement';e.href='/track/fixture-replacement';e.textContent='Fixture replacement clip';return true})()");
        });
        next("Same-document current item replacement confirmed",[this]{return scriptDone&&answer==L"true";},[message]{message(L"Убери");});
        probe("Stale Like cannot be removed from a different current item",0,L"\"Pause|true|1|3|0\"",[this]{w->navigate(tab()->id,L"https://leafplayer.net/");},false);
        next("Independent Leaf Player document loaded",[this]{return loaded(*w,L"https://leafplayer.net/");},[message]{message(L"Убери");});
        probe("Old Like cannot affect new document",0,L"\"Play|false|0|0|0\"",[message]{message(L"Play the track");},false);
        probe("Second unrelated host Play uses real local semantic control",1,L"\"Pause|false|1|0|0\"",[message]{message(L"Like this track");});
        probe("Second unrelated host Like uses real local semantic control",1,L"\"Pause|true|1|1|0\"",[this]{w->navigate(tab()->id,L"https://leafplayer.net/ambiguous");});
        next("Ambiguous player fixture loaded",[this]{return loaded(*w,L"https://leafplayer.net/ambiguous");},[message]{message(L"Поставь лайк");});
        probe("Equally matching players must not be mutated",0,L"\"Play|false|0|0|0\"",[this]{w->navigate(tab()->id,L"https://leafplayer.net/protected");},false);
        next("Private marked fixture loaded",[this]{return loaded(*w,L"https://leafplayer.net/protected");},[message]{message(L"Поставь лайк");});
        probe("Protected page must not export data or mutate controls",0,L"\"Play|false|0|0|0\"",[this]{finish();},false);
        return;
    }
    if(contextTurnFixture()){
        next("Isolated HTTPS context-turn fixture", [this]{return w->helly.h&&w->helly.launcher.visible&&!w->helly.open;},
            [this]{w->helly.toggle();});
        next("Configure only the offline chat endpoint",[this]{return w->helly.open&&w->helly.setup&&w->helly.slide>.97f;},[this]{
            auto& h=w->helly;h.command(885);h.command(874);
            SetWindowTextW(h.endpoint,(http+L"/v1/chat/completions").c_str());SetWindowTextW(h.model,L"context-turn-fixture");
            SetWindowTextW(h.fallback,L"");SetWindowTextW(h.secret,L"fixture-local-key");h.command(876);
        });
        next("Start named channel from an empty document",[this]{return w->helly.configured&&!w->helly.setup;},[this,message]{
            auto& h=w->helly;h.command(872);if(!h.config.fullMode)h.command(893);h.command(876);
            if(!h.config.fullMode||!h.config.safeAutonomy||!h.config.autoContext||h.setup||h.config.mode!=helly::Mode::api||
                h.config.endpoint!=http+L"/v1/chat/completions"||h.config.model!=L"context-turn-fixture"||!h.config.fallbackModel.empty()){finish(69);return;}
            host->data.settings.search=Search::yandex;
            message(L"Открой канал Янтарный Маяк");
        });
        auto verified=[this](const wchar_t* url){
            auto& h=w->helly;auto t=tab();Text actual;
            return !h.busy()&&!h.awaitingApproval()&&h.proposed.empty()&&t&&!t->loading&&!t->failed&&t->pending.empty()&&
                t->url==url&&w->web()&&SUCCEEDED(w->web()->get_Source(&actual.p))&&actual.str()==url;
        };
        next("Verified protected channel load ends without provider read, approval or error",[this,verified]{
            auto& h=w->helly;
            return verified(L"https://www.youtube.com/@amberbeacon")&&h.mood==3 /* Helly success, not merely idle */&&
                h.taskRounds==0&&h.taskActions==2&&events["ctx-channel-search"]==1&&events["ctx-channel"]==1&&events["ctx-unmatched"]==0;
        },[message]{message(L"Открой Fern Audio");},16000);
        next("Independent service uses a fresh scoped search and resolves once",[this,verified]{
            auto& h=w->helly;
            return verified(L"https://audio.fern.net/")&&h.mood==3 /* Helly success, not merely idle */&&h.taskRounds==0&&h.taskActions==2&&
                events["ctx-service-search"]==1&&events["ctx-service"]==1&&events["ctx-channel"]==1&&events["ctx-unmatched"]==0;
        },[message]{message(L"Что написано на этой странице?");},16000);
        next("Relative read uses only the new service page and never the old channel",[this,has,verified]{
            auto& h=w->helly;
            return verified(L"https://audio.fern.net/")&&h.taskRounds==1&&h.taskActions==0&&has(L"CTX_FRESH_RELATIVE_DONE")&&
                events["ctx-unmatched"]==0&&events["ctx-channel-search"]==1&&events["ctx-service-search"]==1;
        },[message]{message(L"Открой Cobalt Loom");},16000);
        next("model cannot claim a named destination after opening only an ambiguous search",[this,has]{
            auto& h=w->helly;
            return !h.busy()&&!h.awaitingApproval()&&h.mood!=3&&h.taskActions==1&&h.taskRounds==1&&
                tab()->url==explicitSearch(L"cobalt loom",Search::yandex).target&&events["ctx-ambiguous-service"]==1&&
                events["ctx-unmatched"]==0&&!has(L"FALSELY_OPENED_CORE")&&has(L"Какой открыть?")&&
                has(L"https://cobaltloom.net/")&&has(L"https://cobaltloom.org/");
        },[message]{message(L"Открой Copper Wisp");},18000);
        next("user changes tab while the named service response is pending",[this]{
            return bool(w->helly.job)&&events["ctx-stale-service"]==1;
        },[this]{w->add(L"");});
        next("late named answer cannot claim success or navigate newly selected tab",[this,has]{
            return elapsed()>1600&&!w->helly.busy()&&!w->helly.awaitingApproval()&&w->helly.proposed.empty()&&
                w->helly.mood!=3&&!has(L"FALSELY_OPENED_CORE")&&events["ctx-unmatched"]==0;
        },[this,message]{SendMessageW(w->helly.buttons.at(895),WM_KEYDOWN,VK_HOME,0);SendMessageW(w->helly.buttons.at(895),WM_KEYDOWN,VK_RIGHT,0);message(L"Что лучше Vega Duo или Orion Fold 8");},16000);
        next("Public research declines optional cookies, reads offscreen article and synthesizes without tools", [this,has,verified]{
            auto& h=w->helly;
            return verified(L"https://devices.example.com/compare-vega-duo-orion-fold-8")&&h.taskRounds==1&&h.taskActions==5&&
                has(L"RESEARCH_SYNTHESIS_DONE")&&events["ctx-research-search"]==4&&events["ctx-research-unreadable"]==1&&events["ctx-research-article"]==1&&events["ctx-research-bench"]==1&&events["ctx-research-devices"]==1&&events["ctx-unmatched"]==0;
        },[this]{finish();},34000);
        return;
    }
    if(chromeFixture()){
        next("Isolated native browser command fixture",[this]{return w->helly.h&&w->helly.launcher.visible&&!w->helly.open;},[this]{w->helly.toggle();});
        next("Configure fixture API (none of these commands may call it)",[this]{return w->helly.open&&w->helly.setup&&w->helly.slide>.97f;},[this]{
            auto& h=w->helly;h.command(885);h.command(874);
            SetWindowTextW(h.endpoint,(http+L"/v1/chat/completions").c_str());SetWindowTextW(h.model,L"chrome-native-fixture");
            SetWindowTextW(h.fallback,L"");SetWindowTextW(h.secret,L"fixture-local-key");h.command(876);
        });
        next("Enable Full Mode on disposable profile",[this]{return w->helly.configured&&!w->helly.setup;},[this]{
            auto& h=w->helly;h.command(872);if(!h.config.fullMode)h.command(893);h.command(876);
            if(!h.config.fullMode||!h.config.safeAutonomy||h.setup||h.config.mode!=helly::Mode::api||
               h.config.endpoint!=http+L"/v1/chat/completions"||h.config.model!=L"chrome-native-fixture"||!h.config.fallbackModel.empty()){finish(69);return;}
            go(L"/full-mode-document");
        });
        next("Initial local tab loads",[this]{return at(L"/full-mode-document")&&w->tabs.items.size()==1&&tab()->id==original;});
        auto commandDone=[this](const Str& command){
            const auto& h=w->helly;
            return h.lastUser==command&&!h.busy()&&!h.awaitingApproval()&&h.proposed.empty()&&h.taskRounds==0&&
                !h.transcript.empty()&&!h.transcript.back().user&&!h.transcript.back().text.empty();
        };
        auto step=[this,message,commandDone](std::string name,Str command,Check verify,bool success=true){
            next(name+" send natural language",[this]{return !w->helly.busy()&&!w->helly.awaitingApproval();},[message,command]{message(command.c_str());});
            next(name+" actual state + local response",[this,commandDone,command,verify,success]{
                auto& h=w->helly;
                return commandDone(command)&&(success?h.mood==3:h.mood!=3)&&verify();
            },[this,name]{log<<"chrome native verified: "<<name<<"; actions="<<w->helly.taskActions<<"; model rounds="<<w->helly.taskRounds<<std::endl;},10000);
        };
        step("Open blank tab",L"Открой новую вкладку",[this]{
            auto t=tab();return w->tabs.items.size()==2&&t&&t->id!=original&&t->url.empty()&&t->pending.empty();
        });
        next("Keep second tab identity and load distinct local document",[this]{return w->tabs.items.size()==2&&tab()->id!=original;},[this]{
            side=tab()->id;go(L"/auto-public");
        });
        next("Second document loaded",[this]{return at(L"/auto-public")&&tab()->id==side;});
        step("Query real tab count",L"Сколько вкладок открыто?",[this,has]{
            return w->tabs.items.size()==2&&has(L"Открыто вкладок: 2.");
        });
        step("Open native tab overview",L"Покажи вкладки",[this]{return w->layer==Panel::list;});
        next("Capture native tab overview",[this]{return w->layer==Panel::list;},[this]{snapshot(L"helly-native-tabs");w->hide(false);});
        step("Switch by first ordinal",L"Переключись на первую вкладку",[this]{return at(L"/full-mode-document")&&tab()->id==original&&w->tabs.items.size()==2;});
        step("Exact live tab title selects the existing document",L"Переключись на вкладку «Public research example»",[this]{return at(L"/auto-public")&&tab()->id==side&&w->tabs.items.size()==2;});
        step("Switch by numeric ordinal",L"Перейди на вкладку 2",[this]{return at(L"/auto-public")&&tab()->id==side&&w->tabs.items.size()==2;});
        step("Invalid ordinal cannot select or mutate tabs",L"Перейди на вкладку 99",[this]{
            return at(L"/auto-public")&&tab()->id==side&&w->tabs.items.size()==2;
        },false);
        step("Close exact selected second tab",L"Закрой текущую вкладку",[this]{
            return w->tabs.items.size()==1&&tab()->id==original&&!w->tabs.find(side)&&w->tabs.closed.size()==1&&w->tabs.closed.back()==http+L"/auto-public";
        });
        step("Restore most recently closed document",L"Восстанови закрытую вкладку",[this]{
            return at(L"/auto-public")&&w->tabs.items.size()==2&&tab()->id!=side&&tab()->id!=original&&w->tabs.closed.empty();
        });
        step("Switch back to original document",L"Перейди на вкладку 1",[this]{return at(L"/full-mode-document")&&tab()->id==original&&w->tabs.items.size()==2;});
        step("Duplicate actual selected document",L"Дублируй текущую вкладку",[this]{
            return at(L"/full-mode-document")&&w->tabs.items.size()==3&&tab()->id!=original&&
                w->tabs.find(original)&&w->tabs.items[1].url==http+L"/auto-public";
        });
        next("Record duplicate unique tab identity",[this]{return w->tabs.items.size()==3;},[this]{side=tab()->id;});
        step("Ambiguous exact tab title must not select another tab",L"Switch to tab named Long public research document",[this,has]{
            return w->tabs.items.size()==3&&tab()->id==side&&has(L"Подходит несколько вкладок.");},false);
        step("Close exact duplicate tab",L"Закрой текущую вкладку",[this]{return w->tabs.items.size()==2&&!w->tabs.find(side)&&w->tabs.find(original);});
        step("Select initial tab after duplicate closure",L"Перейди на вкладку 1",[this]{return at(L"/full-mode-document")&&tab()->id==original;});
        auto zoom=[this](double expected){
            double actual{};auto t=tab();auto v=w->current();return t&&v&&v->page.controller&&
                SUCCEEDED(v->page.controller->get_ZoomFactor(&actual))&&std::abs(t->zoom-expected)<.001&&std::abs(actual-expected)<.001;
        };
        step("Native WebView zoom",L"Установи масштаб 125%",[this,zoom]{return zoom(1.25);});
        step("Query actual native zoom value",L"Какой сейчас масштаб?",[zoom,has]{
            return zoom(1.25)&&has(L"Текущий масштаб: 125%.");
        });
        step("Repeat zoom is idempotent",L"Установи масштаб 125%",[this,zoom]{return zoom(1.25);});
        step("Reset actual zoom",L"Сбрось масштаб",[zoom]{return zoom(1.0);});
        auto bookCount=[this]{
            return std::count_if(host->data.bookmarks.begin(),host->data.bookmarks.end(),[&](const Entry& e){return e.url==http+L"/full-mode-document";});
        };
        step("Add current page to bookmarks",L"Добавь страницу в закладки",[this,bookCount]{return bookCount()==1&&host->data.bookmarked(http+L"/full-mode-document");});
        step("Repeated bookmark add remains singular",L"Добавь страницу в закладки",[this,bookCount]{return bookCount()==1&&host->data.bookmarked(http+L"/full-mode-document");});
        step("Open native bookmarks panel",L"Открой закладки",[this]{return w->layer==Panel::bookmarks;});
        next("Dismiss bookmarks panel before further tests",[this]{return w->layer==Panel::bookmarks;},[this]{w->hide(false);});
        step("Select other tab to exercise actual saved destination",L"Перейди на вкладку 2",[this]{
            return at(L"/auto-public")&&tab()->id!=original&&w->tabs.items.size()==2;
        });
        step("Open bookmark by its exact established title",L"Открой закладку Long public research document",[this,bookCount]{
            return at(L"/full-mode-document")&&tab()->id!=original&&w->tabs.items.size()==2&&bookCount()==1;
        });
        step("Remove named current page bookmark",L"Убери страницу из закладок",[this,bookCount]{return bookCount()==0&&!host->data.bookmarked(http+L"/full-mode-document");});
        step("Repeat bookmark removal does nothing",L"Убери страницу из закладок",[this,bookCount]{return bookCount()==0;});
        step("Open native settings panel",L"Открой настройки",[this]{return w->layer==Panel::settings;});
        next("Capture native settings panel",[this]{return w->layer==Panel::settings;},[this]{snapshot(L"helly-native-settings");w->hide(false);});
        step("Dark theme reaches actual palette",L"Включи тёмную тему",[this]{return host->data.settings.theme==Theme::dark&&(w->colors.dark||w->colors.contrast);});
        step("Query theme locally without toggling",L"Какая сейчас тема?",[this,has]{return host->data.settings.theme==Theme::dark&&has(L"Тема браузера: тёмная.");});
        next("Capture verified dark appearance",[this]{return host->data.settings.theme==Theme::dark;},[this]{snapshot(L"helly-native-dark");});
        step("Compound theme and actual zoom execute in order",L"Включи светлую тему и установи масштаб 125%",[this,zoom]{
            return host->data.settings.theme==Theme::light&&(!w->colors.dark||w->colors.contrast)&&zoom(1.25);
        });
        step("Restore normal zoom after compound action",L"Сбрось масштаб",[zoom]{return zoom(1.0);});
        step("Set native material",L"Установи материал непрозрачный",[this]{return host->data.settings.material==Material::opaque;});
        step("Restore requested glass material",L"Установи материал стекло",[this]{return host->data.settings.material==Material::glass;});
        step("Choose tinted material for deterministic transparency",L"Установи материал тонированный",[this]{return host->data.settings.material==Material::tint;});
        step("Set search engine",L"Измени поисковик на Google",[this]{return host->data.settings.search==Search::google;});
        step("Set compact toolbar size",L"Выбери компактный размер панели",[this]{return host->data.settings.toolbar==44;});
        step("Reduce motion preference",L"Включи уменьшение движения",[this]{return host->data.settings.noMotion;});
        step("Restore normal motion preference",L"Отключи уменьшение движения",[this]{return !host->data.settings.noMotion;});
        step("Disable tab session restore preference",L"Отключи восстановление вкладок",[this]{return !host->data.settings.restore;});
        step("Enable tab session restore preference",L"Включи восстановление вкладок",[this]{return host->data.settings.restore;});
        next("Send transparency command with platform constraint accounted for",[this]{return !w->helly.busy();},[this,message]{
            // Respect Windows high contrast / transparency off: never modify the OS setting.
            // Existing preference starts at 72 in the fresh profile.
            marker=(w->colors.contrast||w->colors.mode==Material::opaque)?L"blocked":L"enabled";
            message(L"Установи прозрачность 50%");
        });
        next("Transparency applied to actual native palette, or explicitly unavailable",[this,commandDone]{
            if(!commandDone(L"Установи прозрачность 50%"))return false;
            return marker==L"enabled"?host->data.settings.transparency==50&&w->colors.transparency==50&&w->helly.mood==3:
                host->data.settings.transparency==72&&w->helly.mood!=3;
        },[this]{
            // Carry both exact native tab identities and the verified starting
            // appearance into the mixed task tests. No fresh external session.
            side=tab()->id;events["chrome-mixed-alpha-before"]=host->data.settings.transparency;
            if(side==original||w->tabs.items.size()!=2||!w->tabs.find(original)){finish(69);return;}
        },10000);
        step("Six clauses are rejected before any native dispatch",
            L"Открой новую вкладку и открой новую вкладку и открой новую вкладку и открой новую вкладку и открой новую вкладку и открой новую вкладку",
            [this,has]{return w->tabs.items.size()==2&&tab()->id==side&&w->tabs.find(original)&&has(L"За один запрос можно выполнить не больше пяти задач.");},false);
        step("Five distinct independent commands run to completion",
            L"Включи тёмную тему и установи масштаб 125% и выбери стандартный размер панели и измени поисковик на Яндекс и включи уменьшение движения",
            [this,zoom,has]{return host->data.settings.theme==Theme::dark&&zoom(1.25)&&host->data.settings.toolbar==48&&
                host->data.settings.search==Search::yandex&&host->data.settings.noMotion&&w->tabs.items.size()==2&&has(L"Выполнено задач: 5 из 5.");});
        const Str failMixed=L"Открой https://leafplayer.net/chrome-failure и поставь прозрачность на 100% и закрой все остальные вкладки";
        next("Start mixed plan with a genuine unexpected redirect",[this]{return !w->helly.busy();},[message,failMixed]{message(failMixed.c_str());});
        next("Redirect failure stops later opacity and tab-closing clauses",[this,commandDone,has,failMixed]{
            return commandDone(failMixed)&&w->helly.mood!=3&&events["ctx-chrome-mixed-failure"]==1&&
                host->data.settings.transparency==events["chrome-mixed-alpha-before"]&&w->tabs.items.size()==2&&w->tabs.find(side)&&w->tabs.find(original)&&
                has(L"Выполнено задач: 0 из 3.");
        },{},25000);
        const Str openMixed=L"Открой https://leafplayer.net/chrome-target и поставь прозрачность на 100% и закрой все остальные вкладки";
        next("Start mixed plan from two tabs after the failed navigation",[this]{return !w->helly.busy()&&w->tabs.items.size()==2;},[message,openMixed]{message(openMixed.c_str());});
        next("Mixed navigation verified before appearance and tab changes",[this,commandDone,has,openMixed]{
            if(!commandDone(openMixed)||!loaded(*w,L"https://leafplayer.net/chrome-target")||events["chrome-mixed-completed"]!=1||
               events["chrome-mixed-tabs-at-load"]!=2||events["chrome-mixed-alpha-at-load"]!=events["chrome-mixed-alpha-before"]||
               events["ctx-chrome-mixed-target"]!=1||tab()->id!=side)return false;
            if(marker==L"enabled"){
                return w->helly.mood==3&&host->data.settings.transparency==100&&w->colors.transparency==100&&
                    w->tabs.items.size()==1&&!w->tabs.find(original)&&has(L"Выполнено задач: 3 из 3.");
            }
            // Respect platform restrictions. If translucency is unavailable,
            // the first verified task succeeds, opacity fails and close does
            // not run, rather than silently proceeding through a partial task.
            return w->helly.mood!=3&&host->data.settings.transparency==events["chrome-mixed-alpha-before"]&&
                w->tabs.items.size()==2&&w->tabs.find(original)&&has(L"Выполнено задач: 1 из 3.");
        },[this]{snapshot(L"helly-native-mixed");},25000);
        const Str typoZero=L"Поставь ппрозрачность на 0";
        next("Send screenshot's typo and optional percent",[this]{return !w->helly.busy();},[message,typoZero]{message(typoZero.c_str());});
        next("Typo resolves to real native transparency zero, no model",[this,commandDone,typoZero]{
            return commandDone(typoZero)&&(marker==L"enabled"?w->helly.mood==3&&host->data.settings.transparency==0&&w->colors.transparency==0:
                w->helly.mood!=3&&host->data.settings.transparency==events["chrome-mixed-alpha-before"]);
        },{},10000);
        const Str follow80=L"Поставь на 80";
        next("Send short setting follow-up without parameter name",[this]{return !w->helly.busy();},[message,follow80]{message(follow80.c_str());});
        next("Short follow-up retains verified numeric parameter, no model",[this,commandDone,follow80]{
            return commandDone(follow80)&&(marker==L"enabled"?w->helly.mood==3&&host->data.settings.transparency==80&&w->colors.transparency==80:
                w->helly.mood!=3&&host->data.settings.transparency==events["chrome-mixed-alpha-before"]);
        },{},10000);
        step("Unrelated local command clears previous numeric setting",L"Сколько вкладок открыто?",[this]{return !w->tabs.items.empty();});
        const Str unknownNumber=L"Поставь на 42";
        next("Send ambiguous number after unrelated command",[this]{return !w->helly.busy();},[message,unknownNumber]{message(unknownNumber.c_str());});
        next("Ambiguous follow-up asks which parameter and does not mutate",[this,commandDone,has,unknownNumber]{
            return commandDone(unknownNumber)&&w->helly.mood!=3&&has(L"Какой параметр установить")&&
                host->data.settings.transparency==(marker==L"enabled"?80:events["chrome-mixed-alpha-before"]);
        },{},10000);
        step("Set verified zoom reference",L"Установи масштаб 125%",[this,zoom]{return zoom(1.25);});
        step("Short follow-up selects zoom, not old transparency",L"Поставь на 150",[this,zoom]{return zoom(1.5)&&host->data.settings.transparency==(marker==L"enabled"?80:events["chrome-mixed-alpha-before"]);});
        step("Batch binds pronoun to preceding verified zoom",L"Set zoom to 115% and set it to 85% and show current zoom",
             [this,zoom,has]{return zoom(.85)&&has(L"Текущий масштаб: 85%.")&&has(L"Выполнено задач: 3 из 3.");});
        step("Invalid pronoun value rejects entire plan before mutation",L"Set zoom to 145% and set it to 700%",
             [this,zoom]{return zoom(.85)&&!w->helly.batchActive;},false);
        const Str cancelPlan=L"Set zoom to 135%; set zoom to 165%; close all other tabs";
        next("Cancel between two native clauses, in the same UI tick",[this]{return !w->helly.busy();},[this,message,cancelPlan,zoom]{
            events["cancel-tabs"]=int(w->tabs.items.size());message(cancelPlan.c_str());
            if(!w->helly.batchActive||!zoom(1.35)){finish(69);return;}w->helly.cancel();
        });
        next("Credited verified first step and never ran either pending clause",[this,commandDone,cancelPlan,zoom,has]{
            return commandDone(cancelPlan)&&zoom(1.35)&&int(w->tabs.items.size())==events["cancel-tabs"]&&
                has(L"Выполнено задач: 1 из 3. Не запускалось: 2.");
        });
        const Str disturbed=L"Show current zoom; close all other tabs";
        next("Unrelated background tab appears during a local batch",[this]{return !w->helly.busy();},[this,message,disturbed]{
            events["before-background-add"]=int(w->tabs.items.size());message(disturbed.c_str());
            if(!w->helly.batchActive){finish(69);return;}w->add({},false);
        });
        next("Changed tab set prevented close-others; no extra tab was closed",[this,commandDone,disturbed,has]{
            return commandDone(disturbed)&&int(w->tabs.items.size())==events["before-background-add"]+1&&
                has(L"Выполнено задач: 1 из 2. Не запускалось: 1.");
        });
        step("Bind a numeric follow-up to a verified page",L"Set zoom to 115%",[zoom]{return zoom(1.15);});
        next("Owner navigates within the same tab",[this]{return !w->helly.busy();},[this]{go(L"/auto-public");});
        next("Wait for new document before ambiguous request",[this]{return at(L"/auto-public");});
        step("Numeric follow-up cannot change a different document",L"Set it to 185%",[this,has,zoom]{
            return at(L"/auto-public")&&!zoom(1.85)&&has(L"Какой параметр установить");
        },false);
        next("Finish numeric context checks",[this]{return !w->helly.busy();},[this]{finish();});
        return;
    }
    wchar_t fast[4]{};
    if(GetEnvironmentVariableW(L"FERARI_HELLY_SEARCH_TEST_ONLY",fast,4)==1&&fast[0]==L'1'){
        next("Isolated canonical search test",( [this]{return w->helly.h&&w->helly.launcher.visible&&!w->helly.open;} ),[this]{w->helly.toggle();});
        next("Configure canonical search mock API",[this]{return w->helly.open&&w->helly.setup&&w->helly.slide>.97f;},[this]{
            auto& h=w->helly;h.command(885);h.command(874);
            SetWindowTextW(h.endpoint,(http+L"/v1/chat/completions").c_str());SetWindowTextW(h.model,L"fixture");
            SetWindowTextW(h.fallback,L"");SetWindowTextW(h.secret,L"fixture-local-key");h.command(876);
        });
        next("Enable actual Full Mode for canonical search",[this]{return w->helly.configured&&!w->helly.setup;},[this,message]{
            auto& h=w->helly;h.command(872);if(!h.config.fullMode)h.command(893);h.command(876);
            if(!h.config.fullMode||!h.config.safeAutonomy||h.setup){finish(69);return;}
            message((L"FIXTURE_CANONICAL_SEARCH Open "+http+L"/canonical-search?text=music and read the music result").c_str());
        });
        next("Canonical search metadata redirect and observed result completed",[this,has]{
            return !w->helly.busy()&&!w->helly.awaitingApproval()&&at(L"/canonical-music")&&has(L"CANONICAL_SEARCH_DONE");
        },[this]{finish();},20000);
        return;
    }
    if(GetEnvironmentVariableW(L"FERARI_HELLY_ACTIONS_TEST_ONLY",fast,4)==1&&fast[0]==L'1'){
        next("Isolated initial action test",[this]{return w->helly.h&&w->helly.launcher.visible&&!w->helly.open;},[this]{w->helly.toggle();});
        next("Configure synthetic local API without calling it",[this]{return w->helly.open&&w->helly.setup&&w->helly.slide>.97f;},[this]{
            auto& h=w->helly;
            h.command(885);h.command(874);
            SetWindowTextW(h.endpoint,(http+L"/v1/chat/completions").c_str());
            SetWindowTextW(h.model,L"fixture");SetWindowTextW(h.fallback,L"");SetWindowTextW(h.secret,L"fixture-local-key");
            h.command(876);
        });
        next("Enable actual Full Mode settings",[this]{return w->helly.configured&&!w->helly.setup;},[this]{
            auto& h=w->helly;h.command(872);if(!h.config.fullMode)h.command(893);h.command(876);
            if(!h.config.fullMode||!h.config.safeAutonomy||h.setup){finish(69);return;}
            go(L"/watch?v=ABCDEFGHIJK");
        });
        queueReactions([]{});
        return;
    }
    auto facePx=[](const ui::Floating& f,int id){
        for(const auto& b:f.buttons)if(b.id==id)
            return ui::box(f.bounds.left+b.rect.left*f.scale,f.bounds.top+b.rect.top*f.scale,
                ui::width(b.rect)*f.scale,ui::height(b.rect)*f.scale);
        return ui::FRect{};
    };
    auto sameLauncher=[this,facePx]{
        auto a=facePx(w->helly.launcher,870),b=facePx(w->dock,ui::Back);
        const auto tolerance=1.2f;
        log<<"launcher diameter="<<ui::height(a)<<" dock diameter="<<ui::height(b)<<" bottom difference="<<std::abs(a.bottom-b.bottom)<<"\n";
        return ui::height(a)>0&&std::abs(ui::height(a)-ui::height(b))<=tolerance&&
            std::abs(ui::width(a)-ui::width(b))<=tolerance&&std::abs(a.bottom-b.bottom)<=tolerance;
    };
    next("shared Helly launcher geometry at three DPI and toolbar sizes", [this]{
        return w->helly.launcher.visible&&w->dock.visible;
    },[this,sameLauncher]{
        for(auto scale:{1.f,1.25f,1.5f})for(auto toolbar:{40,44,48}){
            host->data.settings.toolbar=toolbar;sizeView(1140,780,scale,scale==1.25f);
            w->helly.drawLauncher();w->drawBar();
            if(!sameLauncher()){finish(69);return;}
        }
        host->data.settings.toolbar=48;sizeView(1140,780,1,false);
    });
    next("Helly native launcher elastic press, resistant drag and release",[this]{
        return w->helly.launcher.visible&&w->dock.visible;
    },[this]{
        auto& h=w->helly;auto& launch=h.launcher;
        const auto base=launch.buttons.front().rect;
        const auto originalAnimation=w->animation;w->animation=true;
        launch.pressed=870;launch.pressedAt=GetTickCount64();
        launch.dragStart={launch.bounds.left+LONG(ui::midX(base)*launch.scale),launch.bounds.top+LONG(ui::midY(base)*launch.scale)};
        launch.pointer={launch.dragStart.x+LONG(30*launch.scale),launch.dragStart.y- LONG(14*launch.scale)};
        auto state=[&]{
            ui::DockState s;s.pulled=h.launcherMotion.piece;s.lift=h.launcherMotion.touch.x;
            s.pullX=h.launcherMotion.x.x;s.pullY=h.launcherMotion.y.x;
            return ui::stretchControl(base,s);
        };
        for(int i=0;i<18;++i)h.launcherMotion.step(870,launch.pressedAt,30,-14,false,false,1.f/60.f,false);
        h.drawLauncher();auto stretched=state();
        log<<"launcher held: "<<ui::height(stretched)<<" base "<<ui::height(base)<<" center delta "<<ui::midX(stretched)-ui::midX(base)<<"\n";
        if(ui::height(stretched)<ui::height(base)*1.06f||ui::midX(stretched)<=ui::midX(base)+.5f){finish(69);return;}
        snapshot(L"helly-launcher-dragged");
        launch.pressed=0;
        for(int i=0;i<120;i++)h.launcherMotion.step(0,launch.pressedAt,0,0,false,false,1.f/60.f,false);
        h.drawLauncher();auto rest=state();
        if(std::abs(ui::height(rest)-ui::height(base))>.01f||std::abs(ui::midX(rest)-ui::midX(base))>.01f){finish(69);return;}
        h.launcherMotion.step(870,launch.pressedAt+1,30,-14,false,false,1.f/60.f,true);
        auto reduced=state();if(std::abs(ui::height(reduced)-ui::height(base))>.01f||std::abs(ui::midX(reduced)-ui::midX(base))>.01f){finish(69);return;}
        h.launcherMotion={};w->animation=originalAnimation;h.drawLauncher();
    });
    next("actual Helly launcher visible, no setup until click",[this]{
        return w->helly.h && w->helly.launcher.visible && !w->helly.open && !w->helly.configured;
    },[this]{snapshot(L"helly-closed");w->helly.toggle();});
    next("first use opens masked API key setup",[this]{
        return w->helly.open && w->helly.setup && w->helly.slide>.97f &&
               (GetWindowLongPtrW(w->helly.secret,GWL_STYLE)&ES_PASSWORD);
    },[this,withinBounds]{
        if(!withinBounds()||IsWindowVisible(w->helly.endpoint)||IsWindowVisible(w->helly.model)||IsWindowVisible(w->helly.fallback)){finish(69);return;}
        snapshot(L"helly-setup-light");
        w->helly.command(875);if(SendMessageW(w->helly.secret,EM_GETPASSWORDCHAR,0,0)!=0){finish(69);return;}
        w->helly.command(875);if(SendMessageW(w->helly.secret,EM_GETPASSWORDCHAR,0,0)==0){finish(69);return;}
        sizeView(640,480,1,true);
        if(!withinBounds()){finish(69);return;}
        snapshot(L"helly-setup-dark-compact");
        w->helly.command(885);if(!IsWindowVisible(w->helly.model)){finish(69);return;}
        w->helly.command(874);
        if(!withinBounds()||!IsWindowVisible(w->helly.endpoint)||!IsWindowVisible(w->helly.model)){finish(69);return;}
        snapshot(L"helly-setup-custom-dark-compact");
        for(float factor:{1.25f,1.5f,2.f}){
            sizeView(640,480,factor,false);
            if(!withinBounds()){finish(69);return;}
        }
        sizeView(1140,780,1,false);
        if(!withinBounds()){finish(69);return;}
        snapshot(L"helly-setup-custom-light");
        sizeView(1200,480,1.25f,false);
        if(!withinBounds()){finish(69);return;}
        snapshot(L"helly-setup-custom-short");
        sizeView(1140,780,1,false);
        SetWindowTextW(w->helly.endpoint,(http+L"/v1/chat/completions").c_str());
        SetWindowTextW(w->helly.model,L"fixture");
        SetWindowTextW(w->helly.fallback,L"");
        SetWindowTextW(w->helly.secret,L"fixture-local-key");
        w->helly.command(876);
    });
    next("local key configuration and actual shared GLASS header/footer visible",[this]{
        return w->helly.configured && !w->helly.setup && IsWindowVisible(w->helly.composer) &&
               w->helly.config.endpoint==http+L"/v1/chat/completions" && !IsWindowEnabled(w->helly.buttons.at(878)) &&
               w->helly.glassHeader.visible && w->helly.glassFooter.visible &&
               w->helly.glassHeader.glass && w->helly.glassFooter.glass &&
               IsWindowVisible(w->helly.glassHeader.backing.hwnd()) && IsWindowVisible(w->helly.glassFooter.backing.hwnd()) &&
               SendMessageW(w->helly.glassHeader.h,WM_NCHITTEST,0,0)==HTTRANSPARENT &&
               SendMessageW(w->helly.glassFooter.h,WM_NCHITTEST,0,0)==HTTRANSPARENT;
        },[this,withinBounds,sameFooter,setAutomation]{
        if(!w->helly.config.autoContext||!w->helly.config.safeAutonomy){finish(69);return;}
        if(!withinBounds()||!sameFooter()){finish(69);return;}
        for(auto scale:{1.f,1.25f,1.5f})for(auto toolbar:{40,44,48}){
            host->data.settings.toolbar=toolbar;sizeView(1140,780,scale,scale==1.25f);
            if(!sameFooter()||!withinBounds()){finish(69);return;}
        }
        host->data.settings.toolbar=48;sizeView(1140,780,1,false);
        snapshot(L"helly-empty-light");
        w->helly.append(false,L"## План действий\n**Первый шаг:** открыть страницу.\n- Проверить *результат*.\n- Сохранить изменения.\n\x60" L"code" L"\x60");
        if(w->helly.transcript.back().rich.text.find(L"**")!=Str::npos||
           w->helly.transcript.back().rich.text.find(L"• Проверить")==Str::npos||
           w->helly.transcript.back().rich.spans.empty()){finish(69);return;}
        snapshot(L"helly-markdown-light");
        sizeView(640,480,1,true);snapshot(L"helly-markdown-dark-narrow");
        w->helly.command(881);
        w->helly.append(false,L"| Parameter | Device A | Device B |\n| --- | --- | --- |\n| Display | 6.4 in | 7.2 in |\n| Battery life in independent tests | Not verified | 10 hours |\n| Weight | 200 g | |");
        const auto& table=w->helly.transcript.back().rich;
        if(table.text.find(L"|")!=Str::npos||table.text.find(L"10 hours")==Str::npos||
           table.text.find(L"Not verified")==Str::npos||table.spans.empty()){finish(69);return;}
        snapshot(L"helly-table-dark-narrow");
        sizeView(1140,780,1,false);snapshot(L"helly-table-light");
        w->helly.command(881);
        log<<"Formatted assistant markdown in native light/dark transcript PASS"<<std::endl;
        {
            const float savedSlide=w->helly.slide;
            const auto oldStart=w->startX,oldContent=w->startContentX,oldY=w->startY;
            const auto oldDock=w->dockScreen;
            std::vector<ui::FRect> positions;
            for(auto& tile:w->tiles)positions.push_back(tile.place);
            bool stable=w->onStart&&!positions.empty();
            for(float reveal:{0.f,.25f,.5f,.75f,1.f}){
                w->helly.slide=reveal;w->layout(false);
                stable=stable&&EqualRect(&oldDock,&w->dockScreen)&&w->startX==oldStart&&
                    w->startContentX==oldContent&&w->startY==oldY&&w->tiles.size()==positions.size();
                for(size_t i=0;i<positions.size()&&i<w->tiles.size();++i){
                    auto r=w->tiles[i].place,q=positions[i];stable=stable&&r.left==q.left&&r.top==q.top&&r.right==q.right&&r.bottom==q.bottom;
                }
            }
            w->helly.slide=savedSlide;w->layout(false);
            if(!stable){log<<"Home layout moved while opening Helly"<<std::endl;finish(69);return;}
            log<<"Start-page tiles and dock stay fixed throughout panel reveal PASS"<<std::endl;
        }
        {
            auto& panel=w->helly;
            auto picker=panel.buttons.at(895);
            if(!IsWindowVisible(picker)||!IsWindowVisible(panel.buttons.at(894))){finish(69);return;}
            // Changing a mode must never hide or re-show unrelated controls:
            // the recorded white flashes originate in that HWND lifecycle.
            int visibilityChanges=0;std::vector<HWND> watched;
            for(int id:{871,872,881,877,894,878}){
                auto control=panel.buttons.at(id);
                if(SetWindowSubclass(control,stableControlWatch,77,reinterpret_cast<DWORD_PTR>(&visibilityChanges)))watched.push_back(control);
            }
            RECT modePanel{};GetClientRect(picker,&modePanel);
            SendMessageW(picker,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(modePanel.right/2,20));
            SendMessageW(picker,WM_LBUTTONUP,0,MAKELPARAM(modePanel.right/2,20));
            bool stayedInChat=!panel.setup;
            for(auto key:{VK_HOME,VK_RIGHT,VK_END,VK_LEFT,VK_HOME})SendMessageW(picker,WM_KEYDOWN,key,0);
            for(auto control:watched)RemoveWindowSubclass(control,stableControlWatch,77);
            if(watched.size()!=6||visibilityChanges||!stayedInChat||panel.setup){
                log<<"Mode switch visibility changes="<<visibilityChanges<<" setup="<<panel.setup<<std::endl;finish(69);return;
            }
            log<<"Mode title stays in chat; six stable buttons never hide/show PASS"<<std::endl;
            // A paint-only theme update must refresh the previously stable
            // native close-button bitmap behind the translucent glass.
            auto close=panel.buttons.at(871);int paintCount=0;
            if(!SetWindowSubclass(close,themePaintWatch,78,reinterpret_cast<DWORD_PTR>(&paintCount))){finish(69);return;}
            auto previousTheme=host->data.settings.theme;
            host->data.settings.theme=w->colors.dark?Theme::light:Theme::dark;
            w->refreshTheme();
            RemoveWindowSubclass(close,themePaintWatch,78);
            host->data.settings.theme=previousTheme;w->refreshTheme();
            if(paintCount==0){log<<"Theme did not repaint close button"<<std::endl;finish(69);return;}
            log<<"Theme repaints fixed native close-button backing PASS"<<std::endl;


            SendMessageW(picker,WM_KEYDOWN,VK_HOME,0);
            if(panel.config.level!=helly::Level::fast){finish(69);return;}
            // A native mode switch travels through intermediate positions,
            // snaps exactly to its target, and honors reduced motion.
            const bool originalMotion=w->animation;w->animation=true;
            panel.levelPosition.reset(0);panel.levelMotionReady=true;
            const float beforeParticles=panel.levelParticleTime;
            auto t=GetTickCount64();panel.motionAt=t;
            SendMessageW(picker,WM_KEYDOWN,VK_END,0);
            panel.tick(t+=16);
            if(panel.config.level!=helly::Level::multitask||
                !(panel.levelPosition.x>0.f&&panel.levelPosition.x<2.f)){finish(69);return;}
            for(int frame=0;frame<60;++frame)panel.tick(t+=16);
            if(std::abs(panel.levelPosition.x-2.f)>.005f||panel.levelParticleTime<=beforeParticles){finish(69);return;}
            w->animation=false;
            SendMessageW(picker,WM_KEYDOWN,VK_HOME,0);
            panel.tick(t+=16);
            if(panel.config.level!=helly::Level::fast||panel.levelPosition.x!=0.f||
               panel.levelPosition.v!=0.f||panel.levelParticleTime!=0.f){finish(69);return;}
            panel.motionAt=GetTickCount64();w->animation=originalMotion;
            log<<"Mode lens travel, settling, particle clock and reduced motion PASS"<<std::endl;
            const auto inkVisible=[&]{
                auto& layer=panel.inputGlass.glyphs;
                if(!panel.inputGlass.inkPresented||!layer.pixels||!layer.w||!layer.h)return false;
                const size_t n=size_t(layer.w)*layer.h;
                const auto clear=std::count_if(layer.pixels,layer.pixels+n,[](unsigned pixel){return (pixel>>24)==1;});
                const auto text=std::count_if(layer.pixels,layer.pixels+n,[](unsigned pixel){return (pixel>>24)>100;});
                return size_t(clear)>n/2&&text>12;
            };
            SetWindowTextW(panel.composer,L"черновик");panel.command(894);
            if(GetFocus()!=panel.composer||!inkVisible()){log<<"Missing dictation focus, text or transparent editor background"<<std::endl;finish(69);return;}
            SendMessageW(panel.composer,EM_SETSEL,0,3);
            SendMessageW(panel.composer,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(L"Чер"));
            wchar_t edited[32]{};GetWindowTextW(panel.composer,edited,32);
            if(Str(edited)!=L"Черновик"){finish(69);return;}
            SendMessageW(panel.composer,EM_SETSEL,0,3);
            snapshot(L"helly-glass-selection");
            SendMessageW(panel.composer,EM_SETSEL,WPARAM(-1),-1);
            log<<"Transparent input, selection and replacement PASS"<<std::endl;
            if(panel.busy()||GetWindowTextLengthW(panel.composer)!=8||!panel.transcript.empty()){finish(69);return;}
            SetWindowTextW(panel.composer,L"");
            RECT track{};GetClientRect(picker,&track);
            SendMessageW(picker,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(20,track.bottom-22));
            SendMessageW(picker,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(track.right/2,track.bottom-22));
            SendMessageW(picker,WM_LBUTTONUP,0,MAKELPARAM(track.right/2,track.bottom-22));
            if(panel.config.level!=helly::Level::think){finish(69);return;}
            SendMessageW(picker,WM_KEYDOWN,VK_LEFT,0);
            SendMessageW(picker,WM_KEYDOWN,VK_RIGHT,0);
            sizeView(1280,820,1,true);
            snapshot(L"dot-think-dark");
            host->data.settings.material=Material::opaque;w->refreshTheme();
            if(panel.paneAlpha!=255||IsWindowVisible(panel.frame.backing.hwnd())){finish(69);return;}
            host->data.settings.material=Material::glass;w->refreshTheme();
            if(panel.config.level!=helly::Level::think||!withinBounds()){finish(69);return;}
            SetWindowTextW(panel.composer,L"Сколько вкладок открыто?");panel.command(878);
            if(panel.busy()||!panel.proposed.empty()||panel.transcript.empty()||
               panel.transcript.back().text.find(L"Открыто вкладок:")==Str::npos){finish(69);return;}
            snapshot(L"dot-think-native-execution");
            panel.command(881);panel.command(872);panel.command(899);
            if(!panel.setup||panel.draftProfile!=1||GetWindowTextLengthW(panel.secret)||!withinBounds()){finish(69);return;}
            // Exercise the default preset offline. No message is dispatched
            // until the isolated loopback provider is selected again.
            SetWindowTextW(panel.secret,L"synthetic-secondary");panel.command(876);
            if(panel.setup||panel.config.key!=L"synthetic-secondary"||panel.config.safeAutonomy||panel.config.autoContext){finish(69);return;}
            if(!panel.config.isOpenRouter()){finish(69);return;}
            SendMessageW(picker,WM_KEYDOWN,VK_HOME,0);
            sizeView(1140,780,1,false);snapshot(L"helly-ready-light");
            SendMessageW(picker,WM_KEYDOWN,VK_RIGHT,0);
            sizeView(1280,820,1,true);snapshot(L"helly-ready-dark");
            panel.command(872);panel.command(898);
            snapshot(L"dot-keys-dark");panel.command(876);
            if(panel.config.key!=L"fixture-local-key"||panel.config.activeProfile!=0||panel.setup||!withinBounds()){finish(69);return;}
            panel.command(872);panel.command(899);panel.command(896);
            if(panel.confirmErase!=1||panel.config.profile(1).key.empty()){finish(69);return;}
            panel.command(896);
            if(!panel.config.profile(1).key.empty()||panel.config.key!=L"fixture-local-key"){finish(69);return;}
            panel.command(897);
            if(panel.setup){finish(69);return;}
            SendMessageW(picker,WM_KEYDOWN,VK_END,0);
            helly::Config fromDisk;
            if(!fromDisk.load(host->profiles.base)||fromDisk.level!=helly::Level::multitask||
               fromDisk.key!=L"fixture-local-key"||!fromDisk.profile(1).key.empty()){finish(69);return;}
            sizeView(640,480,1,false);
            if(!withinBounds()){finish(69);return;}
            snapshot(L"dot-compact-light");
            sizeView(1140,780,1,false);
            if(!setAutomation(true,true))return;
            log<<"Helly modes, deliberate local execution, dictation draft, encrypted profile CRUD PASS"<<std::endl;
        }
        // Isolated mail setup: synthetic password only, never contact Gmail.
        auto& h=w->helly;
        h.mailEnabled=true; h.config.sender=L"fixture@gmail.com";
        h.config.autoContext=true;h.config.safeAutonomy=true;
        h.command(872);h.command(889);
        if(!h.setupMail||!IsWindowVisible(h.secret)||SendMessageW(h.secret,EM_GETPASSWORDCHAR,0,0)==0||!withinBounds()){finish(69);return;}
        snapshot(L"helly-mail-setup-light");
        SetWindowTextW(h.secret,L"wrong");h.command(876);
        if(!h.setup||h.setupError.empty()){finish(69);return;}
        SetWindowTextW(h.secret,L"abcd efgh ijkl mnop");h.command(876);
        if(h.setup||h.config.mode!=helly::Mode::mail||h.config.secret!=L"abcdefghijklmnop"||h.config.key!=L"fixture-local-key"||h.config.autoContext||h.config.safeAutonomy){finish(69);return;}
        h.command(886);h.command(887);
        if(h.config.autoContext||h.config.safeAutonomy){finish(69);return;}
        h.command(872);h.command(888);h.command(876);
        if(h.setup||h.config.mode!=helly::Mode::api||h.config.key!=L"fixture-local-key"||h.config.secret!=L"abcdefghijklmnop"){finish(69);return;}
        // Fresh OAuth preview: no personal data or credentials, no live login.
        h.mailEnabled=false;h.googleEnabled=true;h.refresh();
        h.command(872);
        sizeView(1200,480,1.25f,false);
        if(!withinBounds()){finish(69);return;}
        snapshot(L"helly-settings-short");
        sizeView(1140,780,1,false);
        if(!IsWindowVisible(h.buttons.at(890))||IsWindowVisible(h.buttons.at(889))){finish(69);return;}
        h.command(890);
        if(!h.setupOAuth||!IsWindowVisible(h.googleOwner)||IsWindowVisible(h.secret)||IsWindowVisible(h.buttons.at(875))||
           !IsWindowEnabled(h.buttons.at(891))||IsWindowEnabled(h.buttons.at(892))||IsWindowEnabled(h.buttons.at(876))||!withinBounds()){finish(69);return;}
        SetWindowTextW(h.googleOwner,L"wrong-address");
        if(h.oauthDraftValid()||IsWindowEnabled(h.buttons.at(876))){finish(69);return;}
        SetWindowTextW(h.googleOwner,L"fixture@gmail.com");
        if(!h.oauthDraftValid()||IsWindowEnabled(h.buttons.at(892))||IsWindowEnabled(h.buttons.at(876))){finish(69);return;}
        snapshot(L"helly-google-setup-light");
        sizeView(640,480,1,true);
        if(!withinBounds()){finish(69);return;}
        snapshot(L"helly-google-setup-dark-compact");
        sizeView(1140,780,1,false);
        h.command(888);h.command(876);
        if(h.setup||h.config.mode!=helly::Mode::api||h.config.key!=L"fixture-local-key"){finish(69);return;}
        h.googleEnabled=false;h.refresh();
        if(!setAutomation(false,false))return;
        log<<"Google OAuth setup visible without seeded email; invalid owner blocked; no auth without client; API retained: PASS\n";
        log<<"mail setup, normalization, masked secret, mode privacy and preserved API: PASS\n";
        SetWindowTextW(w->helly.composer,L"Первая строка\r\nВторая строка");
        if(w->helly.composerLines<2||!IsWindowEnabled(w->helly.buttons.at(878))||!withinBounds()){finish(69);return;}
        snapshot(L"helly-glass-multiline");
        for(float factor:{1.f,1.25f,1.5f,2.f}){
            sizeView(640,480,factor,false);
            SetWindowTextW(h.composer,L"Первая\r\nВторая\r\nТретья");
            RECT field{};GetWindowRect(h.composer,&field);
            POINT origin{};ClientToScreen(h.h,&origin);
            if(!withinBounds()||h.composerLines!=3||h.inputGlass.visibleLines!=3||
               field.bottom-field.top<h.inputGlass.lineHeight*3||
               std::abs((field.top+field.bottom)*.5f-origin.y-ui::midY(h.composerBounds())*factor)>1.2f){
                log<<"Multiline alignment failed at "<<factor<<"x"<<std::endl;finish(69);return;
            }
            if(factor==1.5f)snapshot(L"helly-three-lines");
        }
        sizeView(1140,780,1,false);
        SetWindowTextW(w->helly.composer,L"Что ты умеешь?");
        if(!w->key(VK_RETURN,false,false,false,w->helly.composer,true)){finish(69);return;}
    });
    next("native chat receives real local API response",[this,has]{
        return !w->helly.busy() && has(L"Могу найти сайт");
    },[this,message]{snapshot(L"helly-chat-light");sizeView(1000,680,1.25f,true);snapshot(L"helly-chat-dark");sizeView(1140,780,1,false);message((L"FIXTURE_FENCED Открой "+http+L"/fixture-fenced").c_str());},30000);
    next("action-only JSON with trailing fence becomes a readable approval card",[this,has]{
        static bool printed=false;
        if(!printed&&!w->helly.busy()&&!w->helly.transcript.empty()&&w->helly.lastUser.find(L"FIXTURE_FENCED")!=Str::npos){
            printed=true;log<<"fenced fixture task="<<utf8(w->helly.lastUser)<<" proposed="<<w->helly.proposed.size()<<" mood="<<w->helly.mood<<" recent="<<utf8(w->helly.transcript.back().text)<<"\n";
        }
        return !w->helly.busy()&&w->helly.proposed.size()==1&&w->helly.proposed.front().type==L"open"&&
               w->helly.proposed.front().text==http+L"/fixture-fenced"&&tab()->url!=http+L"/fixture-fenced"&&
               !has(L"{\"actions\"")&&!has(L"```");
    },[this]{snapshot(L"helly-fenced-plan");w->helly.command(880);});
    next("fenced plan decline retains the current document",[this]{
        return w->helly.proposed.empty()&&tab()->url!=http+L"/fixture-fenced";
    },[message]{message(L"FIXTURE_MALFORMED");});
    next("malformed action JSON fails closed without exposing protocol to chat",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&w->helly.mood==4&&
            tab()->url!=http+L"/fixture-fenced"&&!has(L"{\"actions\"")&&!has(L"```");
    },[this,message]{message((L"Открой страницу с фруктами "+http+L"/fixture").c_str());});
    next("navigation proposal does not execute before approval",[this]{
        return !w->helly.busy() && w->helly.proposed.size()==1 &&
               w->helly.proposed.front().type==L"open" && tab()->url!=http+L"/fixture";
    },[this]{snapshot(L"helly-approval-light");w->helly.command(880);});
    next("decline leaves document unchanged",[this]{
        return w->helly.proposed.empty() && tab()->url!=http+L"/fixture";
    },[this,message]{message((L"Открой страницу с фруктами "+http+L"/fixture").c_str());});
    next("second navigation proposal can be approved",[this]{
        return !w->helly.busy() && w->helly.proposed.size()==1;
    },[this]{w->helly.command(879);});
    next("approved action loads genuine WebView2 fixture",[this]{
        if(!w->helly.busy()&&!at(L"/fixture")&&elapsed()>1000){
            static bool logged=false;if(!logged){logged=true;log<<"approved navigation diagnostic: url="<<utf8(tab()->url)<<" pending="<<utf8(tab()->pending)<<" level="<<int(w->helly.config.level)<<" mood="<<w->helly.mood<<" actions="<<w->helly.taskActions<<" rounds="<<w->helly.taskRounds<<std::endl;for(auto& b:w->helly.transcript)if(!b.user)log<<utf8(b.text)<<std::endl;}
        }
        return at(L"/fixture") && !w->helly.busy();
    },[this]{w->helly.close();},30000);
    next("shared launcher glass over mixed browser content",[this]{
        return !w->helly.open && w->helly.slide<.03f && w->helly.launcher.visible;
    },[this]{fetchPhoto();});
    next("actual WebView2 patterned page captured",[this]{return hasPhoto;},[this]{
        snapshot(L"helly-launcher-glass-colored",true);w->helly.toggle();
    });
    next("reopened assistant reserves actual browser area",[this]{
        return w->helly.open && w->helly.slide>.97f && at(L"/fixture");
    },[this]{fetchPhoto();});
    next("actual patterned page and assistant glass captured",[this]{return hasPhoto;},[this,message]{
        snapshot(L"helly-panel-glass-colored",true);w->helly.command(877);message(L"FIXTURE_CLICK");
    });
    next("explicit page attach binds actual page control",[this]{
        return !w->helly.busy() && w->helly.proposed.size()==1 &&
               w->helly.proposed.front().type==L"click" && !w->helly.context.elements.empty() &&
               w->helly.context.elements.front().label==L"Show result";
    },[this]{w->helly.command(879);});
    next("approved click completes",[this]{
        return !w->helly.busy() && w->helly.proposed.empty();
    },[this]{script(*w,L"document.querySelector('#result').textContent");});
    next("actual DOM changed from approved click",[this]{return scriptDone&&answer==L"\"BUTTON CLICKED\"";},
         [this,message]{w->helly.command(877);message(L"FIXTURE_CLICK");});
    next("page action is awaiting approval",[this]{
        return !w->helly.busy() && w->helly.proposed.size()==1;
    },[this]{go(L"/next");});
    next("navigate away before approving stale action",[this]{return at(L"/next");},
        [this]{w->helly.command(879);});
    next("stale approved action rejected",[this]{
        return !w->helly.busy() && w->helly.proposed.empty() && w->helly.mood==4;
    },[this]{script(*w,L"document.querySelector('#result').textContent");});
    next("stale action did not click another document",[this]{return scriptDone&&answer==L"\"NOT CLICKED\"";},
        [message]{message(L"FIXTURE_SECRET");});
    next("unsafe credential-bearing URL rejected",[this]{
        return !w->helly.busy() && w->helly.proposed.empty() && w->helly.mood==4;
    },[message]{message(L"FIXTURE_REFUSAL");});
    next("safety refusal offers no fallback transfer",[this]{
        return !w->helly.busy() && w->helly.proposed.empty() && w->helly.mood==4 &&
               !w->helly.lastProviderError && !IsWindowVisible(w->helly.buttons.at(883)) &&
               !IsWindowVisible(w->helly.buttons.at(884));
    },[message]{message(L"FIXTURE_OVERLOAD");});
    next("503 failure leaves no action pending and offers explicit fallback",[this]{
        return !w->helly.busy() && w->helly.mood==4 && w->helly.proposed.empty() &&
               w->helly.lastProviderError && IsWindowVisible(w->helly.buttons.at(883)) &&
               IsWindowVisible(w->helly.buttons.at(884));
    },[this,message]{snapshot(L"helly-fallback");w->animation=true;message(L"FIXTURE_WAIT");},30000);
    next("inline thinking status is present during actual HTTP wait",[this]{
        return elapsed()>=300 && w->helly.waitingInline();
    },[this]{
        snapshot(L"helly-thinking-light-a");
        auto& h=w->helly;auto row=h.waitingBounds;float logicalHeight=h.formHeight/w->dpi;
        log<<"thinking visibility="<<h.waitingVisibility<<" bounds="<<row.left<<","<<row.top<<","<<row.right<<","<<row.bottom<<" label="<<utf8(h.waitingLabel())<<"\n";
        if(h.waitingVisibility<.90f||ui::height(row)<28.f||row.left<0||row.top<0||row.bottom>logicalHeight-48.f||h.waitingLabel().empty()){finish(69);return;}
    });
    next("thinking shimmer advances while the same real request remains pending",[this]{return elapsed()>=390&&w->helly.waitingInline();},[this]{
        snapshot(L"helly-thinking-light-b");
        sizeView(1000,680,1.25f,true);w->animation=true;snapshot(L"helly-thinking-dark-125");
        if(!w->helly.waitingInline()||ui::height(w->helly.waitingBounds)<28.f){finish(69);return;}
        const bool previous=w->animation;w->animation=false;
        snapshot(L"helly-thinking-reduced-motion");
        if(w->helly.waitingVisibility!=1.f||w->helly.waitingLabel().empty()){finish(69);return;}
        w->animation=previous;
        sizeView(1140,780,1,false);w->helly.cancel();
    });
    delay(4500,[this]{
        snapshot(L"helly-thinking-after-cancel");
        if(w->helly.busy()||w->helly.waitingInline()||w->helly.waitingVisibility>.01f||ui::height(w->helly.waitingBounds)>.01f||!w->helly.proposed.empty()||w->helly.mood==3){finish(68);return;}
        sizeView(1000,680,1.25f,true);snapshot(L"helly-chat-dark-125");
        w->helly.close();
    });
    next("close restores page width and hides chat",[this]{
        return !w->helly.open && w->helly.slide<.03f;
    },[this]{w->helly.toggle();});
    next("reopen preserves chat",[this,has]{
        return w->helly.open && w->helly.slide>.97f && has(L"Могу найти сайт") && !w->helly.setup;
    },[this,message,setAutomation]{
        sizeView(1024,700,1.5f,false);snapshot(L"helly-chat-light-150");
        if(!setAutomation(true,true))return;
        sizeView(1140,780,1,false);
        message((L"FIXTURE_AUTO_CHAIN Открой "+http+L"/auto-public и прочитай страницу, расскажи о фрукте.").c_str());
    });
    next("safe autonomous chain follows explicit page and observes fresh context without approvals",[this,has]{
        static bool printed=false;
        if(!printed&&!w->helly.busy()&&!w->helly.proposed.empty()){
            printed=true;log<<"chain unexpectedly pending "<<utf8(w->helly.proposed.front().type)<<" "<<utf8(w->helly.proposed.front().text)<<"\n";
        }
        if(!printed&&!w->helly.busy()&&w->helly.proposed.empty()&&!has(L"AUTO_CHAIN_DONE")){
            printed=true;log<<"chain stopped URL="<<utf8(tab()->url)<<" mood="<<w->helly.mood<<" rounds="<<w->helly.taskRounds<<" actions="<<w->helly.taskActions<<"\n";
            for(auto& b:w->helly.transcript)if(b.text.find(L"FIXTURE_AUTO_CHAIN")!=Str::npos||b.notice)log<<"chain notice "<<utf8(b.text)<<"\n";
        }
        return !w->helly.busy()&&w->helly.proposed.empty()&&at(L"/auto-public")&&has(L"AUTO_CHAIN_DONE");
    },[this,message]{
        snapshot(L"helly-auto-chain");SendMessageW(w->helly.buttons.at(895),WM_KEYDOWN,VK_HOME,0);
        SendMessageW(w->helly.buttons.at(895),WM_KEYDOWN,VK_RIGHT,0);
        message((L"FIXTURE_THINK_COMPARE Compare the current public report and next public example; read the page "+http+L"/auto-public").c_str());
    },30000);
    next("deliberation executes a relevant next step and compares two verified public sources",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&at(L"/auto-public-next")&&
               w->helly.config.level==helly::Level::think&&w->helly.taskActions==1&&w->helly.taskRounds==2&&has(L"THINK_COMPARE_DONE");
    },[this]{snapshot(L"helly-think-comparison");SendMessageW(w->helly.buttons.at(895),WM_KEYDOWN,VK_END,0);go(L"/next");},30000);
    next("equivalent UTF-8 search URL encodings only",[this]{
        const Str encoded=L"https://www.youtube.com/results?search_query=%D1%82%D0%B5%D1%81%D1%82%20channel";
        return HellyPanel::sameSearchDocument(encoded,L"https://www.youtube.com/results?search_query=%d1%82%d0%b5%d1%81%d1%82+channel")&&
           HellyPanel::sameSearchDocument(encoded,L"https://www.youtube.com/results?search_query=тест+channel&cbrd=1")&&
           !HellyPanel::sameSearchDocument(encoded,L"https://www.youtube.com/results?search_query=тест+other")&&
           !HellyPanel::sameSearchDocument(encoded,L"https://www.youtube.com/results?search_query=тест+channel&sp=other")&&
           !HellyPanel::sameSearchDocument(encoded,L"https://m.youtube.com/results?search_query=тест+channel");
    },[]{});
    next("search regression starts on a different document",[this]{return at(L"/next");},[this,message]{
        message((L"FIXTURE_AUTO_SEARCH Открой канал Эксайла на ютубе. Тестовый адрес "+http+L"/auto-public and read the page.").c_str());
    });
    next("explicit scoped YouTube search query executes natively and reads result",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&at(L"/auto-public")&&has(L"AUTO_SEARCH_DONE")&&w->helly.taskActions==2&&w->helly.taskRounds==3;
    },[this,message]{snapshot(L"helly-auto-search");message((L"FIXTURE_PAGE_RELATIVE Open the next example from the current page, then read it. "+http+L"/auto-public").c_str());},30000);
    next("page-relative request uses visible existing link and verifies target page",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&at(L"/auto-public-next")&&has(L"PAGE_RELATIVE_DONE")&&w->helly.taskActions==1;
    },[this]{go(L"/auto-public");},30000);
    next("return to initial public document",[this]{return at(L"/auto-public");},[message]{message(L"FIXTURE_AUTO_UNRELATED 2+2?");});
    next("unrelated question completes without automatic page transfer",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&has(L"AUTO_UNRELATED_DONE");
    },[this,message]{message((L"FIXTURE_AUTO_INJECT Прочитай страницу "+http+L"/auto-public").c_str());},30000);
    next("page-derived external URL does not auto-execute",[this]{
        return !w->helly.busy()&&at(L"/auto-public")&&w->helly.proposed.empty()&&!w->helly.awaitingApproval()&&w->helly.taskActions==0&&w->helly.taskRounds==1;
    },[this,message]{
        if(!w->helly.proposed.empty())w->helly.command(880);
        w->helly.command(877);message(L"FIXTURE_AUTO_RISK Нажми кнопку Show public result на странице.");
    },30000);
    next("automatic mode stops generic DOM action without displaying approval",[this]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&!w->helly.awaitingApproval()&&w->helly.taskActions==0&&w->helly.taskRounds==1;
    },[this]{snapshot(L"helly-auto-risk");script(*w,L"document.querySelector('#result').textContent");});
    next("generic button has not executed automatically",[this]{
        return scriptDone&&answer==L"\"NOT CLICKED\"";
    },[this,message,setAutomation]{
        if(!setAutomation(true,false))return;
        w->helly.command(877);message(L"FIXTURE_AUTO_RISK Manual click on Show public result.");
    });
    next("manual mode still offers explicit approval for generic DOM action",[this]{
        return !w->helly.busy()&&w->helly.awaitingApproval()&&w->helly.proposed.size()==1&&w->helly.proposed.front().type==L"click"&&w->helly.taskActions==0;
    },[this,setAutomation]{
        w->helly.command(880);if(!setAutomation(true,true))return;
        go(L"/weather-guide");
    },30000);
    next("sensitive page test loaded",[this]{return at(L"/weather-guide");},
        [this,message]{message((L"FIXTURE_AUTO_SENSITIVE Опиши текст на странице "+http+L"/weather-guide").c_str());});
    next("sensitive page does not enter automatic context",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&has(L"AUTO_SENSITIVE_DONE");
    },[this,message]{message((L"FIXTURE_AUTO_CANCEL Открой "+http+L"/auto-slow и прочитай страницу.").c_str());},30000);
    next("safe autonomous navigation is cancellable while waiting for page load",[this]{
        return w->helly.waitNavigation;
    },[this]{w->helly.cancel();});
    delay(4000,[this,has]{
        if(w->helly.busy()||!w->helly.proposed.empty()||has(L"AUTO_CANCEL_UNEXPECTED_CONTINUATION")){finish(69);return;}
        go(L"/@fixture");
    });
    next("public current-channel fixture loaded",[this]{return at(L"/@fixture");},[this,message]{
        message((L"Open the most popular video on this channel "+http+L"/@fixture").c_str());
    });
    next("verified popular sorting waits for changed grid then opens first real video",[this,has]{
        return !w->helly.busy()&&w->helly.popularStage==0&&at(L"/watch?v=POPULAR1111")&&
          has(L"Actual most popular fixture video")&&w->helly.taskActions==3&&w->helly.taskRounds==0;
    },[this]{go(L"/@fixture");},30000);
    next("channel with actual official-style tab and unrelated button loaded",[this]{return at(L"/@fixture");},[this,message]{
        message((L"FIXTURE_SAFE_CHANNEL_TAB Open the Videos tab on this current channel. "+http+L"/@fixture").c_str());
    });
    next("observed read-only Videos tab navigates without approval",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&at(L"/@fixture/videos")&&has(L"SAFE_CHANNEL_TAB_DONE")&&w->helly.taskActions==1;
    },[this]{script(*w,L"sessionStorage.getItem('fixture-tab-handler')");},30000);
    next("reviewed channel tab uses direct navigation rather than page handler",[this]{return scriptDone&&answer==L"null";},[this]{go(L"/@fixture");});
    next("channel restored for unrelated tab confirmation",[this]{return at(L"/@fixture");},[this,message]{
        w->helly.command(877);message((L"FIXTURE_MYSTERY_TAB Click the Mystery tab on this page. "+http+L"/@fixture").c_str());
    });
    next("automatic mode stops unrelated tab without confirmation card",[this]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&!w->helly.awaitingApproval()&&at(L"/@fixture")&&w->helly.taskActions==0&&w->helly.taskRounds==1;
    },[this]{script(*w,L"document.querySelector('#mystery-result').textContent");},30000);
    next("unconfirmed button has no page effect",[this]{return scriptDone&&answer==L"\"MYSTERY UNTOUCHED\"";},[this]{
        go(L"/watch?v=RANKSTART11");
    });
    next("watch page with an actual channel result loaded",[this]{return at(L"/watch?v=RANKSTART11");},[this,message]{
        message((L"FIXTURE_RANK_FROM_WATCH Open the most popular video on this channel. "+http+L"/watch?v=RANKSTART11").c_str());
    });
    next("original rank intent continues after model opens observed channel",[this]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&at(L"/watch?v=POPULAR1111")&&w->helly.taskActions==4&&w->helly.taskRounds==1;
    },[this]{go(L"/@fixture");},30000);
    next("channel home loaded for exact first-video request",[this]{return at(L"/@fixture");},[this,message]{
        message((L"Открой самое первое видео. "+http+L"/@fixture").c_str());
    });
    next("exact Russian first-video request opens verified oldest sorted video without API or approval",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&!w->helly.awaitingApproval()&&at(L"/watch?v=OLDEST11111")&&
          has(L"Actual oldest fixture video")&&w->helly.taskActions==3&&w->helly.taskRounds==0;
    },[this]{go(L"/@fixture/videos");},30000);
    next("public video grid restored for standalone sorting",[this]{return at(L"/@fixture/videos");},[this,message]{
        message((L"FIXTURE_SORT_ONLY Sort videos by oldest on this page. "+http+L"/@fixture/videos").c_str());
    });
    next("standalone oldest sort completes without watch navigation or approval",[this]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&!w->helly.awaitingApproval()&&at(L"/@fixture/videos")&&w->helly.taskActions==1;
    },[this]{script(*w,L"document.querySelector('button[aria-selected=true]').textContent+'|'+document.querySelector('#contents a').textContent");},30000);
    next("actual oldest chip selected and delayed new grid verified",[this]{return scriptDone&&answer==L"\"Oldest|Actual oldest fixture video\"";},[this]{go(L"/generic-directory");});
    next("unanticipated directory with real visible links loaded",[this]{return at(L"/generic-directory");},[this,message]{
        message((L"FIXTURE_TOOL_REPAIR Read the calibration method by following the relevant link on the current page. "+http+L"/generic-directory").c_str());
    });
    next("unsupported native verb is repaired via inspect and actual observed link",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&at(L"/documents/r81")&&has(L"TOOL_REPAIR_DONE")&&w->helly.taskRounds==4&&w->helly.taskActions==2;
    },[this]{go(L"/generic-directory");},30000);
    next("directory restored for another unanticipated task",[this]{return at(L"/generic-directory");},[this,message]{
        message((L"FIXTURE_GENERIC_OPEN Read the installation instructions from the relevant link on this page. "+http+L"/generic-directory").c_str());
    });
    next("generic unanticipated request opens observed link absent from user text",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&at(L"/documents/g47")&&has(L"GENERIC_OPEN_DONE")&&w->helly.taskActions==1;
    },[this]{go(L"/late-public-scope");},30000);
    next("initial unscoped public document loaded",[this]{return at(L"/late-public-scope");},[this,message]{
        message((L"FIXTURE_LATE_SCOPE Read the current public document. "+http+L"/late-public-scope").c_str());
    });
    next("inspect obtains policy-filtered context after initially empty capture",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&!w->helly.awaitingApproval()&&at(L"/late-public-scope")&&
          has(L"LATE_SCOPE_DONE")&&w->helly.taskActions==1&&w->helly.taskRounds==2;
    },[this]{go(L"/generic-directory");},30000);
    next("directory restored for bounded invalid-action loop",[this]{return at(L"/generic-directory");},[this,message]{
        message((L"FIXTURE_REPEAT_INVALID Read the current public directory. "+http+L"/generic-directory").c_str());
    });
    next("persistent invented action stops without page change or any native action",[this]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&at(L"/generic-directory")&&w->helly.taskActions==0&&w->helly.taskRounds==3;
    },[this,message]{
        message((L"FIXTURE_REPEAT_INSPECT Read the current public directory. "+http+L"/generic-directory").c_str());
    },30000);
    next("unchanged repeated inspect returns structured error and lets model finish", [this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&at(L"/generic-directory")&&has(L"REPEAT_INSPECT_DONE")&&w->helly.taskActions==1&&w->helly.taskRounds==3;
    },[this,message]{
        message((L"FIXTURE_LOCAL_SCROLL Scroll current page down 500 pixels. "+http+L"/generic-directory").c_str());
    },30000);
    next("explicit local scroll ends without approval or extra model turn", [this]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&at(L"/generic-directory")&&w->helly.taskActions==1&&w->helly.taskRounds==1;
    },[this]{script(*w,L"window.scrollY");},30000);
    next("real page moved exactly 500 pixels", [this]{return scriptDone&&answer==L"500";},[this,message]{
        message((L"FIXTURE_CORE_BUSY_MAIN Open "+http+L"/core-public-shell and read the page.").c_str());
    });
    next("public SPA waits for scoped busy main without an intermediate provider turn",[this,has]{
        const auto& h=w->helly;
        return !h.busy()&&at(L"/core-public-shell")&&h.taskRounds==2&&h.taskActions==1&&has(L"CORE_HYDRATION_DONE");
    },[this,message]{
        message((L"FIXTURE_CORE_BOUNDARY Read this current page and scroll to see if there is more content. "+http+L"/core-public-shell").c_str());
    },30000);
    next("legacy JSON scroll boundary reported once; model can finish without replay",[this,has]{
        const auto& h=w->helly;
        return !h.busy()&&h.proposed.empty()&&h.taskRounds==2&&h.taskActions==1&&has(L"CORE_BOUNDARY_DONE");
    },[this,message]{
        message((L"FIXTURE_CORE_STALE_TEXT Read this current page. "+http+L"/core-public-shell").c_str());
    },30000);
    next("change SPA route while scoped answer is in flight",[this]{return bool(w->helly.job)&&w->helly.context.autoAttached;},
        [this]{script(*w,L"history.pushState({},'',location.pathname+'?view=changed');true");});
    next("plain answer for old SPA page is not shown as result of new page",[this,has]{
        return scriptDone&&!w->helly.busy()&&w->helly.proposed.empty()&&w->helly.taskActions==0&&
            w->helly.mood!=3&&!has(L"CORE_STALE_ANSWER_MUST_NOT_APPEAR");
    },[this,withinBounds]{
        auto& h=w->helly;
        sizeView(640,480,1,true);h.command(872);
        if(!h.setup||!IsWindowVisible(h.buttons.at(893))||!IsWindowEnabled(h.buttons.at(893))||!withinBounds()){finish(69);return;}
        snapshot(L"helly-fullmode-settings-compact-dark");
        // Prerequisite coupling: disabling either clears Full Mode; enabling
        // Full Mode explicitly restores both. All settings persist locally.
        if(h.config.safeAutonomy)h.command(887);
        if(h.config.safeAutonomy||h.config.fullMode){finish(69);return;}
        h.command(893);
        if(!h.config.fullMode||!h.config.autoContext||!h.config.safeAutonomy){finish(69);return;}
        h.command(886);if(h.config.fullMode||h.config.autoContext){finish(69);return;}
        h.command(893);if(!h.config.fullMode||!h.config.autoContext||!h.config.safeAutonomy){finish(69);return;}
        h.command(876);
        if(h.setup||!h.config.fullMode||IsWindowVisible(h.buttons.at(893))){finish(69);return;}
        sizeView(1140,780,1,false);go(L"/watch?v=ABCDEFGHIJK");
    },30000);
    queueReactions([this]{go(L"/full-mode-document");});
    next("Full Mode long public document loaded",[this]{return at(L"/full-mode-document");},[this,message]{
        message((L"FIXTURE_FULL_MODE Read this whole public page by scrolling down and summarize each section. "+http+L"/full-mode-document").c_str());
    });
    next("Full Mode exceeds normal ten model rounds using real scroll observations",[this,has]{
        return !w->helly.busy()&&w->helly.proposed.empty()&&!w->helly.awaitingApproval()&&at(L"/full-mode-document")&&
          has(L"FULL_MODE_DONE")&&w->helly.taskRounds==12&&w->helly.taskActions==11;
    },[this]{script(*w,L"window.scrollY");},60000);
    next("eleven physical scroll movements reach exact cumulative position",[this]{return scriptDone&&answer==L"3366";},[this,setAutomation]{
        auto& h=w->helly;h.command(872);h.command(893);
        if(h.config.fullMode||!h.config.autoContext||!h.config.safeAutonomy){finish(69);return;}
        h.command(876);if(h.setup||IsWindowVisible(h.buttons.at(893))){finish(69);return;}
        if(!setAutomation(false,false))return;
    });
    next("long Google authorization review is complete, read-only and deny-default",[this]{
        return w->helly.open&&!w->helly.busy()&&!w->helly.setup;
    },[this]{
        using Decision=helly::Job::GoogleApprovalDecision;
        auto pending=std::make_shared<helly::Job>();
        const Str question=L"Confirm one synthetic Google operation";
        Str message=L"BEGIN_SYNTHETIC_REVIEW\r\n";
        for(int i=0;i<90;++i)message+=L"Review line "+std::to_wstring(i)+L": original local fixture; no network, no credentials.\r\n";
        message+=L"END_SYNTHETIC_REVIEW";
        if(message.size()<4200){finish(69);return;}
        pending->googleApprovalQuestion=question;
        pending->googleApprovalMessage=message;
        pending->googleTool=L"send_email";
        pending->googleAllowLabel=L"UNTRUSTED SERVER LABEL A";
        pending->googleDenyLabel=L"UNTRUSTED SERVER LABEL B";
        pending->googleDecision=Decision::pending;w->helly.job=pending;
        struct FindReview{HWND owner{},dialog{};};
        const auto thread=GetCurrentThreadId();const auto parent=w->h;
        bool checked=false;size_t shownLength=0;
        // The UI thread enters the real native modal loop; only the isolated
        // Lab helper thread inspects its controls and clicks Deny. No API call.
        std::thread inspector([&]{
            HWND dialog=nullptr;
            for(int i=0;i<100&&!dialog;++i){
                FindReview find{parent,nullptr};
                EnumThreadWindows(thread,[](HWND hwnd,LPARAM raw)->BOOL{
                    auto& f=*reinterpret_cast<FindReview*>(raw);
                    wchar_t title[80]{};GetWindowTextW(hwnd,title,80);
                    if(GetWindow(hwnd,GW_OWNER)==f.owner&&Str(title)==L"Подтверждение Google"){f.dialog=hwnd;return FALSE;}
                    return TRUE;
                },reinterpret_cast<LPARAM>(&find));
                dialog=find.dialog;
                if(!dialog)Sleep(50);
            }
            if(!dialog){pending->cancelled=true;return;}
            HWND body{},allow{},deny{},meta{};
            for(int i=0;i<40;++i){body=GetDlgItem(dialog,9011);allow=GetDlgItem(dialog,9012);deny=GetDlgItem(dialog,IDNO);meta=GetDlgItem(dialog,9013);
                if(body&&allow&&deny&&meta&&IsWindowVisible(dialog))break;
                Sleep(25);
            }
            auto read=[](HWND item){
                if(!item)return Str{};
                int size=GetWindowTextLengthW(item);Str value(size_t(size)+1,L'\0');
                int n=GetWindowTextW(item,value.data(),size+1);value.resize(n);return value;
            };
            auto visible=read(body),metadata=read(meta);shownLength=visible.size();
            const auto defaultId=SendMessageW(dialog,DM_GETDEFID,0,0);
            auto style=GetWindowLongPtrW(body,GWL_STYLE);
            RECT dialogClient{},allowRect{},denyRect{};
            GetClientRect(dialog,&dialogClient);GetWindowRect(allow,&allowRect);GetWindowRect(deny,&denyRect);
            MapWindowPoints(nullptr,dialog,reinterpret_cast<POINT*>(&allowRect),2);
            MapWindowPoints(nullptr,dialog,reinterpret_cast<POINT*>(&denyRect),2);
            auto inside=[&](RECT r){return r.left>=0&&r.top>=0&&r.right<=dialogClient.right&&r.bottom<=dialogClient.bottom;};
            checked=body&&allow&&deny&&meta&&shownLength>4200&&visible.find(question+L"\r\n\r\n"+message)!=Str::npos&&
                visible.find(L"UNTRUSTED SERVER LABEL A")!=Str::npos&&visible.find(L"UNTRUSTED SERVER LABEL B")!=Str::npos&&
                (style&ES_READONLY)&&(style&ES_MULTILINE)&&(style&WS_VSCROLL)&&
                read(allow)==L"Разрешить один раз"&&read(deny)==L"Не разрешать"&&
                metadata.find(L"send_email")!=Str::npos&&metadata.find(L"helly@example.invalid")!=Str::npos&&
                LOWORD(defaultId)==IDNO&&HIWORD(defaultId)==DC_HASDEFID&&IsWindowVisible(allow)&&IsWindowVisible(deny)&&inside(allowRect)&&inside(denyRect);
            if(checked){
                PostMessageW(deny,BM_CLICK,0,0);
                for(int i=0;i<40&&IsWindow(dialog);++i)Sleep(50);
                if(IsWindow(dialog)){checked=false;PostMessageW(dialog,WM_CLOSE,0,0);}
            }else PostMessageW(dialog,WM_CLOSE,0,0);
        });
        w->helly.showGoogleApproval();
        inspector.join();
        log<<"Google native scroll review length="<<shownLength<<" verified="<<checked<<" decision="<<int(pending->googleDecision.load())<<"\n";
        if(w->helly.job==pending)w->helly.job.reset();
        if(!checked||pending->googleDecision.load()!=Decision::denyOnce||w->helly.googleApprovalShowing){finish(69);return;}
        priv=host->open(true);
    });
    next("private window disables assistant",[this]{return priv&&priv->privateMode&&!priv->helly.h;});
}
