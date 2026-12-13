'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const app = fs.readFileSync(require.resolve('../../data/webinterface/app.js'),'utf8');
const code = app.slice(app.indexOf('    async function returnHomeAfterReboot('),
                       app.indexOf('    function clearPendingSystemAction('));
let now=0, home='', posts=0;
const replies=[{ok:true,upms:200000},null,{ok:false,upms:0},{ok:true,upms:1200}];
const context=vm.createContext({
  URL,AbortController,systemStatusText:{},performance:{now:()=>now},
  window:{location:{href:'http://pool/?page=page-system',replace:url=>{home=url;}}},
  fetchOkJson:async(url,options)=>{assert.equal(options.method,'POST');posts++;},
  fetch:async(url,options)=>{
    assert.equal(url,'/api/web/meta');
    assert.equal(options.cache,'no-store');
    const data=replies.shift();
    if (!data) throw Error('offline');
    return {ok:true,json:async()=>data};
  },
  setTimeout:(fn,delay)=>{if(delay===750){now+=delay;fn();}},clearTimeout:()=>{}
});
vm.runInContext(code,context);
(async()=>{
  await context.callSystemAction('nextion','reboot');
  assert.equal(home,'');
  await context.callSystemAction('local','reboot');
  assert.equal(posts,2);
  assert.equal(home,'http://pool/?page=page-dashboard');
  assert.equal(now,2250);
  assert.equal(replies.length,0);
  await assert.rejects(context.returnHomeAfterReboot(now),/timeout/);
})().catch(err=>{console.error(err);process.exitCode=1;});
