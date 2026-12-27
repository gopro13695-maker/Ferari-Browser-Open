#include "Json.h"
namespace glass::helly {
// No ambient bridge or polling. A snapshot is requested by the local attach
// button. Action targets are rediscovered within the same document after review.
Str pageScript(const Action* a,const Element* expected,const Str& origin,bool fixture,bool developer,bool broadPublic,const Str& researchUrl){
    const auto local=parse(origin);developer=developer&&fixture&&local&&local->scheme==L"http"&&local->host==L"127.0.0.1"&&!local->port.empty()&&local->origin()==origin;
    Json instruction={{"origin",utf8(origin)},{"fixture",fixture},{"developer",developer},{"broadPublic",broadPublic&&!developer},{"researchRead",!researchUrl.empty()&&broadPublic&&!developer&&!a},{"researchUrl",utf8(researchUrl)}};
    if(a){
        if(!expected || expected->signature.empty() || origin.empty() || (a->type!=L"click" && a->type!=L"fill"))return L"false";
        instruction.update({{"type",utf8(a->type)},{"text",utf8(a->text)},{"index",expected->number-1},
                            {"role",utf8(expected->role)},{"label",utf8(expected->label)},{"signature",utf8(expected->signature)}});
    }
    return LR"JS(((cmd)=>{
'use strict';
if(location.origin!==cmd.origin || window!==window.top || (cmd.researchRead&&location.href!==cmd.researchUrl))return false;
const secret=/api[\s_-]*key|bearer|authorization|recovery[\s_-]*(phrase|code)|seed phrase|pass|token|cc-|identity|user.?name|account|card|pin\b|cvc|cvv|otp|one-time|credit|secret|iban|email|address|\bphone\b|парол|логин|почт|код\b|карт|телеф|ключ|purchase|checkout|payment|pay now|buy now|submit order|place order|delete account|transfer funds|sign in|log in|оплат|купить|заказать|перевести деньги|подтвердить покупку|удалить аккаунт|войти/i;
const visible=(e,r=e.getBoundingClientRect())=>{
  let left=Math.max(0,r.left),right=Math.min(innerWidth,r.right),
      top=Math.max(0,r.top),bottom=Math.min(innerHeight,r.bottom),opacity=1;
  if(right-left<2 || bottom-top<2)return false;
  for(let node=e;node;node=node.parentElement){
    const s=getComputedStyle(node);
    opacity*=Number(s.opacity);
    if(node.hidden || s.display==='none' || s.visibility!=='visible' || opacity<=.12 ||
      s.contentVisibility==='hidden')return false;
    // Root scrolling overflow is propagated to the viewport per CSS. A
    // document body can legitimately have clientHeight=0 (YouTube) while
    // visible descendants occupy the viewport. Do not clip these descendants
    // to that zero layout box; left/right/top/bottom are already viewport clipped.
    const rootStyle=getComputedStyle(document.documentElement);
    const viewportOverflow=node===document.documentElement ||
      (node===document.body&&(document.scrollingElement===node||
        (rootStyle.overflowX==='visible'&&rootStyle.overflowY==='visible')));
    if(node!==e&&!viewportOverflow){
      const b=node.getBoundingClientRect();
      if(/hidden|clip|auto|scroll|overlay/.test(s.overflowX)){
        left=Math.max(left,b.left+node.clientLeft);right=Math.min(right,b.left+node.clientLeft+node.clientWidth);
      }
      if(/hidden|clip|auto|scroll|overlay/.test(s.overflowY)){
        top=Math.max(top,b.top+node.clientTop);bottom=Math.min(bottom,b.top+node.clientTop+node.clientHeight);
      }
      if(right-left<2 || bottom-top<2)return false;
    }
  }
  // Occluded content behind overlays is not part of what the user sees.
  const hit=document.elementFromPoint((left+right)/2,(top+bottom)/2);
  return !!hit && (e.contains(hit) || hit.contains(e));
};
// Automatic scope is deliberately smaller than the explicit attachment.
// No header/nav/sidebar, credential forms, comments or editable UI are read.
const youtubeResults=['www.youtube.com','youtube.com','m.youtube.com'].includes(location.hostname) && location.pathname==='/results';
const h=location.hostname,path=location.pathname;
const fixtureChannel=cmd.fixture&&h==='127.0.0.1'&&location.protocol==='http:'&&!!location.port&&/^[/]@fixture(?:[/]videos|[/])?$/.test(path);
const ytHost=['www.youtube.com','youtube.com','m.youtube.com'].includes(h)||fixtureChannel;
const ytChannelBase=path.match(/^[/](?:@[A-Za-z0-9._-]{1,64}|channel[/]UC[A-Za-z0-9_-]{22})(?=[/]|$)/)?.[0]||'';
const youtubeChannel=ytHost&&!!ytChannelBase&&!location.search&&!location.hash&&
  ['', '/', '/videos', '/shorts', '/streams', '/playlists', '/community', '/about', '/featured'].includes(path.slice(ytChannelBase.length));
const youtubeWatch=ytHost&&path==='/watch'&&/^\?v=[A-Za-z0-9_-]{11}$/.test(location.search)&&!location.hash;
const domainOf=(host,base)=>host===base||host.endsWith('.'+base);
const googleResults=['google.com','google.ru','google.de','google.co.uk'].some(x=>domainOf(h,x))&&(path==='/search'||path==='/search/');
const yandexResults=['yandex.ru','ya.ru','yandex.com'].some(x=>domainOf(h,x))&&(path==='/search'||path==='/search/');
const bingResults=domainOf(h,'bing.com')&&(path==='/search'||path==='/search/');
const duckResults=domainOf(h,'duckduckgo.com')&&path==='/'&&!!location.search;
const webResults=googleResults||yandexResults||bingResults||duckResults;

)JS" LR"JS(// Known surface evidence, not a hostname-wide exemption. SPA page managers
// retain earlier hidden pages; never recover nodes from an inactive renderer.
const inactive='[hidden],[inert],[aria-hidden=true],[contenteditable],form,[role=dialog],ytd-popup-container,ytd-masthead,ytd-guide-renderer,ytd-mini-guide-renderer';
const channelRenderer='ytd-browse[page-subtype=channels],ytd-browse:has(yt-page-header-renderer),ytd-browse:has(ytd-c4-tabbed-header-renderer),ytd-browse:has(yt-page-header-view-model)';
const yandexTitles='a.OrganicTitle-Link[href],.Organic-Title a[href],a.organic__url[href],.serp-item h2 a[href],.serp-item h3 a[href],.serp-item [role=heading] a[href],.serp-item a[href]:has(> h2),.serp-item a[href]:has(> h3),a[data-testid="organic-title"][href],#search-result :is(li,[role=listitem]) a[href]:has(:is(h2,h3,[role=heading])),#search-result :is(li,[role=listitem]) :is(h2,h3,[role=heading]) a[href],#search-result :is(li,[role=listitem]) a[role=heading][href]';
const scopeVisible=e=>visible(e)&&!e.closest('form,[contenteditable],[hidden],[aria-hidden=true],[inert],ytd-masthead,ytd-guide-renderer,ytd-mini-guide-renderer,ytd-popup-container');
const chooseScope=(selectors,evidence='')=>{for(const selector of selectors){
  const all=Array.from(document.querySelectorAll(selector)).filter(e=>!e.closest(inactive)&&
    (!evidence||Array.from(e.querySelectorAll(evidence)).slice(0,160).some(a=>!a.closest(inactive)&&visible(a))));
  const match=all.find(scopeVisible);
  if(match)return match;
  // Result list containers may have a zero-sized/display:contents box or
  // a covered midpoint although the individual visible title links are valid.
  if(evidence&&all.length===1)return all[0]; // the verified descendant, not the container, is visible
  if(youtubeResults||webResults||youtubeWatch||youtubeChannel){
    const fallback=all.find(e=>!e.closest('form,[contenteditable],[hidden],[aria-hidden=true],[inert],[role=dialog]')&&Array.from(e.querySelectorAll('a[href]')).slice(0,60).some(a=>visible(a)));
    if(fallback)return fallback;
  }
}};
const autoRoot=youtubeResults?chooseScope(['ytd-search ytd-two-column-search-results-renderer #primary','ytd-search #contents','ytd-search','main,[role=main]']):
  yandexResults?chooseScope(['#search-result','#search-results','.serp-list','main,[role=main]','#search'],yandexTitles):
  webResults?chooseScope(['#search','#b_results','#search-result','#search-results','.serp-list','.results--main','[data-testid=mainline]','main,[role=main]']):
  youtubeWatch?chooseScope(['ytd-watch-flexy #above-the-fold','ytd-watch-flexy #primary-inner','ytd-watch-flexy #primary']):
  youtubeChannel?chooseScope([channelRenderer],'h1,[role=tab],yt-tab-shape a[href],#tabsContent a[href],#video-title,yt-lockup-metadata-view-model h3 a[href]'):
  chooseScope(['main,[role=main],article','#search,#b_results,#search-result,#search-results'])||
    (cmd.researchRead?chooseScope(['[itemprop="articleBody"]','[itemtype$="/Article"],[itemtype$="/NewsArticle"],[itemtype$="/TechArticle"]','[role=document]'],'h1,h2,p,dt,tr,[role=heading]'):null);
const privateSelector='input[type=password],input[autocomplete^="cc-"],input[autocomplete="one-time-code"],input[autocomplete="current-password"],input[autocomplete="new-password"],input[autocomplete="username"],[data-private="true"]';
const protectedInput=e=>
  e.matches(privateSelector)||
  /password|passcode|(?:^|[_ -])otp(?:$|[_ -])|access[_ -]?token|refresh[_ -]?token|api[_ -]?key|card[_ -]?number|cvv|cvc|one[_ -]?time[_ -]?code|парол/i.test([e.name,e.id,e.placeholder,e.getAttribute('aria-label')].join(' ')) ||
  (/^(email|tel|username)$/i.test(e.autocomplete||'') && !!e.value?.length);
const credentials=Array.from(document.querySelectorAll('input,textarea,select')).filter(protectedInput);
const privateMarker=!!document.querySelector('[data-private="true"]');
const privateDocument=/private repository|private document|shared with you|only you can see|personal workspace|confidential|частный документ|конфиденциально|только вы можете/i.test(document.title+' '+(autoRoot?.innerText||'').slice(0,6000));
const sensitivePage=privateMarker||privateDocument||credentials.length>0;
// On a known public organic results route, a blank hidden sign-in widget
// outside the result scope need not erase all public links. Any actual
// filled credential, visible auth field, or credential inside results still
// denies the whole page. No values are returned.
const actuallyHidden=e=>{
  for(let node=e;node;node=node.parentElement){
    const st=getComputedStyle(node);
    if(node.hidden||st.display==='none'||st.visibility==='hidden'||st.contentVisibility==='hidden')return true;
  }
  const r=e.getBoundingClientRect();return (r.width<1||r.height<1)&&!e.getClientRects().length;
};
const safeHiddenShell=credentials.every(e=>{
  const shell=e.closest('form,[role=dialog]');
  return !autoRoot?.contains(e)&&actuallyHidden(e)&&!e.value?.length&&(!shell||actuallyHidden(shell))&&
    (e.type==='password'||/^(current-password|new-password|username)$/i.test(e.autocomplete||''));
});
// A known public channel/watch may offer only verified public links when
// a separate blank hidden sign-in form exists. Do NOT clear sensitivePage:
// raw text, account controls and even the document title stay unavailable.
const publicMediaScope=!!autoRoot&&(youtubeChannel?autoRoot.matches(channelRenderer):youtubeWatch&&!!autoRoot.closest('ytd-watch-flexy'));
const publicMediaLinksOnly=publicMediaScope&&!!credentials.length&&!privateMarker&&!privateDocument&&safeHiddenShell;
const publicLinksEligible=!!autoRoot&&!privateMarker&&!privateDocument&&(!sensitivePage||publicMediaLinksOnly||((youtubeResults||webResults)&&safeHiddenShell));
)JS" LR"JS(// Unfamiliar sites are not presumed public merely because the URL is HTTPS.
// Detect visible account shells without reading identities, values, or cookies.
const shellNodes=[...document.querySelectorAll('header a[href],header button,nav a[href],nav button,[role=banner] a[href],[role=banner] button,[role=navigation] a[href],[role=navigation] button,[aria-label],[data-testid*=avatar]')];
const authShell=shellNodes.length>2500||shellNodes.some(e=>{
  if(!visible(e))return false;
  const label=(e.getAttribute('aria-label')||e.getAttribute('title')||e.innerText||'').trim().slice(0,100);
  if(/^(?:sign out|log out|logout|my account|account menu|profile menu|user menu|my profile|выход|выйти|личный кабинет|мой профиль|меню аккаунта|мой аккаунт)$/i.test(label))return true;
  if(/(?:account|profile|user)[-_ ]?(?:menu|avatar)|avatar[-_ ]?(?:button|menu)/i.test([e.id,e.getAttribute('data-testid'),e.getAttribute('aria-label')].join(' ')))return true;
  try{if(e instanceof HTMLAnchorElement&&/[/](?:logout|signout|my-account|dashboard|account-settings)(?:[/]|$)/i.test(new URL(e.href).pathname))return true;}catch{}
  return false;
});
const noIndex=[...document.querySelectorAll('meta[name=robots],meta[name=googlebot]')].some(e=>/\b(?:noindex|none)\b/i.test(e.content));
const unfamiliarPublicScope=!!autoRoot&&!sensitivePage&&!authShell&&!noIndex;
const dialogs=[...document.querySelectorAll('[role=dialog],dialog[open],#qc-cmp2-ui')].filter(e=>visible(e));
const researchDialog=dialogs.filter(e=>!dialogs.some(other=>other!==e&&e.contains(other)));
if(cmd.researchRead&&researchDialog.length){
  // Never accept tracking or submit a form. A uniquely visible consent
  // dialog can only be expanded or explicitly declined.
  const modal=researchDialog.length===1?researchDialog[0]:null;
  if(modal&&!sensitivePage&&!authShell&&!noIndex&&!privateMarker){
    const t=(modal.innerText||'').slice(0,6000);
    if(/cookie|файл[а-я]* cookie|куки/i.test(t)&&/privacy|consent|конфиденциальност|согласие|согласия/i.test(t)){
      const buttons=[...modal.querySelectorAll('button,[role=button]')].filter(e=>visible(e)&&!e.disabled&&e.getAttribute('aria-disabled')!=='true'&&!e.closest('form,[contenteditable]'));
      const label=e=>(e.innerText||e.getAttribute('aria-label')||'').replace(/\s+/gu,' ').trim().toLocaleLowerCase();
      const reject=buttons.filter(e=>/^(reject all(?: cookies)?|decline all|reject optional cookies|refuse all|only necessary(?: cookies)?|necessary only|отклонить все(?: cookie)?|отклонить всё|отказаться от всех|только необходимые(?: cookie)?|не согласен|отказаться)$/iu.test(label(e)));
      const options=buttons.filter(e=>/^(more options|manage options|manage consent|additional options|privacy settings|дополнительные параметры|управлять настройками|настройки конфиденциальности)$/iu.test(label(e)));
      const selected=reject.length===1?reject[0]:reject.length===0&&options.length===1?options[0]:null;
      if(selected){selected.click();return {site:location.origin,researchConsentChanged:true};}
    }
  }
  return {site:location.origin,researchConsentBlocked:true};
}

let publicReadRoot=null;
if(unfamiliarPublicScope){
  const articles=autoRoot.matches('article')?[autoRoot]:[...autoRoot.querySelectorAll('article')].filter(e=>visible(e));
  const canonical=[...document.querySelectorAll('link[rel=canonical]')];
  const described=!!document.querySelector('meta[name=description],meta[property="og:description"]');
  let publicCanonical=false;
  if(canonical.length===1)try{const u=new URL(canonical[0].href);publicCanonical=u.origin===location.origin&&u.pathname===location.pathname&&!u.search&&!u.hash;}catch{}
  // A public canonical route plus public metadata is stronger evidence
  // than a generic <article> alone (private applications use it too).
  // Some publishers use Open Graph article identity instead of a canonical
  // link. This alternative applies ONLY to a verified result, requires the
  // same exact public URL and cannot override a conflicting canonical.
  const ogUrls=document.querySelectorAll('meta[property="og:url"]');
  const ogType=(document.querySelector('meta[property="og:type"]')?.content||'').trim().toLowerCase();
  let publicArticle=false;
  if(cmd.researchRead&&canonical.length===0&&ogType==='article'&&ogUrls.length===1)
    try{publicArticle=new URL(ogUrls[0].content).href===location.href;}catch{}
  if((publicCanonical||publicArticle)&&described){
    if(articles.length===1)publicReadRoot=articles[0];
    else if([...autoRoot.querySelectorAll('h1')].some(e=>visible(e)))publicReadRoot=autoRoot;
    else if(cmd.researchRead&&autoRoot.matches('[itemprop="articleBody"],[itemtype$="/Article"],[itemtype$="/NewsArticle"],[itemtype$="/TechArticle"]')&&
      [...autoRoot.querySelectorAll('p,h2,dt,tr,[role=heading]')].slice(0,160).some(e=>visible(e)))publicReadRoot=autoRoot;
  }
}
const unfamiliarPublicRead=!!publicReadRoot;
// A research read is text-only. Don't enumerate controls, links or account UI
// or use the generic full-document snapshot. Everything below is local to the
// exact already-selected public URL in a visible, publication-verified scope.
)JS" LR"JS(if(cmd.researchRead){
  if(!publicReadRoot||!unfamiliarPublicScope||sensitivePage||authShell||noIndex||researchDialog.length)return false;
  const excluded='form,script,style,noscript,template,code,pre,input,textarea,select,option,button,[role=button],[role=textbox],[contenteditable],[hidden],[aria-hidden=true],[inert],[data-private],header,nav,aside,footer,[role=navigation],[role=complementary],[role=banner],[role=contentinfo],[role=menu],dialog,[role=dialog],[aria-modal=true],[id*=cookie-banner i],[class*=cookie-banner i],[id*=cookie-consent i],[class*=cookie-consent i],[data-nosnippet],[id*=comment i],[class*=comment i],[data-ad],.ad,[itemprop=comment]';
  // Preserve scroll-accessible content but not CSS-clipped/off-canvas text,
  // collapsed <details>, or material hidden behind an article/paywall mask.
  const styles=new WeakMap(),regions=new WeakMap();
  const style=e=>{if(!styles.has(e))styles.set(e,getComputedStyle(e));return styles.get(e);};
  const region=e=>{
    if(!e)return {l:0,r:innerWidth,t:-scrollY,b:Infinity,opacity:1};
    if(regions.has(e))return regions.get(e);
    const parent=region(e.parentElement);if(!parent||e.matches(excluded)){regions.set(e,null);return null;}
    const s=style(e),opacity=parent.opacity*Number(s.opacity);
    if(s.display==='none'||s.visibility!=='visible'||s.contentVisibility==='hidden'||opacity<=.12||s.position==='fixed'||
       s.clipPath!=='none'||(s.clip!=='auto'&&s.clip!=='')||s.maskImage!=='none'){
      regions.set(e,null);return null;
    }
    const bounds={...parent,opacity};
    if(e!==document.body&&e!==document.documentElement){
      const rect=e.getBoundingClientRect();
      if(/hidden|clip/.test(s.overflowX)){bounds.l=Math.max(bounds.l,rect.left+e.clientLeft);bounds.r=Math.min(bounds.r,rect.left+e.clientLeft+e.clientWidth);}
      if(/hidden|clip/.test(s.overflowY)){bounds.t=Math.max(bounds.t,rect.top+e.clientTop);bounds.b=Math.min(bounds.b,rect.top+e.clientTop+e.clientHeight);}
    }
    regions.set(e,bounds);return bounds;
  };
  const walker=document.createTreeWalker(publicReadRoot,NodeFilter.SHOW_TEXT);
  const safe=line=>line&&!secret.test(line)&&!/(?:\b\d[ -]?){12,19}\b|[\w-]{25,}\.[\w-]{12,}\.|[\w.+-]+@[\w.-]+\.[a-z]{2,}/i.test(line);
  const clean=line=>line.replace(/[\u0000-\u001f\u007f\u202a-\u202e\u2066-\u2069\s]+/gu,' ').trim();
  const seen=new Set();let excerpt='',lastBlock=null,parts=[],blockLength=0;
  const flush=()=>{
    const line=clean(parts.join(' '));parts=[];blockLength=0;
    if(!safe(line)||seen.has(line)||excerpt.length>=8000)return;
    seen.add(line);excerpt+=(excerpt?'\n':'')+line.slice(0,7999-excerpt.length);
  };
  let visited=0;
  for(let node;(node=walker.nextNode())&&visited++<9000&&excerpt.length<8000;){
    const element=node.parentElement,value=clean(node.nodeValue||'');
    if(!element||!value)continue;
    const box=region(element);if(!box)continue;
    const details=element.closest('details:not([open])');
    if(details&&!details.querySelector(':scope > summary')?.contains(element))continue;
    const range=document.createRange();range.selectNodeContents(node);
    if(![...range.getClientRects()].some(r=>Math.min(r.right,box.r)-Math.max(r.left,box.l)>1&&Math.min(r.bottom,box.b)-Math.max(r.top,box.t)>1))continue;
    // Use DOM text chunks, not a container's innerText. A hidden child or
    // inline CTA neither leaks its content nor discards an entire paragraph.
    const block=element.closest('tr,[role=row]')||element.closest('p,h1,h2,h3,h4,h5,h6,[role=heading],dt,dd,li,figcaption,blockquote');
    const holder=block||element.closest('div,section,[role=document],article')||publicReadRoot;
    if(!block&&element.closest('a[href]'))continue;
    if(lastBlock!==holder||blockLength+value.length>1350){flush();lastBlock=holder;}
    // A long naturally wrapped text node is valid; bound allocation.
    parts.push(value.slice(0,1400));blockLength+=Math.min(1400,value.length)+1;
  }
  flush();
  return {site:location.origin,text:'',elements:[],publicLinks:[],publicLinksEligible:true,autoScope:true,sensitivePage:false,autoText:'',unfamiliarPublicScope:true,unfamiliarPublicRead:true,publicExcerpt:'',researchExcerpt:excerpt.slice(0,8000)};
}
)JS" LR"JS(
const withinAuto=e=>!!autoRoot && autoRoot.contains(e) && !e.closest('header,nav,aside,footer,form,[role=navigation],[role=complementary],[role=banner],[role=contentinfo],[role=menu],[role=dialog],[contenteditable],[id*=comment],[class*=comment],ytd-masthead,ytd-guide-renderer,ytd-mini-guide-renderer,ytd-popup-container,ytd-comments,#secondary,#secondary-inner');
)JS" LR"JS(const yandexOrganic=e=>yandexResults&&!!autoRoot&&autoRoot.contains(e)&&e.matches(yandexTitles)&&
  !!e.closest('#search-result :is(li,[role=listitem]),.serp-item')&&
  !e.closest('nav,aside,footer,form,[role=navigation],[role=complementary],[role=banner],[role=contentinfo],[role=menu],[role=dialog],[contenteditable],[hidden],[aria-hidden=true],[inert],[data-ad],.ad,.serp-item_ad')&&
  !e.closest('[id*=comment],[class*=comment]');
const controls=[],elements=[],candidates=[];
// The local binding is never sent to the model; recheck current URL and target
// details at approval time, preventing stale-number clicks after navigation.
)JS" LR"JS(const binding=el=>{
  const path=[];
  for(let node=el; node && path.length<80;node=node.parentElement){
      let n=0; for(let prev=node.previousElementSibling;prev;prev=prev.previousElementSibling)n++;
      path.push(node.tagName+':'+n);
  }
  const s=JSON.stringify([location.href,performance.timeOrigin,path,el.tagName,
      el.id,el.name,el.getAttribute('type'),el.getAttribute('href'),
      el.getAttribute('role'),el.getAttribute('aria-label'),el.getAttribute('aria-labelledby'),
      el.getAttribute('aria-controls'),el.getAttribute('aria-expanded'),el.getAttribute('aria-checked'),
      el.getAttribute('aria-pressed'),el.getAttribute('aria-selected'),el.form?.action,el.form?.method]);
  let h=2166136261;
  for(let i=0;i<s.length;i++)h=Math.imul(h^s.charCodeAt(i),16777619);
  return (h>>>0).toString(16).padStart(8,'0');
};
const norm=s=>(s||'').replace(/[\u0000-\u001f\u007f\u202a-\u202e\u2066-\u2069\s]+/gu,' ').trim();
const ytTabSelector='yt-tab-shape a[href],#tabsContent tp-yt-paper-tab a[href],#tabsContent a[role=tab][href],yt-tab-group-shape a[role=tab][href]';
const semanticTabSelector='yt-tab-group-shape [role=tab],#tabsContent [role=tab],[role=tablist] yt-tab-shape[role=tab]';
const ytOwnerSelector='ytd-watch-flexy #owner ytd-video-owner-renderer a[href],ytd-watch-flexy #owner #channel-name a[href],ytd-watch-flexy ytd-video-owner-renderer #channel-name a[href]';
const ytUploadTitle='ytd-rich-item-renderer :is(h3,#video-title,a.yt-lockup-metadata-view-model__title),ytd-grid-video-renderer :is(h3,#video-title),ytd-channel-video-player-renderer :is(h3,#title)';
const mediaExcluded='[role=menu],[role=dialog],[contenteditable],[id*=comment],[class*=comment],ytd-comments,ytd-engagement-panel-section-list-renderer,ytd-account-item-renderer,ytd-account-section-list-renderer,ytd-multi-page-menu-renderer,#channel-header-buttons,#buttons,#actions,ytd-masthead,ytd-guide-renderer,ytd-mini-guide-renderer,ytd-popup-container,ytd-rich-shelf-renderer,ytd-promoted-video-renderer,ytd-ad-slot-renderer,[data-ad]';
const publicMediaText=e=>publicMediaScope&&autoRoot.contains(e)&&!e.closest(mediaExcluded)&&(
  youtubeChannel?!!(e.closest('h1')||e.closest(ytUploadTitle)):
    !!(e.closest('h1')||e.closest('#channel-name')?.closest('#owner,ytd-video-owner-renderer')));

const sectionFor=el=>{
  const label=norm(el.getAttribute('aria-label')||el.innerText).toLocaleLowerCase();
  if(/^(home|главная)$/u.test(label))return '/featured';
  if(/^(videos|видео)$/u.test(label))return '/videos';
  if(/^(shorts|короткие видео)$/u.test(label))return '/shorts';
  if(/^(live|трансляции)$/u.test(label))return '/streams';
  if(/^(playlists|плейлисты)$/u.test(label))return '/playlists';
  if(/^(community|posts|сообщество|записи)$/u.test(label))return '/community';
  if(/^(about|о канале)$/u.test(label))return '/about';
  return '';
};
const nativeTab=el=>{
  if(!youtubeChannel||!publicLinksEligible||!publicMediaScope||!autoRoot.contains(el)||el.closest(inactive+','+mediaExcluded)||!visible(el))return '';
  if(el.matches(ytTabSelector)&&!el.hasAttribute('onclick')&&!el.hasAttribute('onmousedown')){
    try{
      const u=new URL(el.href), allowed=['','/','/videos','/shorts','/streams','/playlists','/community','/about','/featured'];
      if(u.origin!==location.origin||u.search||u.hash||u.username||u.password)return '';
      if(u.pathname.startsWith(ytChannelBase)&&allowed.includes(u.pathname.slice(ytChannelBase.length)))return u.href;
      // YouTube serves /channel/ID with tab links under /@handle. Accept an
      // alias only if the page metadata binds both names; keep the resulting
      // section on the current ID so an unrelated channel is never opened.
      const section=sectionFor(el),alias=u.pathname.match(/^[/]@[A-Za-z0-9._-]{1,64}(?=[/]|$)/)?.[0];
      const sameId=ytChannelBase.startsWith('/channel/')&&Array.from(document.querySelectorAll('meta[itemprop=channelId]'))
        .some(m=>m.content===ytChannelBase.slice('/channel/'.length));
      const publicAlias=alias&&Array.from(document.querySelectorAll('link[rel=canonical],meta[property="og:url"]')).some(m=>{
        try{const x=new URL(m.href||m.content);return x.origin===location.origin&&x.pathname===alias&&!x.search&&!x.hash&&!x.username&&!x.password;}catch{return false;}
      });
      return sameId&&publicAlias&&section&&u.pathname===alias+section?location.origin+ytChannelBase+section:'';
    }catch{return '';}
  }
  // YouTube's newer channel header uses semantic custom tabs rather than
  // hyperlinks. Recognize the real section grammar, never invoke its event.
  if(!el.matches(semanticTabSelector)||el.getAttribute('role')!=='tab'||el.getAttribute('aria-selected')!=='false')return '';
  const list=el.closest('[role=tablist]');
  if(!list||!autoRoot.contains(list)||list.closest('ytd-rich-grid-renderer,ytd-grid-renderer'))return '';
  const tabs=[...list.querySelectorAll('[role=tab]')].filter(t=>t.closest('[role=tablist]')===list);
  const sections=tabs.map(sectionFor).filter(Boolean),section=sectionFor(el);
  if(!section||tabs.length<2||tabs.length>12||!sections.includes('/featured')||!sections.includes('/videos')||
    sections.filter(x=>x===section).length!==1||tabs.filter(t=>t.getAttribute('aria-selected')==='true').length!==1||
    !tabs.every(t=>['true','false'].includes(t.getAttribute('aria-selected'))))return '';
  return location.origin+ytChannelBase+section;
};
const nativeSort=el=>{
  if(!youtubeChannel||path!==ytChannelBase+'/videos'||!publicMediaScope||!autoRoot.contains(el)||el.closest(mediaExcluded)||!publicLinksEligible||!el.matches('button[role=tab].ytChipShapeButtonReset[aria-selected]')||!el.closest('ytd-rich-grid-renderer #header [role=tablist],ytd-grid-renderer #header [role=tablist],ytd-rich-grid-renderer chip-bar-view-model [role=tablist],ytd-grid-renderer chip-bar-view-model [role=tablist]')||el.closest('form,[role=dialog],ytd-popup-container'))return '';
  const label=norm(el.innerText||el.getAttribute('aria-label'));
  if(/^(Popular|Most popular|Популярные|По популярности)$/iu.test(label))return 'popular';
  if(/^(Latest|Recent|Recently uploaded|Новые|Последние)$/iu.test(label))return 'latest';
  if(/^(Oldest|Старые|Сначала старые)$/iu.test(label))return 'oldest';
  return '';
};
const sensitiveForm=form=>form && Array.from(form.querySelectorAll('input,textarea,select')).some(el=>
  el.type==='password' || /^(cc-|one-time-code|current-password|new-password|username|email|tel)/i.test(el.autocomplete||'') ||
  secret.test([el.id,el.name,el.placeholder,el.getAttribute('aria-label'),el.autocomplete].join(' ')));
)JS" LR"JS(const n=document.querySelectorAll('a[href],button,[role="button"],[role="tab"],input,textarea');
// Only supplement a missing ordinary control name inside the current
// *public* scope. A page must not launder a private/header/form label into
// a public link by referencing it with aria-labelledby. Do not read values.
const publicControlName=el=>{
  if(sensitivePage||privateDocument||privateMarker||authShell||noIndex||!withinAuto(el))return '';
  const excluded='[hidden],[inert],[aria-hidden=true],[contenteditable],[data-private=true],form,input,textarea,select,button,[role=button],[role=textbox],dialog,[role=dialog],script,style,template,pre,code';
  const clip=s=>{const t=norm(s);return t.length&&t.length<=96&&!secret.test(t)&&
    !/https?:|[\w.+-]+@[\w.-]+\.[a-z]{2,}|(?:\d[ -]?){12,}|[\w-]{25,}\.[\w-]{12,}/i.test(t)?t:'';};
  const refs=(el.getAttribute('aria-labelledby')||'').trim().split(/\s+/).filter(Boolean);
  if(refs.length){
    if(refs.length>3||new Set(refs).size!==refs.length)return '';
    const group=el.closest('article,section,main,[role=main]'),parts=[];
    for(const id of refs){
      const ref=document.getElementById(id);
      if(!ref||id.length>120||ref.closest(excluded)||!withinAuto(ref)||ref.closest('article,section,main,[role=main]')!==group||
         !visible(ref)||document.querySelectorAll('#'+CSS.escape(id)).length!==1)return '';
      const walker=document.createTreeWalker(ref,NodeFilter.SHOW_TEXT);let item,reads=0,part='';
      while((item=walker.nextNode())){
        if(++reads>30)return '';const p=item.parentElement;if(!p||p.closest(excluded))continue;
        const range=new Range();range.selectNodeContents(item);if(!visible(p,range.getBoundingClientRect()))continue;
        part+=item.nodeValue||'';if(part.length>120)return '';
      }
      const text=clip(part);if(!text)return '';parts.push(text);
    }
    return clip(parts.join(' '));
  }
  if(el.childElementCount>6)return '';
  const icons=[...el.querySelectorAll('img[alt],svg')].filter(node=>!node.closest('[hidden],[inert],[aria-hidden=true],[data-private=true]')&&visible(node));
  if(icons.length!==1)return '';
  const icon=icons[0];return icon.tagName.toLowerCase()==='img'?clip(icon.getAttribute('alt')):
    clip(icon.getAttribute('aria-label')||icon.querySelector(':scope > title')?.textContent||'');
};
// Oversized pages may still be read, but controls are unavailable rather than
// approving a target from a partial list.
if(n.length<=2500)for(const el of n){
  if(el.disabled || el.closest('[hidden],[inert],[aria-hidden=true],[aria-disabled=true],[contenteditable]') || !visible(el))continue;
  // An already-selected tab is not useful as an actionable control. Its
  // visible title still appears in the document excerpt.
  if(el.getAttribute('role')==='tab'&&el.getAttribute('aria-selected')==='true')continue;
  const input=el instanceof HTMLInputElement || el instanceof HTMLTextAreaElement;
  if(input && (el.readOnly || !(cmd.developer?['search','text','textarea','email','url','tel']:['search','text','textarea']).includes(el.type) || (!cmd.developer&&el.value.length)))continue;
  if(!cmd.developer&&sensitiveForm(el.form || el.closest('form')))continue;
  const resolvedTab=nativeTab(el);
  let role=input?'text':el instanceof HTMLAnchorElement||resolvedTab?'link':'button';
  if(role==='link' && (!resolvedTab&&!/^https?:$/.test(el.protocol) || el.hasAttribute('download')))continue;
  const label=norm(el.getAttribute('aria-label'))||norm(input?el.placeholder:el.innerText)||norm(el.title)||
    (!input?publicControlName(el):'')||norm(cmd.developer?(el.id||el.name||el.tagName):'');
  if(!label || label.length>96 || (!cmd.developer&&secret.test([label,el.id,el.name,el.autocomplete].join(' '))))continue;
  if(!cmd.developer&&!input && /^(send|post|publish|submit|confirm|delete|transfer|отправить|опубликовать|подтвердить|удалить|перевести)(?:\s|$)/i.test(label))continue;
  candidates.push({role,label,el});
}
const counts=new Map();
for(const e of candidates){
  const key=e.role+'\0'+e.label;
  counts.set(key,(counts.get(key)||0)+1);
}
// Don't expose ambiguous targets such as two identical "Select" buttons;
// a swapped slot must not inherit the earlier approval.
for(const {role,label,el} of candidates){
  if(counts.get(role+'\0'+label)!==1)continue;
  const tab=nativeTab(el),sort=nativeSort(el);
  elements.push({number:elements.length+1,role,label,signature:binding(el),nativeSort:sort,
    destination:role==='link'?(tab?location.origin:el.origin):'',
    autoScope:cmd.developer||(!sensitivePage && (youtubeChannel||youtubeWatch?
      (!!tab||!!sort||(withinAuto(el)&&role==='link'&&(publicMediaText(el)||el.matches(ytOwnerSelector)))):
      (withinAuto(el)&&(!yandexResults||el.matches(yandexTitles)))) && role!=='text'),
    target:tab||((cmd.developer||(!sensitivePage && withinAuto(el))) && role==='link' && !el.hasAttribute('onclick') && !el.hasAttribute('onmousedown') && !el.form?el.href:'')});controls.push(el);
  if(controls.length===60)break;
}
// YouTube channel renderers often repeat the exact same anchor as
// thumbnail/title. Keep a separate deduplicated read-only list (no click
// indices), so duplicate controls cannot become approved DOM actions.
)JS" LR"JS(const publicLinks=[];
if(!cmd.type && publicLinksEligible){
  // Only organic result-title anchors, not arbitrary ad/nav/form controls.
  const selectors=youtubeResults?'a[href]':googleResults?'a[href]:has(h3)':yandexResults?yandexTitles:bingResults?'li.b_algo h2 a[href]':duckResults?'a[data-testid="result-title-a"][href],a.result__a[href]':'a[href]';

  const nodes=Array.from(autoRoot.querySelectorAll(selectors));
  if(yandexResults)for(const heading of [...nodes]){
    const row=heading.closest('#search-result :is(li,[role=listitem]),.serp-item');
    if(!row)continue;
    for(const link of row.querySelectorAll('a[href]'))if(link.href===heading.href&&link!==heading&&!nodes.includes(link)&&visible(link))nodes.push(link);
  }
  for(const el of autoRoot.querySelectorAll(youtubeChannel?ytTabSelector+','+semanticTabSelector:youtubeWatch?ytOwnerSelector:':not(*)'))if(!nodes.includes(el))nodes.push(el);
  // Decode only explicit destination parameters in recognized SERP wrappers.
  // Never visit/resolve the wrapper or infer targets from opaque trackers.
  const direct=el=>{
    let u;try{u=new URL(el.href);}catch{return null;}
    const unique=(...keys)=>{const values=keys.flatMap(k=>u.searchParams.getAll(k));return values.length===1?values[0]:null;};
    let dst=null;
    if(googleResults&&u.hostname===h&&u.pathname==='/url')dst=unique('q','url');
    else if(duckResults&&domainOf(u.hostname,'duckduckgo.com')&&u.pathname==='/l/')dst=unique('uddg');
    else if(yandexResults&&domainOf(u.hostname,'yandex.ru')&&u.pathname==='/clck/jsredir')dst=unique('url');
    if(dst!==null){try{u=new URL(dst);}catch{return null;}}
    if((u.protocol!=='https:'&&!(fixtureChannel&&u.origin===location.origin))||u.username||u.password||(!fixtureChannel&&u.port)||u.hash)return null;
    const playlist=['www.youtube.com','youtube.com','m.youtube.com'].includes(u.hostname)&&u.pathname==='/playlist'&&/^\?list=PL[A-Za-z0-9_-]{32}$/.test(u.search);
    if(u.search&&!(domainOf(u.hostname,'youtube.com')&&u.pathname==='/watch'&&/^\?v=[A-Za-z0-9_-]{11}$/.test(u.search))&&!(webResults&&cmd.broadPublic&&playlist))return null;
    if(u.href.length>2048||domainOf(u.hostname,'yabs.yandex.ru')||domainOf(u.hostname,'ad.doubleclick.net'))return null;
    return u;
  };
  if(youtubeChannel||youtubeWatch)nodes.sort((a,b)=>Number(b.matches(youtubeChannel?ytTabSelector:ytOwnerSelector))-Number(a.matches(youtubeChannel?ytTabSelector:ytOwnerSelector)));
  const results=new Map(),labels=new Map();
  if(nodes.length<=2500)for(const el of nodes){
    const verifiedTab=nativeTab(el);
    const routeTab=!!verifiedTab;
    const ownerLink=youtubeWatch&&el.matches(ytOwnerSelector);
    const playlistCandidate=webResults&&cmd.broadPublic&&(()=>{
      const dest=direct(el);if(!dest||!['www.youtube.com','youtube.com','m.youtube.com'].includes(dest.hostname)||dest.pathname!=='/playlist'||!/^\?list=PL[A-Za-z0-9_-]{32}$/.test(dest.search))return false;
      const r=el.getBoundingClientRect();if(r.width<2||r.height<2)return false;
      for(let n=el;n;n=n.parentElement){const st=getComputedStyle(n);if(n.hidden||st.display==='none'||st.visibility!=='visible'||Number(st.opacity)<.12||st.contentVisibility==='hidden')return false;}
      return true;
    })();
    if(((youtubeWatch||youtubeChannel)&&(!publicMediaScope||el.closest(mediaExcluded)))||
      (youtubeChannel&&!routeTab&&!(withinAuto(el)&&publicMediaText(el)&&el instanceof HTMLAnchorElement&&el.pathname==='/watch'))||
      (!withinAuto(el)&&!yandexOrganic(el)&&!routeTab&&!ownerLink)||(!visible(el)&&!playlistCandidate)||el.hasAttribute('download')||
      el.closest('form,[contenteditable],[hidden],[aria-hidden=true],[inert],[role=dialog],ytd-popup-container'))continue;
    const u=verifiedTab?new URL(verifiedTab):direct(el);if(!u)continue;
    if(youtubeResults&&(!['www.youtube.com','youtube.com','m.youtube.com'].includes(u.hostname)||u.search||!/^\/(?:@[A-Za-z0-9._-]{1,64}|channel\/UC[A-Za-z0-9_-]{22})\/?$/.test(u.pathname)))continue;
    // Ordinary public pages expose only same-origin direct links. No form,
    // raw event invocation, external redirects or arbitrary query parameters.
    if(!youtubeResults&&!webResults){
      if((u.origin!==location.origin&&(!cmd.broadPublic||!unfamiliarPublicScope||youtubeWatch||youtubeChannel))||(!routeTab&&(el.hasAttribute('onclick')||el.hasAttribute('onmousedown'))))continue;
      if(youtubeWatch&&(!ownerLink||u.search||!/^\/(?:@[A-Za-z0-9._-]{1,64}|channel\/UC[A-Za-z0-9_-]{22})\/?$/.test(u.pathname)))continue;
      if(routeTab&&(!u.pathname.startsWith(ytChannelBase)||!['','/','/videos','/shorts','/streams','/playlists','/community','/about','/featured'].includes(u.pathname.slice(ytChannelBase.length))||u.search))continue;
    }
    if(el.closest('[data-ad],.ad,.serp-item_ad,.b_ad,.result--ad,ytd-promoted-sparkles-web-renderer,ytd-ad-slot-renderer,ytd-promoted-video-renderer')||(webResults&&u.hostname===h))continue;
    const fullLabel=norm(playlistCandidate?(el.querySelector('h3,h2,[role=heading]')?.innerText||el.innerText||el.title):yandexOrganic(el)?(el.innerText||el.getAttribute('aria-label')||el.title):(el.getAttribute('aria-label')||el.innerText||el.title))||
      (!webResults&&!youtubeResults&&!youtubeChannel&&!youtubeWatch?publicControlName(el):'');
    if(secret.test(fullLabel))continue;
    const label=fullLabel.length>96&&yandexOrganic(el)?fullLabel.slice(0,96).trim():fullLabel;
    if(!label||label.length>96||secret.test(label))continue;
    const key=label+'\0'+u.href;
    if(!results.has(key))results.set(key,{label,target:u.href,signature:binding(el)});
    if(!labels.has(label))labels.set(label,new Set());
    labels.get(label).add(u.href);
  }
  for(const r of results.values()){
    if(labels.get(r.label).size!==1)continue;
    publicLinks.push(r);if(publicLinks.length>=20)break;
  }
}
if(cmd.type){
  const el=controls[cmd.index],e=elements[cmd.index];
  if(!e || !el || e.role!==cmd.role || e.label!==cmd.label || e.signature!==cmd.signature || !el.isConnected)return false;
  const b=el.getBoundingClientRect();
  const hit=document.elementFromPoint((Math.max(0,b.left)+Math.min(innerWidth,b.right))/2,
      (Math.max(0,b.top)+Math.min(innerHeight,b.bottom))/2);
  if(!hit || !el.contains(hit))return false;
  if(cmd.type==='click' && e.role!=='text'){el.click();return true;}
  if(cmd.type!=='fill' || e.role!=='text' || (!cmd.developer&&el.value.length))return false;
  const proto=el instanceof HTMLInputElement?HTMLInputElement.prototype:HTMLTextAreaElement.prototype;
  Object.getOwnPropertyDescriptor(proto,'value').set.call(el,cmd.text);
  el.dispatchEvent(new Event('input',{bubbles:true}));el.dispatchEvent(new Event('change',{bubbles:true}));
  return true;
}
)JS" LR"JS(let text='',autoText='',publicExcerpt='',autoLines=0,count=0;
const walk=document.createTreeWalker(document.body||document.documentElement,NodeFilter.SHOW_TEXT);
for(let node;(node=walk.nextNode()) && count++<15000 && (text.length<5500 || (autoRoot && !sensitivePage && autoText.length<2200 && autoLines<18));){
  const p=node.parentElement;
  if(!p || p.closest('form,script,style,noscript,template,code,pre,textarea,select,option,input,[contenteditable],[hidden],[aria-hidden=true],[inert],[role=textbox]'))continue;
  const line=norm(node.nodeValue);
  if(!line || !visible(p))continue;
  const range=new Range(); range.selectNodeContents(node);
  if(!visible(p,range.getBoundingClientRect()))continue;
  if(secret.test(line) || /(?:\b\d[ -]?){12,19}\b|[\w-]{25,}\.[\w-]{12,}\.|[\w.+-]+@[\w.-]+\.[a-z]{2,}/i.test(line))continue;
  if(text.length<5500)text+=line.slice(0,5500-text.length)+'\n';
  if(publicReadRoot&&publicReadRoot.contains(p)&&withinAuto(p)&&publicExcerpt.length<2200)publicExcerpt+=line.slice(0,2200-publicExcerpt.length)+'\n';
  if(!sensitivePage && withinAuto(p) && (!yandexResults||!!p.closest(yandexTitles)) && (!(youtubeChannel||youtubeWatch)||publicMediaText(p)) && autoText.length<2200 && autoLines<18){
    autoText+=line.slice(0,2200-autoText.length)+'\n';autoLines++;
  }
}
const researchExcerpt='';
// This signal never goes to the provider. It permits only a bounded local
// recapture of this exact search document while a known organic renderer is
// empty/loading. A login, consent dialog or private document is not 'loading'.
const fixtureSearch=cmd.fixture&&h==='127.0.0.1'&&location.protocol==='http:'&&!!location.port&&
  /^[/]canonical-search[/]?$/.test(path)&&new URLSearchParams(location.search).getAll('text').length===1;
const pendingSelector=yandexResults?'#search-result,#search-results,.serp-list':youtubeResults?'ytd-search ytd-two-column-search-results-renderer #primary,ytd-search #contents':fixtureSearch?'main,[role=main]':'';
const pendingScope=pendingSelector&&!sensitivePage&&!publicLinks.length&&!document.querySelector('[aria-modal=true]:not([hidden])')&&
  !Array.from(document.querySelectorAll('[role=dialog],dialog[open]')).some(e=>visible(e))&&
  Array.from(document.querySelectorAll(pendingSelector)).some(e=>!e.closest(inactive)&&!actuallyHidden(e)&&
    (e.getAttribute('aria-busy')==='true'||e.hasAttribute('is-loading')||
     (e.childElementCount===0&&!e.textContent.trim())||!!e.querySelector('[aria-busy=true],tp-yt-paper-spinner[active]')));
const publicScopePending=!!pendingScope;
// Generic app shells can finish navigation before their primary public
// content loads. A visible busy main is a reason to wait, not permission
// to read the page. Never promote a string such as "loading", a busy
// sidebar, an account shell, or a consent dialog to this signal.
const publicMainPending=!cmd.type&&!cmd.developer&&!cmd.researchRead&&!webResults&&!youtubeResults&&
  unfamiliarPublicScope&&!dialogs.length&&autoRoot.matches('main[aria-busy=true],[role=main][aria-busy=true],article[aria-busy=true]')&&
  !autoRoot.closest(inactive)&&visible(autoRoot);
return {site:location.origin,...(publicMainPending?{pendingMainUrl:location.href}:{}),researchExcerpt:researchExcerpt.slice(0,8000),text:text.slice(0,5500),elements,publicLinks,publicLinksEligible,publicMediaLinksOnly,publicScopePending,pendingSearchUrl:publicScopePending?location.href:'',autoScope:!!autoRoot,sensitivePage,autoText:autoText.slice(0,2200),unfamiliarPublicScope,unfamiliarPublicRead,publicExcerpt:publicExcerpt.slice(0,2200)};
})()JS"+wide(instruction.dump(-1,' ',true))+L")";
}
bool publicMainStillLoading(const Str& encoded,const Str& origin,const Str& pageUrl){
    if(pageUrl.empty()||encoded.size()>131072||encoded.find(L"\"pendingMainUrl\"")==Str::npos)return false;
    const auto url=parse(pageUrl);if(!url||url->origin()!=origin)return false;
    const auto r=decode(utf8(encoded));
    auto flag=[&](const char* k,bool value){return r.contains(k)&&r[k].is_boolean()&&r[k].get<bool>()==value;};
    return r.is_object()&&field(r,"site")==origin&&field(r,"pendingMainUrl")==pageUrl&&
        flag("autoScope",true)&&flag("unfamiliarPublicScope",true)&&flag("sensitivePage",false);
}
// Dedicated public YouTube videos sort only. Never a general DOM command,
// never reads a form/input or arbitrary page text, and no API call.
Str youtubeVideoSortScript(const Str& channelVideosUrl,YoutubeVideoSort sort,bool select,const Str& signature,bool fixture){
    if(!youtubeVideosUrl(channelVideosUrl,fixture)||(select&&(signature.size()!=8||signature.find_first_not_of(L"0123456789abcdef")!=Str::npos)))return L"false";
    Json args={{"url",utf8(channelVideosUrl)},{"select",select},{"signature",utf8(signature)},{"sort",sort==YoutubeVideoSort::latest?"latest":sort==YoutubeVideoSort::oldest?"oldest":"popular"}};
    return LR"JS(((cmd)=>{
'use strict';
if(window!==window.top||location.href!==cmd.url)return false;
const blocked='[hidden],[inert],[aria-hidden=true],[data-private=true],form,[contenteditable],[role=dialog],ytd-popup-container,ytd-promoted-sparkles-web-renderer,ytd-ad-slot-renderer,ytd-promoted-video-renderer,[data-ad]';
if(document.querySelector('[data-private=true],input[type=password],input[autocomplete^="cc-"],input[autocomplete="one-time-code"]'))return false;
const hidden=e=>{
  if(e.closest(blocked))return true;
  let opacity=1;for(let n=e;n;n=n.parentElement){const s=getComputedStyle(n);opacity*=Number(s.opacity);if(n.hidden||s.display==='none'||s.visibility!=='visible'||opacity<=.12||s.contentVisibility==='hidden')return true;}
  return false;
};
const visible=e=>{
  if(!e||hidden(e))return false;
  const r=e.getBoundingClientRect();
  let l=Math.max(0,r.left),t=Math.max(0,r.top),ri=Math.min(innerWidth,r.right),b=Math.min(innerHeight,r.bottom);
  const root=getComputedStyle(document.documentElement);
  for(let n=e.parentElement;n;n=n.parentElement){
    if(n===document.documentElement||(n===document.body&&(document.scrollingElement===n||(root.overflowX==='visible'&&root.overflowY==='visible'))))continue;
    const st=getComputedStyle(n),box=n.getBoundingClientRect();
    if(/hidden|clip|auto|scroll|overlay/.test(st.overflowX)){l=Math.max(l,box.left+n.clientLeft);ri=Math.min(ri,box.left+n.clientLeft+n.clientWidth);}
    if(/hidden|clip|auto|scroll|overlay/.test(st.overflowY)){t=Math.max(t,box.top+n.clientTop);b=Math.min(b,box.top+n.clientTop+n.clientHeight);}
  }
  if(ri-l<2||b-t<2)return false;
  const hit=document.elementFromPoint((l+ri)/2,(t+b)/2);
  return !!hit&&(e.contains(hit)||hit.contains(e));
};
const label=e=>(e.innerText||e.getAttribute('aria-label')||'').replace(/\s+/gu,' ').trim();
const isPopular=s=>/^(Popular|Most popular|Популярные|По популярности)$/iu.test(s);
const isLatest=s=>/^(Latest|Recent|Recently uploaded|Новые|Последние)$/iu.test(s);
const isOldest=s=>/^(Oldest|Старые|Сначала старые)$/iu.test(s);
const matches=cmd.sort==='latest'?isLatest:cmd.sort==='oldest'?isOldest:cmd.sort==='popular'?isPopular:null;if(!matches)return false;
const grids=[...document.querySelectorAll('ytd-rich-grid-renderer,ytd-grid-renderer')].filter(e=>!hidden(e));
const choices=[];
for(const grid of grids){
  for(const tabs of grid.querySelectorAll('#header [role=tablist],chip-bar-view-model [role=tablist]')){
    if(hidden(tabs))continue;
    const chips=[...tabs.querySelectorAll('button[role=tab].ytChipShapeButtonReset[aria-selected]')].filter(e=>!hidden(e));
    const candidates=chips.filter(e=>matches(label(e))&&visible(e)&&!e.disabled&&e.getAttribute('aria-disabled')!=='true');
    if(candidates.length!==1||[isLatest,isPopular,isOldest].some(test=>chips.filter(e=>test(label(e))).length!==1))continue;
    choices.push({grid,chip:candidates[0],chips});
  }
}
if(choices.length!==1)return false;
const {grid,chip,chips}=choices[0];
const selected=chip.getAttribute('aria-selected')==='true';
if(chip.getAttribute('aria-selected')!=='true'&&chip.getAttribute('aria-selected')!=='false')return false;
if(chips.filter(e=>e.getAttribute('aria-selected')==='true').length!==1)return false;
const hash=s=>{let h=2166136261;for(let i=0;i<s.length;i++)h=Math.imul(h^s.charCodeAt(i),16777619);return (h>>>0).toString(16).padStart(8,'0');};
const treePath=e=>{const p=[];for(let n=e;n&&p.length<80;n=n.parentElement){let k=0;for(let a=n.previousElementSibling;a;a=a.previousElementSibling)++k;p.push(n.tagName+':'+k);}return p;};
const signature=hash(JSON.stringify([location.href,performance.timeOrigin,treePath(grid),treePath(chip),label(chip),chip.getAttribute('aria-selected')]));
if(cmd.select){
  if(selected||cmd.signature!==signature||!visible(chip))return false;
  chip.click();return true;
}
const organic=[...grid.querySelectorAll('ytd-rich-item-renderer,ytd-grid-video-renderer')].filter(e=>!e.closest('ytd-rich-section-renderer,ytd-reel-shelf-renderer,ytm-reel-shelf-renderer,ytd-ad-slot-renderer,ytd-promoted-video-renderer,[data-ad]'));
const watch=a=>{try{
  const u=new URL(a.href);if(u.origin!==location.origin||u.pathname!=='/watch'||u.hash||u.username||u.password||!/^\?v=[A-Za-z0-9_-]{11}$/.test(u.search))return '';
  return u.href;
}catch{return '';}};
const cards=[];
for(const card of organic.slice(0,8)){
  const anchors=[...card.querySelectorAll('a[href]')].filter(a=>!hidden(a));
  const ids=[...new Set(anchors.map(watch).filter(Boolean))];
  if(ids.length!==1){
    // Do not skip an ambiguous/unsupported first organic card and call the
    // second one most popular. Wait for the list to settle instead.
    if(cards.length===0)return {url:location.href,selected,pending:true,signature,gridSignature:'',firstVideo:'',firstTitle:''};
    break;
  }
  const href=ids[0];
  const titleAnchors=anchors.filter(a=>watch(a)===href&&visible(a));
  const priority=a=>a.closest('h3')||a.id==='video-title'||a.classList.contains('yt-lockup-metadata-view-model__title')||a.hasAttribute('title')?1:0;
  titleAnchors.sort((a,b)=>priority(b)-priority(a));
  let title='';
  for(const a of titleAnchors){
    const proposed=(a.getAttribute('title')||a.innerText||a.getAttribute('aria-label')||'').replace(/\s+/gu,' ').trim();
    if(proposed&&/\p{L}/u.test(proposed)&&proposed.length<=150){title=proposed;break;}
  }
  cards.push({href,title,visible:visible(card)&&titleAnchors.length>0});
}
const gridSignature=cards.length?hash(JSON.stringify(cards.map(c=>c.href))):'';
const pending=grid.hasAttribute('is-loading')||grid.getAttribute('aria-busy')==='true'||[...grid.querySelectorAll('[aria-busy=true],ytd-continuation-item-renderer tp-yt-paper-spinner[active]')].some(e=>visible(e))||!cards.length||!cards[0].visible||!cards[0].title;
return {url:location.href,selected,pending,signature,gridSignature,firstVideo:pending?'':cards[0].href,firstTitle:pending?'':cards[0].title};
})()JS"+wide(args.dump(-1,' ',true))+L")";
}

Str youtubePopularScript(const Str& channelVideosUrl,bool select,const Str& signature,bool fixture){
    return youtubeVideoSortScript(channelVideosUrl,YoutubeVideoSort::popular,select,signature,fixture);
}

// Direct user-only subscription operation. It neither reads nor exports an
// account identity; only the visibility of the native sign-in/owner controls.
Str youtubeInteractionScript(const Str& url,YoutubeInteraction operation,bool select,const Str& signature,bool fixture){
    if(!youtubeInteractionUrl(url,operation,fixture)||(select&&(signature.size()!=8||signature.find_first_not_of(L"0123456789abcdef")!=Str::npos)))return L"false";
    Json args={{"url",utf8(url)},{"select",select},{"signature",utf8(signature)},{"operation",operation==YoutubeInteraction::like?"like":operation==YoutubeInteraction::unlike?"unlike":operation==YoutubeInteraction::dislike?"dislike":operation==YoutubeInteraction::undislike?"undislike":"subscribe"}};
    return LR"JS(((cmd)=>{
'use strict';
if(window!==window.top||location.href!==cmd.url)return false;
const result=state=>({url:location.href,state,signature:''});
const blocked='[hidden],[inert],[aria-hidden=true],[data-private=true],form,[contenteditable],[role=dialog],ytd-popup-container,ytd-ad-slot-renderer,ytd-promoted-video-renderer,[data-ad]';
const visible=e=>{
  if(!e||e.closest(blocked))return false;
  const r=e.getBoundingClientRect();
  let l=Math.max(0,r.left),t=Math.max(0,r.top),ri=Math.min(innerWidth,r.right),b=Math.min(innerHeight,r.bottom),opacity=1;
  const root=getComputedStyle(document.documentElement);
  for(let n=e;n;n=n.parentElement){
    const st=getComputedStyle(n);opacity*=Number(st.opacity);
    if(n.hidden||st.display==='none'||st.visibility!=='visible'||opacity<=.12||st.contentVisibility==='hidden')return false;
    if(n===e||n===document.documentElement||(n===document.body&&(document.scrollingElement===n||(root.overflowX==='visible'&&root.overflowY==='visible'))))continue;
    const box=n.getBoundingClientRect();
    if(/hidden|clip|auto|scroll|overlay/.test(st.overflowX)){l=Math.max(l,box.left+n.clientLeft);ri=Math.min(ri,box.left+n.clientLeft+n.clientWidth);}
    if(/hidden|clip|auto|scroll|overlay/.test(st.overflowY)){t=Math.max(t,box.top+n.clientTop);b=Math.min(b,box.top+n.clientTop+n.clientHeight);}
  }
  if(ri-l<2||b-t<2)return false;
  const hit=document.elementFromPoint((l+ri)/2,(t+b)/2);
  return !!hit&&(e.contains(hit)||hit.contains(e));
};
const eligible=e=>visible(e)&&!e.disabled&&!e.closest('[aria-disabled=true]');
const norm=s=>(s||'').replace(/\s+/gu,' ').trim();
const label=e=>norm(e.innerText)||norm(e.getAttribute('aria-label'));
const mastheads=[...document.querySelectorAll('ytd-masthead')].filter(e=>!e.closest('[hidden],[aria-hidden=true]'));
const signIn=mastheads.flatMap(m=>[...m.querySelectorAll('#buttons a[href],#buttons button,yt-button-shape a[href],yt-button-shape button')]).filter(e=>eligible(e)&&/^(Sign in|Войти)$/iu.test(label(e)));
// Visible signed-out UI is decisive even if the site shell is ambiguous;
// do not initiate login or click Subscribe.
if(signIn.length>0)return cmd.select?false:result('sign_in_required');
if(mastheads.length!==1||document.querySelector('[data-private=true]'))return cmd.select?false:result('unavailable');
const masthead=mastheads[0];
const avatar=[...masthead.querySelectorAll('button#avatar-btn,#avatar-btn[role=button]')].filter(eligible);
// No positive signed-in UI, or ambiguous UI, means no account mutation.
if(avatar.length!==1||document.querySelector('input[type=password],input[autocomplete^="cc-"],input[autocomplete="one-time-code"]'))return cmd.select?false:result('unavailable');
const treePath=e=>{const p=[];for(let n=e;n&&p.length<80;n=n.parentElement){let k=0;for(let a=n.previousElementSibling;a;a=a.previousElementSibling)++k;p.push(n.tagName+':'+k);}return p;};
const hash=s=>{let h=2166136261;for(let i=0;i<s.length;i++)h=Math.imul(h^s.charCodeAt(i),16777619);return (h>>>0).toString(16).padStart(8,'0');};
if(cmd.operation!=='subscribe'){
  if(!['like','unlike','dislike','undislike'].includes(cmd.operation)||location.pathname!=='/watch')return cmd.select?false:result('unavailable');
  // Only the current watch video's native paired reaction controls. No
  // comments, recommendations, generic labels, or arbitrary event targets.
  const groups=[...document.querySelectorAll('ytd-watch-flexy #above-the-fold #actions segmented-like-dislike-button-view-model,ytd-watch-flexy #above-the-fold #actions ytd-segmented-like-dislike-button-renderer')].filter(e=>visible(e));
  if(groups.length!==1)return cmd.select?false:result('unavailable');
  const group=groups[0];
  const like=[...new Set(group.querySelectorAll('like-button-view-model button[aria-pressed],#like-button button[aria-pressed]'))].filter(eligible);
  const dislike=[...new Set(group.querySelectorAll('dislike-button-view-model button[aria-pressed],#dislike-button button[aria-pressed]'))].filter(eligible);
  if(like.length!==1||dislike.length!==1||like[0]===dislike[0])return cmd.select?false:result('unavailable');
  const l=like[0].getAttribute('aria-pressed'),d=dislike[0].getAttribute('aria-pressed');
  if(!['true','false'].includes(l)||!['true','false'].includes(d)||(l==='true'&&d==='true'))return cmd.select?false:result('unavailable');
  const target=cmd.operation==='like'||cmd.operation==='unlike'?like[0]:dislike[0];
  const desired=cmd.operation==='like'||cmd.operation==='dislike';
  const active=target.getAttribute('aria-pressed')==='true';
  if(active===desired)return cmd.select?false:result('desired');
  const signature=hash(JSON.stringify([location.href,performance.timeOrigin,cmd.operation,treePath(group),treePath(target),l,d]));
  if(cmd.select){
    if(signature!==cmd.signature||!eligible(target))return false;
    target.click();return true;
  }
  return {url:location.href,state:'available',signature};
}
const path=location.pathname,watch=path==='/watch';
const scope=watch?'ytd-watch-flexy #above-the-fold #owner,ytd-watch-flexy #above-the-fold ytd-video-owner-renderer':
  'ytd-browse[page-subtype=channels] #channel-header-container,ytd-browse[page-subtype=channels] yt-page-header-renderer,ytd-browse[page-subtype=channels] ytd-c4-tabbed-header-renderer';
const scopes=[...document.querySelectorAll(scope)];
const nodes=new Set();
for(const root of scopes)for(const e of root.querySelectorAll('ytd-subscribe-button-renderer button,yt-subscribe-button-view-model button,#subscribe-button button')){
  if(eligible(e)&&!e.closest('ytd-comments,ytd-rich-grid-renderer,ytd-grid-renderer,ytd-video-renderer,ytd-compact-video-renderer'))nodes.add(e);
}
const candidates=[...nodes].filter(e=>/^(Subscribe|Подписаться|Subscribed|Вы подписаны|Подписка оформлена)$/iu.test(label(e)));
if(candidates.length!==1)return cmd.select?false:result('unavailable');
const button=candidates[0],text=label(button),subscribed=/^(Subscribed|Вы подписаны|Подписка оформлена)$/iu.test(text);
if(subscribed)return cmd.select?false:result('subscribed');
// Exact absent subscription label, not a bell, unsubscribe or site form.
if(!/^(Subscribe|Подписаться)$/iu.test(text))return cmd.select?false:result('unavailable');
const signature=hash(JSON.stringify([location.href,performance.timeOrigin,treePath(button),text,button.getAttribute('aria-pressed')]));
if(cmd.select){
  if(signature!==cmd.signature||!eligible(button))return false;
  button.click();return true;
}
return {url:location.href,state:'available',signature};
})()JS"+wide(args.dump(-1,' ',true))+L")";
}

Str youtubeSubscriptionScript(const Str& url,bool select,const Str& signature,bool fixture){
    return youtubeInteractionScript(url,YoutubeInteraction::subscribe,select,signature,fixture);
}

// Local-only, exact user semantic command. Unlike pageScript this never builds
// a context for the provider. It returns a target URL or opaque state/bindings.
Str localSemanticScript(const Str& url,LocalSemanticAction operation,const Str& label,bool select,const Str& signature,bool fixture){
    auto u=parse(url);
    if(!u||url.size()>2048||(u->scheme!=L"https"&&!(fixture&&u->scheme==L"http"&&u->host==L"127.0.0.1"&&!u->port.empty()))||
       label.size()>96||(select&&(signature.size()!=8||signature.find_first_not_of(L"0123456789abcdef")!=Str::npos)))return L"false";
    const char* op=nullptr;
    switch(operation){
        case LocalSemanticAction::section:op="section";break;
        case LocalSemanticAction::link:op="link";break;
        case LocalSemanticAction::expand:op="expand";break;
        case LocalSemanticAction::collapse:op="collapse";break;
        case LocalSemanticAction::heading:op="heading";break;
        case LocalSemanticAction::play:op="play";break;
        case LocalSemanticAction::pause:op="pause";break;
        case LocalSemanticAction::like:op="like";break;
        case LocalSemanticAction::unlike:op="unlike";break;
    }
    if(!op)return L"false";
    Json args={{"url",utf8(url)},{"operation",op},
               {"label",utf8(label)},{"select",select},{"signature",utf8(signature)}};
    return LR"JS(((cmd)=>{
'use strict';
if(window!==window.top||location.href!==cmd.url)return false;
const deny=(state='unavailable')=>cmd.select?false:{url:location.href,state,signature:'',target:'',identity:''};
const blocked='[hidden],[inert],[aria-hidden=true],[aria-disabled=true],[contenteditable],[data-private=true],form,[role=dialog],dialog,[role=menu],[role=menuitem],[role=listbox],[role=option],[id*=comment],[class*=comment],[data-ad]';
const risk=/(?:^|[\W_])(?:api|action|actions|toggle|follow|subscribe|post|publish|send|write|update|activate|login|logout|sign[-_]?in|sign[-_]?out|signoff|auth|oauth|password|credential|profile|account|api[-_]?key|token|secret|wallet|payment|checkout|billing|purchase|buy|order|delete|remove|unsubscribe|redirect|download|upload|transfer|confirm|verify|edit|settings|admin|checkout|cancel)(?:$|[\W_])|парол|оплат|плат[её]ж|купить|удален|удалить|выход|настройк|подтверд|перевод средств|аккаунт|профиль|авторизац/iu;
const protectedField=e=>e.matches('input[type=password],input[autocomplete^=cc-],input[autocomplete=username],input[autocomplete=current-password],input[autocomplete=new-password],input[autocomplete=one-time-code]')||(/^(email|tel|username)$/i.test(e.autocomplete||'')&&(!!e.value?.length||!actuallyHidden(e)))||
  /password|passcode|access[_ -]?token|refresh[_ -]?token|api[_ -]?key|card[_ -]?number|cvv|cvc|one[_ -]?time[_ -]?code|парол/i.test([e.name,e.id,e.placeholder,e.getAttribute('aria-label')].join(' '));
const actuallyHidden=e=>{
  for(let n=e;n;n=n.parentElement){const s=getComputedStyle(n);if(n.hidden||s.display==='none'||s.visibility==='hidden'||s.contentVisibility==='hidden')return true;}
  const r=e.getBoundingClientRect();return (r.width<1||r.height<1)&&!e.getClientRects().length;
};
if(document.querySelector('[data-private=true]')||Array.from(document.querySelectorAll('input,textarea')).some(e=>protectedField(e)&&(!actuallyHidden(e)||!!e.value?.length)))return deny();
const visible=e=>{
  if(!e||e.closest(blocked))return false;
  const r=e.getBoundingClientRect();let l=Math.max(0,r.left),t=Math.max(0,r.top),ri=Math.min(innerWidth,r.right),b=Math.min(innerHeight,r.bottom),opacity=1;
  const root=getComputedStyle(document.documentElement);
  for(let n=e;n;n=n.parentElement){
    const st=getComputedStyle(n);opacity*=Number(st.opacity);
    if(n.hidden||st.display==='none'||st.visibility!=='visible'||opacity<=.12||st.contentVisibility==='hidden')return false;
    if(n===e||n===document.documentElement||(n===document.body&&(document.scrollingElement===n||(root.overflowX==='visible'&&root.overflowY==='visible'))))continue;
    const box=n.getBoundingClientRect();
    if(/hidden|clip|auto|scroll|overlay/.test(st.overflowX)){l=Math.max(l,box.left+n.clientLeft);ri=Math.min(ri,box.left+n.clientLeft+n.clientWidth);}
    if(/hidden|clip|auto|scroll|overlay/.test(st.overflowY)){t=Math.max(t,box.top+n.clientTop);b=Math.min(b,box.top+n.clientTop+n.clientHeight);}
  }
  if(ri-l<2||b-t<2)return false;
  const hit=document.elementFromPoint((l+ri)/2,(t+b)/2);
  return !!hit&&(e===hit||e.contains(hit));
};
if(Array.from(document.querySelectorAll('dialog[open],[aria-modal=true]')).some(e=>!actuallyHidden(e)))return deny();
const norm=s=>(s||'').replace(/[\u0000-\u001f\u007f\u202a-\u202e\u2066-\u2069\s]+/gu,' ').trim().toLowerCase().replace(/ё/g,'е');
)JS" LR"JS(// On a local control, use bounded, non-private *rendered* label text.
// In particular aria-labelledby must not turn hidden unrelated prose into
// the apparent title of a control or an authority to navigate.
const renderedText=e=>{
  if(!e||e.closest(blocked)||actuallyHidden(e))return '';
  const walk=document.createTreeWalker(e,NodeFilter.SHOW_TEXT);let pieces=[],n,visited=0,len=0;
  while((n=walk.nextNode())){
    if(++visited>120)return '';
    const p=n.parentElement;if(!p||p.closest(blocked+',script,style,noscript,template,svg,input,textarea,select')||actuallyHidden(p))continue;
    let opacity=1;for(let a=p;a;a=a.parentElement){opacity*=Number(getComputedStyle(a).opacity);if(opacity<=.12)break;}if(opacity<=.12)continue;
    const v=n.nodeValue||'';if((len+=v.length)>220)return '';pieces.push(v);
  }return norm(pieces.join(' '));
};
const names=e=>{
  const ids=(e.getAttribute('aria-labelledby')||'').trim().split(/\s+/).filter(Boolean);
  const labelled=ids.length&&ids.length<=3?ids.map(id=>{
    const ref=document.getElementById(id);return ref&&visible(ref)?renderedText(ref):'';
  }).join(' '):'';
  const icons=[...e.querySelectorAll('svg,img[alt]')].filter(n=>!n.closest(blocked)&&!actuallyHidden(n));
  // An icon title belongs to its own single graphic control, not arbitrary
  // <title> descendants or an aria-hidden decorative icon.
  let icon='';if(icons.length===1){const n=icons[0];icon=n.getAttribute('aria-label')||
    (n.tagName.toLowerCase()==='img'?n.getAttribute('alt'):n.querySelector(':scope > title')?.textContent)||'';}
  return [...new Set([norm(labelled),norm(e.getAttribute('aria-label')),renderedText(e),norm(e.getAttribute('title')),norm(icon)].filter(s=>s&&s.length<=96))];
};
const tree=e=>{const path=[];for(let n=e;n&&path.length<80;n=n.parentElement){let k=0;for(let p=n.previousElementSibling;p;p=p.previousElementSibling)++k;path.push(n.tagName+':'+k);}return path;};
const hash=x=>{const s=JSON.stringify(x);let h=2166136261;for(let i=0;i<s.length;i++)h=Math.imul(h^s.charCodeAt(i),16777619);return(h>>>0).toString(16).padStart(8,'0');};
const base=[location.href,performance.timeOrigin];
const eligible=e=>visible(e)&&!e.disabled&&!e.hasAttribute('formaction')&&!e.hasAttribute('download')&&!e.closest(blocked);
const result=(state,signature,target,identity)=>({url:location.href,state,signature,target,identity});
const reply=(identity,state,stamp,target='')=>result(state,hash([...base,cmd.operation,cmd.label,identity,state,stamp,target]),target,identity);
const structuralRisk=e=>{
  for(let n=e;n&&n!==document.body;n=n.parentElement){
    if(risk.test([n.id,n.getAttribute('data-testid'),n.getAttribute('aria-label')].join(' ')))return true;
  }
  return false;
};
const sectionNames={
 collection:['collection','my collection','коллекция','моя коллекция','library','my library','медиатека','моя медиатека'],
 library:['library','my library','медиатека','моя медиатека','библиотека','моя библиотека','collection','коллекция','моя коллекция'],
 playlists:['playlists','my playlists','плейлисты','мои плейлисты'],
 favorites:['favorites','favourites','my favorites','my favourites','избранное','моё избранное','мое избранное','любимые треки'],
 menu:['menu','меню'],catalog:['catalog','catalogue','каталог'],cart:['cart','basket','shopping cart','корзина'],home:['home','главная','главная страница'],sections:['sections','разделы']
};
)JS" LR"JS(if(cmd.operation==='heading'){
  // A document scroll is not a DOM click or navigation. Search only
  // rendered, readable headings in the actual document body. Never reveal
  // hidden details, private views, inactive pages, or overlaid controls.
  const intended=norm(cmd.label);if(!intended||risk.test(intended))return deny();
  const all=[...document.querySelectorAll('main :is(h1,h2,h3,h4,h5,h6,[role=heading]),article :is(h1,h2,h3,h4,h5,h6,[role=heading]),[role=main] :is(h1,h2,h3,h4,h5,h6,[role=heading])')];
  if(all.length>1000)return deny();
  const seekable=e=>{
    if(e.closest(blocked+',details:not([open]),aside,footer,nav,[role=navigation]')||structuralRisk(e))return false;
    const r=e.getBoundingClientRect();if(r.width<3||r.height<3||r.right<1||r.left>innerWidth-1)return false;
    let opacity=1;
    for(let n=e;n;n=n.parentElement){
      const s=getComputedStyle(n);opacity*=Number(s.opacity);
      if(n.hidden||s.display==='none'||s.visibility!=='visible'||s.contentVisibility==='hidden'||opacity<=.12)return false;
      if(n!==e&&n!==document.body&&n!==document.documentElement){
        const box=n.getBoundingClientRect();
        if(/^(?:hidden|clip)$/.test(s.overflowY)&&(r.bottom<=box.top||r.top>=box.bottom))return false;
        if(/^(?:hidden|clip)$/.test(s.overflowX)&&(r.right<=box.left||r.left>=box.right))return false;
      }
    }
    // An on-screen heading obscured by another control is not a target.
    // Off-viewport candidates can be brought on screen and verified.
    return r.top>=innerHeight||r.bottom<=0||visible(e);
  };
  const heads=all.filter(e=>seekable(e)&&renderedText(e)===intended);
  if(heads.length!==1)return deny();
  const head=heads[0],r=head.getBoundingClientRect(),identity=hash([...base,tree(head),intended]);
  const enough=Math.min(r.height,32);const readable=visible(head)&&Math.min(innerHeight,r.bottom)-Math.max(0,r.top)>=enough;
  const state=readable?'desired':'available',page=reply(identity,state,'heading');
  if(cmd.select){
    if(state!=='available'||cmd.signature!==page.signature||!seekable(head))return false;
    head.scrollIntoView({behavior:'instant',block:'center',inline:'nearest'});return true;
  }return page;
}
if(cmd.operation==='expand'||cmd.operation==='collapse'){
  // Manipulate only the browser's built-in disclosure state. Never dispatch
  // a click on an arbitrary page-provided button with a plausible label.
  const intended=norm(cmd.label);if(!intended||risk.test(intended))return deny();
  const all=[...document.querySelectorAll('details > summary:first-of-type')];if(all.length>1200)return deny();
  const matches=all.filter(e=>eligible(e)&&!structuralRisk(e)&&names(e)[0]===intended);
  if(matches.length!==1)return deny();
  const summary=matches[0],details=summary.parentElement;
  if(!(details instanceof HTMLDetailsElement)||[...details.children].find(n=>n.tagName==='SUMMARY')!==summary)return deny();
  const identity=hash([...base,tree(details),tree(summary),intended]),want=cmd.operation==='expand';
  const state=details.open===want?'desired':'available',page=reply(identity,state,'native-details');
  if(cmd.select){
    if(state!=='available'||cmd.signature!==page.signature||!eligible(summary))return false;
    details.open=want;return details.open===want;
  }return page;
}
if(cmd.operation==='section'||cmd.operation==='link'){
  if(cmd.select)return false; // caller performs verified direct navigation only
  const intended=cmd.operation==='section'?sectionNames[cmd.label]||[norm(cmd.label)]:[norm(cmd.label)];
  if(intended.some(s=>!s||risk.test(s)))return deny();
  const links=Array.from(document.querySelectorAll('a[href]'));if(links.length>2500)return deny();
  const navLike=e=>!!e.closest('nav,[role=navigation],[role=tablist]')||
    Array.from((function*(n){for(;n&&n!==document.body;n=n.parentElement)yield n;})(e.parentElement)).some(n=>
      /(?:nav(?:bar|igation|rail|menu)|side(?:bar|rail)|tabbar)/i.test([n.id,n.getAttribute('class'),n.getAttribute('data-testid')].join(' ')));
  const matching=links.filter(e=>(cmd.operation==='link'||navLike(e))&&eligible(e)&&intended.includes(names(e)[0]));
  if(!matching.length||matching.length>32)return deny();
  // A repeated navigation header/footer can legitimately expose the same
  // URL. Different destinations or unsafe copies remain ambiguous.
  if(matching.some(a=>structuralRisk(a)||a.hasAttribute('onclick')||a.hasAttribute('onmousedown')||
    a.rel.split(/\s+/).includes('external')||a.target==='_blank'||(a.getAttribute('role')&&!['link','tab'].includes(a.getAttribute('role')))))return deny();
  const addresses=new Set(matching.map(a=>a.href));if(addresses.size!==1)return deny();
  let u;try{u=new URL(matching[0].href);}catch{return deny();}
  // Only a direct same-origin document route. Reject encoded path tricks,
  // arbitrary parameters, fragments, and mutating endpoint names.
  const path=u.pathname.replace(/[.]html?$/i,'');
  if(u.origin!==location.origin||u.username||u.password||u.search||u.hash||u.pathname.length>190||
     !/^[/][A-Za-z0-9/_-]*$/.test(path)||path.includes('//')||(path!==u.pathname&&path.endsWith('/'))||risk.test(path))return deny();
  const identity=hash([...base,cmd.label,u.href]);
  return reply(identity,location.href===u.href?'desired':'available','section',u.href);
}
)JS" LR"JS(
// Recognize a current player by its actual semantic group and transport
// control, never by pixel position, color, a lookalike icon or a random card.
const play=/^(?:play|play audio|play video|play track|play current track|resume|resume playback|воспроизвести|воспроизвести трек|воспроизвести видео|слушать|продолжить воспроизведение|запустить воспроизведение)$/iu;
const pause=/^(?:pause|pause playback|pause track|pause video|пауза|приостановить|приостановить воспроизведение)$/iu;
const on=/^(?:liked|remove like|unlike|remove from favorites|remove from favourites|снять лайк|убрать лайк|лайк поставлен|убрать из любимого|убрать из любимых|убрать из избранного)$/iu;
const off=/^(?:like|like this|like track|like song|like video|add to favorites|add to favourites|нравится|мне нравится|поставить лайк|лайк|добавить в любимое|добавить в любимые|добавить в избранное)$/iu;
const explicitOff=/^(?:add to favorites|add to favourites|поставить лайк|добавить в любимое|добавить в любимые|добавить в избранное)$/iu;
const buttonLike=e=>e.matches('button,[role=button]')&&!(e instanceof HTMLAnchorElement)&&eligible(e)&&!structuralRisk(e.parentElement);
const playerLike=e=>{
  if(!e||e===document.body||e===document.documentElement||e.closest(blocked))return false;
  let named=norm(e.getAttribute('aria-label'));
  if(risk.test(named))return false;
  return /^(?:current player|media player|audio player|video player|playback|now playing|player|плеер|проигрыватель|воспроизведение|сейчас играет)$/iu.test(named)||
    /player[-_]?bar|(?:^|[\s_-])(?:audio|video|media)[-_]?player|now[-_]?playing|playback[-_]?controls|(?:^|[\s_-])player(?:$|[\s_-])/i.test([e.id,e.getAttribute('class'),e.getAttribute('data-testid')].join(' '));
};
const allControls=[...document.querySelectorAll('button,[role=button]')];if(allControls.length>2500)return deny();
const controlName=(e,positive,negative)=>{
  const ns=names(e);if(ns.some(v=>risk.test(v)&&!positive.test(v)&&!negative.test(v)))return '';
  const pos=ns.filter(v=>positive.test(v)),neg=ns.filter(v=>negative.test(v));
  // Inconsistent accessible and tooltip states are ambiguous.
  return pos.length&&neg.length?'':pos.length?'positive':neg.length?'negative':'';
};
const groups=[];
for(const e of allControls){
  if(!buttonLike(e)||!controlName(e,play,pause))continue;
  let group=e.parentElement;
  while(group&&!playerLike(group))group=group.parentElement;
  if(group)groups.push({group,e});
}
if(groups.length>1)return deny(); // ambiguous current player/control
const mediaNodes=[...document.querySelectorAll('audio,video')];
const stableMedia=e=>{
  // Blob URLs may be reused across SPA track changes. Use an explicit
  // now-playing item ID/link when possible; only a non-blob source is
  // sufficient by itself. Read locally, return only an opaque hash.
  let source=e.currentSrc||e.src||'';
  if(!source||/^(?:blob|data|javascript):/i.test(source))return '';
  return hash(source);
};
const playingItem=group=>{
  const items=[...group.querySelectorAll('[data-track-id],[data-song-id],[data-media-id],[data-video-id],a[href]')].filter(e=>!e.closest(blocked)&&!actuallyHidden(e));
  if(items.length>100)return '';
  const ids=new Set(),paths=new Set();
  for(const e of items){
    if(!visible(e)&&e.getAttribute('aria-current')!=='true')continue;
    for(const k of ['data-track-id','data-song-id','data-media-id','data-video-id']){
      const v=e.getAttribute(k);if(v&&/^[A-Za-z0-9_-]{1,96}$/.test(v))ids.add(v);
    }
    if(e instanceof HTMLAnchorElement){try{
      const u=new URL(e.href);
      if(u.origin===location.origin&&!u.username&&!u.password&&!u.search&&!u.hash&&/^[/][A-Za-z0-9/_-]{1,190}$/.test(u.pathname)&&
          /[/](?:track|song|media|video|episode)s?[/][A-Za-z0-9_-]+(?:[/]|$)/i.test(u.pathname)&&!risk.test(u.pathname))paths.add(u.pathname);
    }catch{}}
  }
  if(ids.size>1||paths.size>1)return '';
  if(ids.size||paths.size)return hash([[...ids],[...paths]]);
  const local=mediaNodes.filter(e=>group.contains(e)&&!e.closest(blocked)).map(stableMedia).filter(Boolean);
  if(local.length===1)return local[0];
  // A separate single native media element is common in a bottom player.
  const known=mediaNodes.filter(e=>visible(e)&&!e.paused&&!e.ended).map(stableMedia).filter(Boolean);
  return known.length===1?known[0]:'';
};
const wantsPlayback=cmd.operation==='play'||cmd.operation==='pause';
if(!groups.length){
  // Native HTML media with browser controls. No source lookup or synthetic
  // media injection. Require one visible already-selected media object.
  if(!wantsPlayback)return deny();
  const candidates=mediaNodes.filter(e=>visible(e)&&e.controls&&stableMedia(e));
  if(candidates.length!==1)return deny();
  const m=candidates[0],identity=hash([...base,tree(m),stableMedia(m)]),playing=!m.paused&&!m.ended;
  const state=playing===(cmd.operation==='play')?'desired':'available',page=reply(identity,state,'native');
  if(cmd.select){
    if(state==='desired'||cmd.signature!==page.signature||!visible(m))return false;
    if(cmd.operation==='play'){try{const pending=m.play();pending?.catch(()=>{});}catch{return false;}}
    else m.pause();
    return true;
  }return page;
}
const {group,e:transport}=groups[0];
const item=playingItem(group);if(!item)return deny();
const playing=controlName(transport,play,pause)==='negative';
const groupStamp=[tree(group),item],controls=allControls.filter(e=>group.contains(e)&&buttonLike(e));
if(wantsPlayback){
  const identity=hash([...base,groupStamp,tree(transport)]),state=playing===(cmd.operation==='play')?'desired':'available';
  const page=reply(identity,state,['transport',playing]);
  if(cmd.select){if(state==='desired'||cmd.signature!==page.signature||!buttonLike(transport))return false;transport.click();return true;}
  return page;
}
if(!['like','unlike'].includes(cmd.operation))return deny();
const reaction=controls.filter(e=>controlName(e,off,on));if(reaction.length!==1)return deny();
const button=reaction[0],known=controlName(button,off,on),pressed=button.getAttribute('aria-pressed');
let active;
if(pressed==='true'||pressed==='false'){
  active=pressed==='true';
  if((known==='negative'&&!active)||(names(button).some(x=>explicitOff.test(x))&&active))return deny();
}else if(pressed!==null)return deny();
else if(known==='negative')active=true;
else if(names(button).some(x=>explicitOff.test(x)))active=false;
else return deny(); // plain Like with no state cannot safely be toggled
const identity=hash([...base,groupStamp,tree(button)]),state=active===(cmd.operation==='like')?'desired':'available';
const page=reply(identity,state,['reaction',active,known]);
if(cmd.select){if(state==='desired'||cmd.signature!==page.signature||!buttonLike(button))return false;button.click();return true;}
return page;
})()JS"+wide(args.dump(-1,' ',true))+L")";
}

}
