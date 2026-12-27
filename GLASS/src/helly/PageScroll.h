#pragma once
#include "core/Model.h"

namespace glass::helly {
// One native read/navigation operation in the current top-level document.
// CSS application shells often pin the body and scroll a main content pane.
// Never guess a sidebar, cross a frame, focus an input, or inspect page text.
inline Str scrollPageScript(int pixels) {
    return LR"SCROLL(((dy)=>{
      if(window!==window.top || !Number.isInteger(dy) || dy===0 || Math.abs(dy)>10000)return false;
      const root=document.scrollingElement, w=document.documentElement.clientWidth,
            h=document.documentElement.clientHeight;
      if(!root||w<1||h<1)return false;
      const blocked='dialog,[role="dialog"],[aria-modal="true"],[contenteditable]:not([contenteditable="false"]),iframe,textarea,select,input';
      // Do not move a document behind an open modal or the visible content
      // of an editor in response to an unspecified "scroll the page".
      const center=document.elementFromPoint(w/2,h/2);
      if(!center||center.closest(blocked))return false;
      function move(el){
        const before=el.scrollTop;
        el.scrollBy({top:dy,behavior:'instant'});
        return (el.scrollTop-before)*Math.sign(dy)>=1;
      }
      const overflow=n=>getComputedStyle(n).overflowY;
      const rootY=overflow(root),bodyY=document.body?overflow(document.body):'visible';
      // A genuinely scrollable top-level document always keeps its identity,
      // even at a boundary; never jump into another pane at the bottom.
      if(root.scrollHeight-root.clientHeight>1&&!/^(hidden|clip)$/.test(rootY)&&
         !(rootY==='visible'&&/^(hidden|clip)$/.test(bodyY)))return move(root);
      // Vote on *visible* ancestors under nine central viewport points.
      // Five votes give a unique majority; a tie or narrow sidebar does not
      // become a scroll target. Bound traversal independent of document size.
      const votes=new Map();
      for(const y of [.27,.50,.73])for(const x of [.30,.50,.70]){
        const hit=document.elementFromPoint(w*x,h*y);
        if(!hit||hit.closest(blocked))continue;
        let el=hit;
        for(let depth=0;el&&el!==root&&el!==document.documentElement&&depth<64;++depth,el=el.parentElement){
          if(el.scrollHeight-el.clientHeight<=1 || !/^(auto|scroll|overlay)$/.test(overflow(el)))continue;
          const b=el.getBoundingClientRect();
          if(Math.min(w,b.right)-Math.max(0,b.left)<w*.5||
             Math.min(h,b.bottom)-Math.max(0,b.top)<h*.40)continue;
          votes.set(el,(votes.get(el)||0)+1);break;
        }
      }
      for(const [el,n] of votes)if(n>=5)return move(el);
      return false;
    })()SCROLL"+std::to_wstring(pixels)+L")";
}
} // namespace glass::helly
