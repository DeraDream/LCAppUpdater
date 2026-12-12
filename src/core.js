function compare(a,b) {
  if (![a,b].every(v => typeof v==='string' && /^v?\d+(\.\d+)*$/i.test(v))) return null;
  const parts=v=>v.replace(/^v/i,'').split('.').map(x=>x.replace(/^0+(?=\d)/,''));
  const x=parts(a),y=parts(b);
  for(let i=0;i<Math.max(x.length,y.length);i++){
    const l=x[i]||'0',r=y[i]||'0';
    if(l.length!==r.length)return Math.sign(l.length-r.length);
    if(l!==r)return l>r?1:-1;
  }
  return 0;
}
function catalog(apps){
  const out=[];
  for(const a of apps){
    if(!a || typeof a.bundleIdentifier!=='string'||!a.bundleIdentifier.trim())continue;
    const valid=x=>x && typeof x.version==='string' && x.version.trim() && typeof x.downloadURL==='string' && x.downloadURL.trim();
    const v=(Array.isArray(a.versions)&&a.versions.find(valid))||a;
    if(valid(v))out.push({id:a.bundleIdentifier.trim().toLowerCase(),version:v.version.trim(),url:v.downloadURL.trim(),name:typeof a.name==='string'?a.name:a.bundleIdentifier});
  }
  return out;
}
function updates(rows,local,sources=[]){
  const best=new Map();
  for(const r of rows){
    if(compare(r.version,local[r.id])!==1)continue;
    const prev=best.get(r.id);
    const order=prev?compare(r.version,prev.version):1;
    if(order>0 || (order===0 && sources.indexOf(r.source)<sources.indexOf(prev.source)))best.set(r.id,r);
  }
  return Array.from(best.values());
}
function badgeIndex(pending,gridKeys){
  const ids=new Set(pending.map(r=>r.id));
  return {ids:Array.from(ids),keys:Object.keys(gridKeys).filter(k=>ids.has(gridKeys[k]))};
}
function menuUpdate(pending,keys,identity){
  const id=keys[identity];
  return typeof id==='string' ? pending.find(row=>row.id===id) || null : null;
}

function sourceState(remote,installed){
  if(typeof installed!=='string')return 'install';
  const n=compare(remote,installed);
  return n===1?'update':n===0?'same':'installed';
}
// The caller executes only one transition per tick, after a fresh disk scan.
function queueStep(active,head,local,pending,sources,expired,scanning,busy){
  if(scanning)return 'wait';
  if(active){
    const order=compare(local[active.id],active.version);
    if(order===0 || order===1)return 'complete';
    return expired?'timeout':'wait';
  }
  if(!head||busy)return 'wait';
  if(!sources.includes(head.source)||compare(head.version,local[head.id])!==1)return 'stale';
  return pending.some(r=>r.id===head.id && r.version===head.version &&
    r.source===head.source && r.url===head.url)?'start':'stale';
}
if(typeof module!=='undefined')module.exports={compare,catalog,updates,badgeIndex,menuUpdate,sourceState,queueStep};
