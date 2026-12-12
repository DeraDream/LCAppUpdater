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
