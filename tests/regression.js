const test=require('node:test');
const assert=require('node:assert/strict');
const {compare,catalog,updates,sourceState,queueStep,menuUpdate,badgeIndex}=require('../src/core');
const a={id:'io.coop',version:'1.2',source:'first',url:'https://a/1.ipa'};
const b={id:'io.two',version:'2',source:'second',url:'https://b/2.ipa'};
const local={[a.id]:'1.1',[b.id]:'1'};
const sources=['first','second'];
const keys={'local:host:Coop.app':a.id,'shared:host:Coop.app':b.id};
test('10000 comparisons and long numbers',()=>{
  for(let i=0;i<100;i++)for(let j=0;j<100;j++)
    assert.equal(compare('v1.00'+i+'.0','1.'+j),Math.sign(i-j));
  assert.equal(compare('9007199254740993','9007199254740992'),1);
  for(const v of [false,null,{},'1.','-2','1..2','1b',''])assert.equal(compare(v,'1'),null);
});
test('blank version, fallback, relative URL',()=>{
  const old={bundleIdentifier:' IO.COOP ',version:'1',downloadURL:'old'};
  const item={...old,versions:[{version:' ',downloadURL:'bad'},{version:' 2 ',downloadURL:' ../a.ipa '}]};
  const rows=catalog([null,{},false,[],{...old,bundleIdentifier:' '},item,{...old,versions:[null]}]);
  assert.deepEqual(rows.map(r=>[r.id,r.version,r.url]),[[a.id,'2','../a.ipa'],[a.id,'1','old']]);
});
test('tie follows source order independent of network arrival',()=>{
  const other={...a,source:'second',url:'other',version:'1.2.0'};
  for(const order of [[a,other],[other,a]])assert.deepEqual(updates(order,local,sources),[a]);
  assert.equal(updates([a,{...other,version:'1.10'}],local,sources)[0].version,'1.10');
});
test('source button states',()=>{
  for(const [v,state] of [[null,'install'],['1','update'],['1.2.0','same'],['2','installed'],['beta','installed']])
    assert.equal(sourceState('1.2',v),state);
});
test('badge and menu agree across same-name apps',()=>{
  for(const v of ['1.1','1.2','1.3',false,undefined]){
    const p=updates([a,b],{...local,[a.id]:v},sources);
    const idx=badgeIndex(p,keys);
    assert.equal(p.length,v==='1.1'?2:1);
    for(const k of Object.keys(keys)){
      const match=menuUpdate(p,keys,k);
      assert.equal(idx.keys.includes(k),!!match);
      if(match)assert.equal(match.id,keys[k]);
    }
  }
});
function step(opts={}){
  const {active=null,head=a,disk=local,pending=[a,b],urls=sources,expired=false,scan=false,busy=false}=opts;
  return queueStep(active,head,disk,pending,urls,expired,scan,busy);
}
test('no start during scans, refresh, cancellation or active install',()=>{
  for(const opts of [{scan:true},{busy:true},{head:null},{active:a},{active:a,head:b},{active:a,expired:true,scan:true}])
    assert.equal(step(opts),'wait');
});
test('reject changed source, URL or missing app',()=>{
  for(const opts of [{pending:[]},{urls:['second']},{pending:[{...a,url:'changed'}]},{pending:[{...a,source:'second'}]},{disk:{}},{disk:{[a.id]:false}},{disk:{[a.id]:'1.2'}}])
    assert.equal(step(opts),'stale');
});
test('timeout and equivalent installed versions',()=>{
  assert.equal(step({active:a,expired:true}),'timeout');
  for(const v of ['1.2','1.2.0','1.3'])assert.equal(step({active:a,expired:true,disk:{[a.id]:v}}),'complete');
});
test('two installs, no duplicate dispatch, optional stop before second',()=>{
  for(const cancel of [false,true]){
    const disk={...local},jobs=[a,b],sent=[];
    let active=null;
    for(let tick=0;tick<16;tick++){
      if(tick===2&&cancel)jobs.length=0;
      if(tick===4)disk[a.id]='1.2.0';
      if(tick===9)disk[b.id]='2';
      const state=step({active,head:jobs[0]||null,disk,pending:updates([a,b],disk,sources)});
      if(state==='start'){active=jobs.shift();sent.push(active.url);}
      else if(state==='complete')active=null;
      else assert.equal(state,'wait');
    }
    assert.deepEqual(sent,cancel?[a.url]:[a.url,b.url]);
    assert.equal(active,null);
  }
});
test('embedded script exposes every Objective-C entry point without CommonJS',()=>{
  const fs=require('node:fs'),vm=require('node:vm');
  const context=vm.createContext({});
  vm.runInContext(fs.readFileSync('src/core.js','utf8'),context);
  const calls=[...fs.readFileSync('src/Updater.m','utf8').matchAll(/js\[@"(\w+)"\] callWithArguments/g)];
  assert.ok(calls.length>=6);
  for(const [,key] of calls)assert.equal(typeof context[key],'function',key);
  assert.equal(context.queueStep(null,a,local,[a],sources,false,false,false),'start');
});
test('inline update row and queue priority',()=>{
  const {rowTitle}=require('../src/core');
  const items=[{name:'Coop',version:'1.1.9'},{name:'One'},{name:'Yattee'}];
  assert.equal(rowTitle([],null,0),'');
  assert.equal(rowTitle(items.slice(0,1),null,0),'↑ Coop 可升为 1.1.9');
  assert.equal(rowTitle(items.slice(0,2),null,0),'↑ Coop、One 可更新');
  assert.equal(rowTitle(items,null,0),'↑ 有 3 个应用可更新');
  assert.match(rowTitle([],null,1),/取消/);
  assert.match(rowTitle(items,items[0],2),/安装 Coop/);
});
const {sourceItem,sourceCheck}=require('../src/core');
const coop={...a,name:'Coop',id:'io.github.zhdsmy.coop',version:'1.1.8'};
test('Coop grid action comes from installed identity, independent of label or source',()=>{
  for(const [value,action] of [[undefined,'install'],['1.1.7','update'],['1.1.8','remove'],['1.1.8.0','remove'],['1.2','remove'],[false,'blocked']]){
    const disk={[coop.id]:value};
    const result=sourceItem({...coop,name:'custom name'},disk);
    assert.equal(result.action,action);
    assert.equal(sourceCheck(result,[coop],disk),action!=='blocked');
  }
  assert.equal(sourceItem(coop,null).action,'loading');
  assert.equal(sourceItem(coop,{'another.id':'1.1.8'}).action,'install');
});
test('selected source wins in sheet, global update selects highest version',()=>{
  const disk={[coop.id]:'1.1.7'};
  const other={...coop,source:'second',version:'1.2',url:'https://b/coop.ipa'};
  const request=sourceItem(coop,disk);
  assert.equal(updates([other,coop],disk,sources)[0],other);
  assert.equal(sourceCheck(request,[other],disk),false);
  assert.equal(sourceCheck(request,[other,coop],disk),true);
  assert.equal(sourceCheck(request,[{...coop,url:other.url}],disk),false);
  assert.equal(sourceCheck(request,[coop],{[coop.id]:'1.1.8'}),false);
});
test('fresh install, update and removal requests expire after state changes',()=>{
  const disk={[coop.id]:'1.1.8'};
  assert.equal(sourceCheck(sourceItem(coop,{}),[coop],disk),false);
  for(const d of [{},null,{[coop.id]:false},{[coop.id]:'1.2'}])
    assert.equal(sourceCheck(sourceItem(coop,disk),[coop],d),false);
  assert.equal(sourceCheck(sourceItem(coop,disk),[],disk),false);
});
test('app details retain version notes and unavailable apps cannot trigger install',()=>{
  const [r]=catalog([{name:'Coop',bundleIdentifier:coop.id.toUpperCase(),iconURL:'icon.png',subtitle:'client',
    versions:[{version:'1.1.8',versionDate:'2026-01-04T12:00',versionDescription:'New'},null,{version:'1.1.7',versionDescription:'Old'}]}]);
  assert.equal(r.id,coop.id);
  assert.equal(r.summary,'client');
  assert.equal(r.icon,'icon.png');
  assert.match(r.history,/1.1.8  2026-01-04  New\n\n1.1.7  Old/);
  assert.equal(sourceItem(r,{}).action,'unavailable');
  assert.equal(sourceItem(r,{[coop.id]:'1.1.7'}).action,'unavailable');
  assert.deepEqual(updates([r],{[coop.id]:'1.1.7'}),[]);
});
test('source row previews prefer subtitle and flatten description without changing detail text',()=>{
  const entries=catalog([{subtitle:' Subtitle ',localizedDescription:'Long description'},
    {subtitle:' ',localizedDescription:'First\n\nSecond'},{}].map(a=>({...a,bundleIdentifier:coop.id})));
  assert.deepEqual(entries.map(r=>r.summaryPreview),['Subtitle','First Second','']);
  assert.equal(entries[1].summary,'First\n\nSecond');
});
test('source list recomputes actions after install and uninstall without changing the catalog',()=>{
  const {sourceItems}=require('../src/core');
  const rows=[coop,b,{...a,url:''}];
  const actions=local=>sourceItems(rows,local).map(x=>x.action);
  assert.deepEqual(actions(null),['loading','loading','loading']);
  assert.deepEqual(actions({}),['install','install','unavailable']);
  assert.deepEqual(actions({[coop.id]:'1.1.8',[b.id]:'1'}),['remove','update','unavailable']);
  assert.deepEqual(actions({[coop.id]:false,[b.id]:''}),['blocked','blocked','unavailable']);
  assert.equal(actions({})[0],'install');
  assert.equal(coop.action,undefined);
});
test('exact nonnumeric version finishes a manual install without guessing prerelease order',()=>{
  const active={...a,version:'2.0-beta.1'};
  assert.equal(step({active,disk:{[a.id]:'2.0-beta.1'},expired:true}),'complete');
  assert.equal(step({active,disk:{[a.id]:'2.0-beta.2'}}),'wait');
  assert.equal(step({active,disk:{},expired:true}),'timeout');
});
const {transferStep,transferLabel}=require('../src/core');
test('download UI handles missing size, partial and completed downloads',()=>{
  assert.match(transferLabel('Coop',6600000,15100000),/Coop  43%/);
  assert.match(transferLabel('Coop',6600000,-1),/6.6 MB/);
  assert.match(transferLabel('Coop',31,30),/100%/);
  assert.match(transferLabel('Coop',0,30),/0%/);
});
test('aborted native replacement stops the queue and permits retry',()=>{
  assert.equal(transferStep('native',true,false,false),'stopped');
  assert.equal(step({active:null,head:a}),'start');
  assert.equal(transferStep('native',true,true,false),'complete');
});
test('version on disk alone cannot advance before the host returns',()=>{
  for(const phase of ['download','ready','native']){
    assert.equal(transferStep(phase,false,true,false),'wait');
    assert.equal(transferStep(phase,false,false,true),'timeout');
  }
  assert.equal(transferStep('native',true,false,true),'stopped');
});
const {moduleSource,moduleRelease}=require('../src/core');
const repo='Kan9e/LCGridLayout';
const binding={source:repo,version:'0.0.5'};
const hash='a'.repeat(64);
const asset=name=>({name,digest:'sha256:'+hash,browser_download_url:'https://github.com/'+repo+'/releases/download/v0.0.6/'+name});
const grid=asset('LCGridLayout_v0.0.6.dylib');
const release={tag_name:'v0.0.6',assets:[asset('LCGridLayout-source.zip'),grid,asset('Other.dylib')],body:'notes'};
test('module sources normalize GitHub and reject unsafe URLs',()=>{
  assert.deepEqual(moduleSource('https://github.com/'+repo+'/'),moduleSource(repo));
  for(const s of ['../..','foo/bar/more','https://example.com/a.dylib','http://a.com/a.json','https://user@host/a.json',''])assert.equal(moduleSource(s),null);
});
test('module versioned asset and stable version check',()=>{
  const r=moduleRelease(binding,release);
  assert.equal(r.url,grid.browser_download_url);
  assert.equal(r.notes,'notes');
  assert.equal(r.newer,true);
  for(const version of ['0.0.6','0.0.7','0.1','unknown'])assert.equal(moduleRelease({...binding,version},release).newer,false);
});
test('self update uses exact dylib and source',()=>{
  const source='DeraDream/LCAppUpdater';
  const file={name:'LCAppUpdater.dylib',digest:'sha256:'+hash,browser_download_url:'https://github.com/'+source+'/releases/download/v0.1.4/LCAppUpdater.dylib'};
  assert.equal(moduleRelease({source,version:'0.1.3'},{tag_name:'v0.1.4',assets:[file]}).newer,true);
  assert.equal(moduleRelease(binding,{tag_name:'v0.1.4',assets:[file]}),null);
});
test('no pre-release, ambiguous, renamed, missing hash or wrong origin',()=>{
  for(const fields of [{prerelease:true},{draft:true},{tag_name:'v0.0.6-beta'},{assets:[]},{assets:[grid,grid]},{assets:[asset('Other.dylib')]},{assets:[{...grid,digest:null}]},{assets:[{...grid,browser_download_url:'https://example.com/LCGridLayout_v0.0.6.dylib'}]}])
    assert.equal(moduleRelease(binding,{...release,...fields}),null);
});
test('custom manifest requires numeric version, HTTPS library and SHA256',()=>{
  const bind={source:'https://example.com/latest.json',version:'1.9'};
  const manifest={version:'1.10',downloadURL:'https://example.com/Plugin.dylib',sha256:hash};
  assert.equal(moduleRelease(bind,manifest).newer,true);
  for(const fields of [{sha256:'a'},{version:'nightly'},{downloadURL:'http://example.com/a.dylib'},{downloadURL:'https://example.com/a.ipa'}])
    assert.equal(moduleRelease(bind,{...manifest,...fields}),null);
});
