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
    const text=x=>typeof x==='string'?x.trim():'';
    const history=(Array.isArray(a.versions)?a.versions:[]).filter(x=>x&&text(x.version)).slice(0,30);
    if(!history.length&&text(a.version))history.push(a);
    const summary=text(a.subtitle)||text(a.localizedDescription);
    out.push({id:a.bundleIdentifier.trim().toLowerCase(),version:text(v.version)||text(history[0]?.version),
      url:valid(v)?v.downloadURL.trim():'',name:text(a.name)||a.bundleIdentifier,
      icon:text(a.iconURL),summary,summaryPreview:summary.replace(/\s+/g,' '),
      history:history.map(x=>[text(x.version),text(x.versionDate).slice(0,10),text(x.versionDescription)].filter(Boolean).join('  ')).join('\n\n')});
  }
  return out;
}
function updates(rows,local,sources=[]){
  const best=new Map();
  for(const r of rows){
    if(!r.url||compare(r.version,local[r.id])!==1)continue;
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
    if((typeof active.version==='string' && active.version.length && local[active.id]===active.version) || order===0 || order===1)return 'complete';
    return expired?'timeout':'wait';
  }
  if(!head||busy)return 'wait';
  if(!sources.includes(head.source)||compare(head.version,local[head.id])!==1)return 'stale';
  return pending.some(r=>r.id===head.id && r.version===head.version &&
    r.source===head.source && r.url===head.url)?'start':'stale';
}
if(typeof module!=='undefined')module.exports={compare,catalog,updates,badgeIndex,menuUpdate,sourceState,queueStep};
function rowTitle(items,running,queued){
  if(running)return '正在安装 '+running.name+' · 停止后续更新';
  if(queued)return '等待更新 · 点击取消';
  const n=items.length;
  if(!n)return '';
  if(n===1)return '↑ '+items[0].name+' 可升为 '+items[0].version;
  if(n===2)return '↑ '+items[0].name+'、'+items[1].name+' 可更新';
  return '↑ 有 '+n+' 个应用可更新';
}
if(typeof module!=='undefined')module.exports.rowTitle=rowTitle;

function sourceItem(row,local){
  const v=local&&local[row.id];
  if(v===false||v==='')return {...row,action:'blocked',installed:''};
  if(local==null || typeof local!=='object')return {...row,action:'loading',installed:''};
  const installed=typeof v==='string'?v:'';
  let action=sourceState(row.version,installed||null);
  if(action==='same'||action==='installed')action='remove';
  if((!row.url||!row.version)&&action!=='remove')action='unavailable';
  return {...row,action,installed};
}
function sourceItems(items,local){
  return items.map(row=>sourceItem(row,local));
}
function sourceCheck(request,items,local){
  const row=items.find(x=>x.source===request.source&&x.id===request.id&&
    x.version===request.version&&x.url===request.url);
  if(!row||!local)return false;
  const now=sourceItem(row,local);
  return ['install','update','remove'].includes(now.action)&&now.action===request.action&&now.installed===request.installed;
}
if(typeof module!=='undefined')Object.assign(module.exports,{sourceItem,sourceItems,sourceCheck});
function transferStep(phase,finished,installed,expired){
  if(phase==='download'||phase==='ready')return expired?'timeout':'wait';
  if(phase!=='native')return 'wait';
  if(finished)return installed?'complete':'stopped';
  return expired?'timeout':'wait';
}
function transferLabel(name,bytes,total){
  const progress=total>0?Math.min(100,Math.floor(Math.max(0,bytes)*100/total))+'%':(Math.max(0,bytes)/1000000).toFixed(1)+' MB';
  return '↓ '+name+'  '+progress+' · 取消下载';
}
if(typeof module!=='undefined')Object.assign(module.exports,{transferStep,transferLabel});

// Match a single stable asset. Do not guess when a release has several builds.
function moduleSource(value){
  if(typeof value!=='string')return null;
  const input=value.trim().replace(/^https:\/\/github\.com\//i,'').replace(/\/$/,'');
  if(/^[a-z0-9][a-z0-9-]{0,38}\/[a-z0-9_.-]+$/i.test(input)&&!['.','..'].includes(input.split('/')[1]))
    return {repo:input,url:'https://api.github.com/repos/'+input+'/releases/latest'};
  if(/^https:\/\/[a-z0-9.-]+\/[^\s?#]+\.json$/i.test(input))return {url:input};
  return null;
}
function moduleRelease(binding,json){
  const source=moduleSource(binding.source);
  if(!source||!json||json.draft||json.prerelease)return null;
  const tag=source.repo?json.tag_name:json.version;
  if(typeof tag!=='string'||compare(tag,'0')===null)return null;
  const version=tag.replace(/^v/i,'');
  let url,hash,name;
  if(source.repo){
    if(!Array.isArray(json.assets))return null;
    const candidates=json.assets.filter(a=>a&&typeof a.name==='string'&&/^[\w.+-]+\.dylib$/i.test(a.name));
    const stem=binding.asset||source.repo.split('/')[1];
    const matches=candidates.filter(a=>[stem+'.dylib',stem+'_v'+version+'.dylib',stem+'-'+version+'.dylib',stem+'-v'+version+'.dylib'].includes(a.name));
    if(matches.length!==1)return null;
    const a=matches[0];
    name=a.name;url=a.browser_download_url;hash=a.digest;
    if(typeof url!=='string'||url.toLowerCase()!==('https://github.com/'+source.repo+'/releases/download/'+tag+'/'+name).toLowerCase())return null;
    if(typeof hash!=='string'||!hash.startsWith('sha256:'))return null;
    hash=hash.slice(7);
  }else{
    url=json.downloadURL;hash=json.sha256;
    if(typeof url!=='string'||!/^https:\/\/[a-z0-9.-]+\/[^\s?#]*\.dylib$/i.test(url))return null;
    name=url.split('/').pop();
  }
  if(typeof hash!=='string'||!/^[a-f0-9]{64}$/i.test(hash))return null;
  return {version,name,url,hash:hash.toLowerCase(),newer:compare(version,binding.version)===1,
    notes:typeof json.body==='string'?json.body.slice(0,12000):''};
}
if(typeof module!=='undefined')Object.assign(module.exports,{moduleSource,moduleRelease});
