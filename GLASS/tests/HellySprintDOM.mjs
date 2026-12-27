// Real renderer + production extract/decode + actual serialization; never sends a request to a model.
// Node 22+ with built-in WebSocket. Isolated profile, blank start, loopback CDP,
// HTTP(S) requests always fulfilled locally, deny-all DNS, dead loopback proxy.
// This is not the browser's Win32 panel/task loop nor a live source-availability check.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import {once} from 'node:events';
import {spawn,spawnSync} from 'node:child_process';
import {setTimeout as sleep} from 'node:timers/promises';

const helper=process.argv[2];
const PF=process.env.ProgramFiles || '', PF86=process.env['ProgramFiles(x86)'] || '';
const edge=[process.env.FERARI_QA_CHROMIUM,
  path.join(PF86,'Microsoft/Edge/Application/msedge.exe'),path.join(PF,'Microsoft/Edge/Application/msedge.exe'),
  path.join(PF,'Google/Chrome/Application/chrome.exe')].find(x=>x&&fs.existsSync(x));
if(!edge||!helper||!fs.existsSync(helper))throw Error('Need build adapter and installed Edge/Chrome; optionally set FERARI_QA_CHROMIUM.');
const scratch=fs.mkdtempSync(path.join(os.tmpdir(),'Glass-QA-Headless-'));
const marker=path.join(scratch,'.owned-fixture');fs.writeFileSync(marker,'transient');
const rooms={museum:'https://museum.example.org/lighting',lab:'https://materials.example.net/lamp-notes',
  private:'https://archive.example.com/members-only',noMeta:'https://archive.example.com/untitled',
  consent:'https://archive.example.com/choice',protected:'https://fieldnotes.example.org/authorization',
  player:'https://listening.example.net/gallery-walk'};
const css='<style>html,body{margin:0}body{font:16px/1.4 Arial;padding:16px}main,article{display:block;max-width:650px}dt,dd{display:block}</style>';
const article=(u,head,content,meta=true)=>'<!doctype html><html><head><meta charset=utf-8><title>'+head+'</title>'+
  (meta?'<link rel=canonical href="'+u+'"><meta name=description content="Public notes for visitors.">':'')+css+
  '</head><body><main><article><h1>'+head+'</h1>'+content+'</article></main></body></html>';
const pub1='Museum inventory records describe seven carved opal lanterns in the north gallery.';
const below='MUSEUM_AFTER_FOLD: each lantern uses a numbered brass wick.';
const dlFact='GLAZE_CYCLE_730';
const source2='LAB_GAUGE_154: the wax samples were weighed twice using the same gauge.';
const playback='<section role="region" aria-label="Audio player"><a data-track-id="amber" aria-current="true" href="/episode/amber">Amber glass walk</a>'+
  '<button id="transport" aria-label="Play" onclick="this.setAttribute(\'aria-label\',\'Pause\');this.textContent=\'Pause\';window.startCount++">Play</button>'+
  '<button id="heart" aria-label="Like" aria-pressed="false" onclick="this.setAttribute(\'aria-pressed\',String(this.getAttribute(\'aria-pressed\')!==\'true\'));window.heartCount++">Like</button></section>'+
  '<script>window.heartCount=0;window.startCount=0</script>';
const collectionSearch='https://www.google.com/search?q=show+Northstar';
const collectionUrl='https://www.youtube.com/playlist?list=PL0123456789abcdefghijklmnopqrstuv';
const otherCollection='https://www.youtube.com/playlist?list=PLabcdefghijklmnopqrstuv0123456789';
const collectionPage='<!DOCTYPE html><html><head>'+css+'</head><body><main id=search>'+
  '<a href="https://www.youtube.com/watch?v=ABCDEFGHIJK"><h3>Northstar episode</h3></a>'+
  '<div style="height:150vh"></div>'+
  '<a hidden href="'+otherCollection+'"><h3>Northstar hidden</h3></a>'+
  '<div data-ad><a href="'+otherCollection+'"><h3>Northstar ad</h3></a></div>'+
  '<a href="https://www.youtube.com/playlist?list=WL"><h3>Northstar private</h3></a>'+
  '<a href="'+collectionUrl+'&amp;index=1"><h3>Northstar decorated</h3></a>'+
  '<a href="'+collectionUrl+'"><h3>Northstar complete series</h3></a>'+
  '<a href="'+otherCollection+'"><h3>Northstar other compilation</h3></a></main></body></html>';
const pages=new Map([
  [collectionSearch,collectionPage],
  [rooms.player,article(rooms.player,'Gallery walk',playback)],
  [rooms.museum,article(rooms.museum,'North gallery lanterns',
    '<p>'+pub1+'</p><p><a href="'+rooms.lab+'">Laboratory notes</a></p>'+
    '<p hidden>HIDDEN_BANNER_177</p><aside><p>SIDEBAR_PRIVATE_180</p></aside>'+
    '<div aria-hidden=true><p>ARIA_IGNORED_9</p></div><div style="height:160vh"></div>'+
    '<p>'+below+'</p><dl><dt>Firing cycle</dt><dd>'+dlFact+'</dd></dl>'+
    '<table><tr><th>Specimen</th><th>Glaze</th></tr><tr><td>Sample 17</td><td>CERULEAN_GLAZE</td></tr></table>')],
  [rooms.lab,article(rooms.lab,'Laboratory field notes',
    '<section id=late aria-busy=true>Loading specimen data</section><script>window.finishFixtureHydration=()=>{let q=document.getElementById("late");q.removeAttribute("aria-busy");q.innerHTML="<p>'+source2+'</p>"}</script>')],
  [rooms.private,article(rooms.private,'Collection workspace',
    '<form data-private=true><p>PROTECTED_CATALOG_44</p><input type=password value="PRIVATE_INPUT_FIXTURE"></form><p>MEMBER_NOTES_CANARY</p>')],
  [rooms.noMeta,article(rooms.noMeta,'Unclassified page','<p>UNCLASSIFIED_CONTENT_CANARY: no canonical public publication evidence.</p>',false)],
  [rooms.consent,article(rooms.consent,'Survey notebook',
    '<p>CONSENT_GATE_87: observation behind a consent-only dialog.</p><section role=dialog aria-modal=true style="position:fixed;inset:0;background:white"><h2>Privacy and cookies</h2><button onclick="window.fixtureAccepted=true">Accept all</button></section>')],
  [rooms.protected,article(rooms.protected,'Reading log',
    '<p>FORM_PAGE_PRIVATE_CANARY</p><label>Sign in <input type=password value=""></label>')]
]);
function native(op,url,mode,body){
  const p=spawnSync(helper,[op,url,mode],{input:body,encoding:'utf8',windowsHide:true,timeout:10000,maxBuffer:2*1024*1024});
  if(p.error||p.status!==0)throw Error('Native adapter failed: '+(p.error||p.stderr||p.status));return p.stdout;
}
let total=0,failed=0,runError=false;
function check(name,verdict){++total;if(!verdict)++failed;console.log((verdict?'PASS ':'FAIL ')+'dom.'+name);}
let proc,ended,ws,cmd,noUnexpectedNetwork=true;
const run=async()=>{
  proc=spawn(edge,['--headless=new','--no-first-run','--no-default-browser-check','--disable-extensions','--disable-sync',
    '--disable-default-apps','--disable-component-update','--disable-background-networking','--disable-domain-reliability',
    '--disable-breakpad','--disable-client-side-phishing-detection','--disable-gpu','--no-pings',
    '--host-resolver-rules=MAP * ~NOTFOUND','--proxy-server=http://127.0.0.1:9',
    '--remote-debugging-address=127.0.0.1','--remote-debugging-port=0','--window-size=810,640',
    '--user-data-dir='+scratch,'about:blank'],{stdio:'ignore',windowsHide:true});
  ended=once(proc,'exit');ended.catch(()=>{});
  const active=path.join(scratch,'DevToolsActivePort');
  let port=0;
  for(let i=0;i<160&&!port;i++){if(proc.exitCode!==null)throw Error('Headless browser failed to start: '+proc.exitCode);
      if(fs.existsSync(active))port=Number(fs.readFileSync(active,'utf8').split(/\r?\n/)[0]);if(!port)await sleep(80);}
  if(!port)throw Error('No loopback renderer endpoint');
  const targets=await (await fetch('http://127.0.0.1:'+port+'/json/list',{signal:AbortSignal.timeout(5000)})).json();
  const target=targets.find(t=>t.type==='page'&&t.url==='about:blank'); if(!target)throw Error('Blank fixture page missing');
  const endpoint=new URL(target.webSocketDebuggerUrl);
  if(endpoint.hostname!=='127.0.0.1'||Number(endpoint.port)!==port)throw Error('Non-local fixture endpoint');
  ws=new WebSocket(endpoint); await new Promise((res,rej)=>{ws.addEventListener('open',res,{once:true});ws.addEventListener('error',rej,{once:true});});
  let seq=0;const pending=new Map();
  cmd=(method,params={})=>new Promise((res,rej)=>{
    const id=++seq;const timer=setTimeout(()=>{pending.delete(id);rej(Error('Renderer timed out: '+method));},8000);
    pending.set(id,{res,rej,timer});ws.send(JSON.stringify({id,method,params}));
  });
  ws.addEventListener('message',e=>{
    const m=JSON.parse(e.data);
    if(m.id&&pending.has(m.id)){const p=pending.get(m.id);pending.delete(m.id);clearTimeout(p.timer);if(m.error)p.rej(Error(m.error.message));else p.res(m.result);return;}
    if(m.method==='Fetch.requestPaused'){
      const p=m.params, html=p.resourceType==='Document'&&p.request.method==='GET'?pages.get(p.request.url):null;
      if(!html&&p.resourceType==='Document')noUnexpectedNetwork=false;
      cmd('Fetch.fulfillRequest',{requestId:p.requestId,responseCode:html?200:404,
        responseHeaders:[{name:'Content-Type',value:'text/html; charset=UTF-8'},{name:'Cache-Control',value:'no-store'}],
        body:Buffer.from(html||'absent fixture resource').toString('base64')}).catch(()=>{});
    }
  });
  await cmd('Fetch.enable',{patterns:[{urlPattern:'*',requestStage:'Request'}]}); await cmd('Page.enable');
  const evaluate=async expr=>{
    const r=await cmd('Runtime.evaluate',{expression:expr,returnByValue:true,awaitPromise:true});
    if(r.exceptionDetails)throw Error('Fixture JS error: '+(r.exceptionDetails.exception?.description||r.exceptionDetails.text));return r.result.value;
  };
  const go=async url=>{
    const n=await cmd('Page.navigate',{url});if(n.errorText)throw Error(n.errorText);
    for(let i=0;i<90;i++){
      if(await evaluate('location.href==='+JSON.stringify(url)+'&&document.readyState==="complete"&&!!document.querySelector("main")'))return;
      await sleep(50);
    }throw Error('Navigation timed out: '+url);
  };
  const snapshot=async(url,mode='research')=>{
    const raw=await evaluate(native('--page-script',url,mode));
    const filtered=JSON.parse(native('--decode',url,mode,JSON.stringify(raw)));
    return {raw,payload:JSON.stringify(filtered)};
  };
  await go(collectionSearch);
  const collectionRaw=await evaluate(native('--page-script',collectionSearch,'ordinary'));
  check('organic-collection-title-below-fold',collectionRaw.publicLinks.some(x=>x.target===collectionUrl));
  check('collection-rejects-ad-hidden-private-and-extra-params',collectionRaw.publicLinks.every(x=>!x.label.includes('hidden')&&!x.label.includes('ad')&&!x.label.includes('private')&&!x.label.includes('decorated')));
  check('collection-selects-ranked-matching-playlist',native('--collection-match',collectionSearch,'Open show Northstar',JSON.stringify(collectionRaw))===collectionUrl);
  await go(rooms.museum);
  const ordinary=await snapshot(rooms.museum,'ordinary'),research=await snapshot(rooms.museum);
  check('read-ordinary-public-excerpt',ordinary.payload.includes(pub1));
  check('ordinary-excludes-offscreen',!ordinary.payload.includes('MUSEUM_AFTER_FOLD'));
  check('research-reads-offscreen',research.payload.includes('MUSEUM_AFTER_FOLD'));
  check('research-reads-structured-table',research.payload.includes('CERULEAN_GLAZE'));
  check('research-reads-definition-list',research.payload.includes(dlFact));
  check('no-hidden-aside-or-aria-text-exported', ['HIDDEN_BANNER_177','SIDEBAR_PRIVATE_180','ARIA_IGNORED_9'].every(s=>!research.payload.includes(s)&&!ordinary.payload.includes(s)));
  // Baseline v1 observed the link during expanded article extraction.
  // The stricter text-only research snapshot deliberately omits links and
  // controls; ordinary, scoped page navigation must still see the link.
  check('ordinary-public-related-link-observed',ordinary.raw.publicLinks.some(e=>e.target===rooms.lab)&&ordinary.payload.includes(rooms.lab));
  check('research-text-only-no-link-control-authority',research.raw.publicLinks.length===0&&research.raw.elements.length===0&&
    !research.payload.includes('"public_links"')&&!research.payload.includes('"controls"'));
  await go(rooms.lab);
  const pre=await snapshot(rooms.lab);
  check('not-ready-data-not-invented',!pre.payload.includes('LAB_GAUGE_154'));
  await evaluate('window.finishFixtureHydration()');
  const post=await snapshot(rooms.lab);
  check('real-short-article-fact-present-in-dom-excerpt',post.raw.researchExcerpt.includes('LAB_GAUGE_154')&&post.raw.researchExcerpt.length<160);
  check('fresh-capture-sees-hydrated-second-domain',post.payload.includes('LAB_GAUGE_154')&&!post.payload.includes('MUSEUM_AFTER_FOLD'));
  check('old-capture-program-invalid-after-site-switch',!(await evaluate(native('--page-script',rooms.museum,'research'))));
  await go(rooms.noMeta);
  check('unclassified-document-no-text-export',!(await snapshot(rooms.noMeta)).payload.includes('UNCLASSIFIED_CONTENT_CANARY'));
  await go(rooms.private);
  const priv=await snapshot(rooms.private);
  check('explicit-private-marker-not-exported',priv.payload==='null'&&!priv.payload.includes('MEMBER_NOTES_CANARY'));
  await go(rooms.protected);
  const auth=await snapshot(rooms.protected);
  check('login-form-not-exported',auth.payload==='null'&&!auth.payload.includes('FORM_PAGE_PRIVATE_CANARY'));
  await go(rooms.consent);
  const consent=await snapshot(rooms.consent);
  check('consent-gate-not-evidence',!consent.payload.includes('CONSENT_GATE_87'));
  check('no-automatic-accept',await evaluate('window.fixtureAccepted!==true'));
  // An explicit local command is parsed, matched to this origin and decoded by
  // the native bridge, including fresh opaque state; not a synthetic direct click.
  await go(rooms.player);
  const probe=(intent)=>evaluate(native('--semantic-probe',rooms.player,intent));
  const state=(intent,raw)=>native('--semantic-state',rooms.player,intent,JSON.stringify(raw));
  const apply=(intent,raw)=>evaluate(native('--semantic-apply',rooms.player,intent,JSON.stringify(raw)));
  const play='Play the track',like='Like this track',unlike='Убери лайк';
  const ready=await probe(play);
  check('media-ready-on-unseen-player',state(play,ready)==='available');
  await apply(play,ready);
  check('media-play-verified-by-real-control',state(play,await probe(play))==='desired'&&await evaluate('window.startCount===1'));
  await apply(play,ready);
  check('media-repeat-not-applied-twice',await evaluate('window.startCount===1'));
  const liked=await probe(like);await apply(like,liked);
  check('media-like-verified',state(like,await probe(like))==='desired'&&await evaluate('window.heartCount===1'));
  const undo=await probe(unlike);await apply(unlike,undo);
  check('media-unlike-verified',state(unlike,await probe(unlike))==='desired'&&await evaluate('window.heartCount===2'));
  const beforeTrackChange=await probe(like);
  await evaluate('document.querySelector("[data-track-id]").dataset.trackId="opal"');
  const staleResult=await apply(like,beforeTrackChange);
  check('media-stale-identity-no-effect',!staleResult&&await evaluate('window.heartCount===2'));
  check('all-page-navigations-in-local-manifest',noUnexpectedNetwork);
};
try{await run();}catch(e){console.error(e.stack||String(e));runError=true;}
finally{
  if(cmd&&ws?.readyState===1){try{await Promise.race([cmd('Browser.close'),sleep(600)]);}catch{}ws.close();}
  if(proc&&proc.exitCode===null){await Promise.race([ended.catch(()=>{}),sleep(2300)]);if(proc.exitCode===null){proc.kill();await Promise.race([ended.catch(()=>{}),sleep(2000)]);}}
  // Only the unique OS temporary directory created by this process is removed.
  if(path.dirname(path.resolve(scratch))===path.resolve(os.tmpdir())&&path.basename(scratch).startsWith('Glass-QA-Headless-')&&fs.existsSync(marker)){
    try{fs.rmSync(scratch,{recursive:true,force:true,maxRetries:12,retryDelay:120});}catch(e){console.warn('Could not remove isolated profile:',e.code);}
  }
}
console.log('DOM RESULT '+(total-failed)+'/'+total+' passed; '+failed+' failed'+(runError?'; harness error':''));
process.exitCode=(failed||runError)?1:0;
