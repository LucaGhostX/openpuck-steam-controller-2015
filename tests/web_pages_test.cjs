const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

function node() {
  return {disabled:false, hidden:false, checked:false, value:'', textContent:'',
    classList:{toggle(k,v){this[k]=v}}, setAttribute(k,v){this[k]=v}, replaceChildren(){},
    append(){}, isConnected:true};
}

async function testPage(file, config) {
  const html = fs.readFileSync('web/'+file,'utf8');
  const [markup, script] = html.split('<script>');
  const ids = [...markup.matchAll(/\bid="([^"]+)"/g)].map(m=>m[1]);
  const nodes = new Map(ids.map(id=>[id,node()]));
  const get = id=>nodes.get(id)||null;
  assert.equal(!!get('rightPadSettings'),config);
  assert.equal(!!get('batteryValue'),config);
  assert.equal(!!get('advancedSettings'),!config);
  assert.equal(!!get('padTraceStatus'),!config);
  assert.equal(!!get('preview'),!config);
  assert.equal(!!get('diagnosticLink'),!config);
  assert.match(markup,new RegExp('href="'+(config?'diagnostics':'index')+'\\.html"'));
  if(!config) {
    assert.match(markup, /id="mode7" disabled/);
    assert.match(markup, /<option value="7" disabled>/);
  }
  const link=node(), titleText={nodeValue:config?'Open diagnostics':'Back to configurator',isConnected:true,parentElement:{closest(){return null}}};
  const document={getElementById:get,querySelectorAll(q){return q==='nav a'?[link]:q==='[data-ui-text]'?[...nodes.values()].filter(n=>'data-ui-text' in n):[]},querySelector(){return null},
    createElement:node,documentElement:{},body:{},createTreeWalker(){let once=true;return {nextNode(){if(!once)return false;once=false;this.currentNode=titleText;return true}}}};
  let listener, q, pendingTimer, old=false, standard=false, savedPad=1, mask=1<<8, swap=1, auto=0, controllerConnected=true, reportState=3, previewError=false, previewGate=null, saveCombo=true, storageCapability=0, storageFlags=0;
  let sendGate=null, receiveGate=null, openGate=null, closeGate=null, sendCount=0, closeCount=0, receiveCount=0, clock=0, wrongReply=false;
  let deadlineTimer=null,deadlineMs=0;
  const device={opened:false,collections:[{usagePage:0xff60,usage:0x61,featureReports:[{reportId:64}]}],
    async open(){if(openGate)await openGate;this.opened=true},async close(){closeCount++;if(closeGate)await closeGate;this.opened=false},
    async sendFeatureReport(_,bytes){sendCount++;if(sendGate)await sendGate;q=bytes.slice()},
    async receiveFeatureReport(){
      receiveCount++;const r=new Uint8Array(63), v=new DataView(r.buffer), p=new DataView(q.buffer);
      r.set(q.subarray(0,3));
      switch(q[2]){
        case 1:r[7]=old?0:255;r[6]=auto;r[48]=swap;r[54]=1;r[57]=1;r[58]=5;r[59]=5;r[60]=7;r[61]=1;r[55]=standard?3:2;r[56]=saveCombo?128:0;r[62]=old?0:1;v.setUint32(44,mask,true);break;
        case 19:r[36]=1;r[37]=savedPad;r[38]=storageCapability;r[39]=storageFlags;break;
        case 24:savedPad=q[3];break;
        case 16:swap=p.getUint32(4,true)&1;break;
        case 8:mask=p.getUint32(4,true);swap=p.getUint32(8,true)&1;break;
        case 6:auto=q[3];break;
        case 9:if(previewGate)await previewGate;if(previewError)throw Error("preview failed");r[4]=controllerConnected?1:0;r[39]=76;r[40]=controllerConnected?reportState:1;break;
        case 7:break;
        default:throw Error('Unexpected opcode '+q[2]);
      }
      if(receiveGate)await receiveGate;
      if(wrongReply)r[1]^=1;
      return v;
    }};
  const ctx=vm.createContext({document,NodeFilter:{SHOW_TEXT:4},navigator:{hid:{requestDevice:async()=>[device],addEventListener(_,fn){listener=fn}}},performance:{now:()=>clock},Uint8Array,DataView,confirm:()=>true,
    setTimeout(fn,ms){if(ms===100||ms===500){pendingTimer=fn;return 1}if(ms>25){deadlineTimer=fn;deadlineMs=ms;return 2}return setTimeout(fn,ms)},clearTimeout(id){if(id===1)pendingTimer=null;else if(id===2)deadlineTimer=null;else clearTimeout(id)}});
  vm.runInContext(script.split('</script>')[0],ctx);
  get('langIt').onclick();
  assert.equal(document.documentElement.lang,'it');
  assert.equal(titleText.nodeValue,config?'Apri diagnostica':'Torna al configuratore');
  get('langEn').onclick();
  await get('connect').onclick();
  assert.equal(get('status').classList.error,false);
  assert.match(get('status').textContent,/Pico connected/);
  if(config){
    assert.equal(get('rightPadDefault').value,'1');
    assert.ok(pendingTimer);
    await pendingTimer();
    assert.equal(get('batteryValue').textContent,'75%');
    reportState=2;await pendingTimer();assert.match(get('inputStatus').textContent,/no recent input reports/);
    assert.equal(get('batteryValue').textContent,'75%');
    reportState=0;await pendingTimer();assert.match(get('inputStatus').textContent,/activity unknown/);
    reportState=3;await pendingTimer();assert.match(get('inputStatus').textContent,/live input/);
    get('rightPadDefault').value='0';
    await get('saveController').onclick();
    assert.equal(savedPad,0);
    assert.match(get('controllerFeedback').textContent,/saved/);
  } else {
    assert.ok(pendingTimer);
    assert.match(get('logSaveHint').textContent,/or hold Start/);
    await pendingTimer();
    assert.match(get('diagnosticLink').textContent,/connected · receiving input/);
    assert.equal(get('diagnosticLink').classList.connected,true);
    get('langIt').onclick();
    assert.match(get('diagnosticLink').textContent,/connesso · ricezione input/);
    get('langEn').onclick();
    reportState=2;await pendingTimer();
    assert.match(get('diagnosticLink').textContent,/no recent input reports/);
    assert.equal(get('diagnosticLink').classList.connected,false);
    get('langIt').onclick();assert.match(get('diagnosticLink').textContent,/nessun report/);get('langEn').onclick();
    reportState=0;await pendingTimer();assert.match(get('diagnosticLink').textContent,/activity unknown/);
    assert.equal(get('diagnosticLink').classList.connected,false);
    reportState=3;await pendingTimer();assert.equal(get('diagnosticLink').classList.connected,true);
    controllerConnected=false;await pendingTimer();
    assert.match(get('diagnosticLink').textContent,/disconnected or waiting/);
    assert.equal(get('diagnosticLink').classList.connected,false);
    previewError=true;await pendingTimer();
    assert.match(get('diagnosticLink').textContent,/input status unavailable/);
    previewError=false;controllerConnected=true;await pendingTimer();
    assert.equal(get('diagnosticLink').classList.connected,true);
    // A diagnostic request waits for the outstanding preview transaction.
    let releasePreview;previewGate=new Promise(r=>{releasePreview=r});
    const tick=pendingTimer();
    const operation=get('auto').onclick();
    assert.match(get('diagnosticLink').textContent,/paused during operation/);
    assert.equal(auto,0);
    releasePreview();await tick;await operation;previewGate=null;
    assert.equal(auto,1);
    await pendingTimer();
    assert.equal(get('diagnosticLink').classList.connected,true);
    storageCapability=1;storageFlags=3;await get('refresh').onclick();
    assert.equal(get('storageWarning').hidden,false);
    assert.match(get('storageWarning').textContent,/trackpad captures/);
    assert.equal(get('padArm').disabled,true);
    assert.equal(get('arm').disabled,false);
    storageFlags=1;await get('refresh').onclick();
    assert.equal(get('arm').disabled,true);
    assert.equal(get('auto').disabled,false); // can disable existing auto capture
    await get('auto').onclick();assert.equal(auto,0);
    assert.equal(get('auto').disabled,true);
    storageFlags=0;await get('refresh').onclick();
    assert.match(get('storageWarning').textContent,/could not be checked/);
    storageFlags=7;await get('refresh').onclick();
    assert.equal(get('storageWarning').hidden,true);
    assert.equal(get('padArm').disabled,false);
    storageCapability=0;await get('refresh').onclick();
    assert.equal(get('storageWarning').hidden,true);
    // Restore the automatic option for the remaining regression checks.
    await get('auto').onclick();
    saveCombo=false;await get('refresh').onclick();
    assert.match(get('logSaveHint').textContent,/Press GP14 to save/);
    assert.doesNotMatch(get('logSaveHint').textContent,/or hold Start/);
    saveCombo=true;
    get('scope').value='all'; get('duration').value='0';
    await get('saveLogs').onclick();
    assert.equal(mask,[1,4,8,9,14].reduce((m,n)=>m|(1<<n),0));
    assert.equal(swap,1);
  }
  await get('refresh').onclick();
  assert.match(get('status').textContent,/Pico connected/);
  await get('disconnect').onclick();
  assert.equal(device.opened,false);
  if(!config){assert.match(get('diagnosticLink').textContent,/connect the Pico/);assert.equal(pendingTimer,null);}
  assert.match(get('status').textContent,/Pico disconnected/);
  standard=true;await get('connect').onclick();
  if(config){
    assert.equal(get('status').classList.error,false);
    assert.equal(get('rightPadSettings').disabled,false);
    assert.equal(get('hapticSettings').disabled,false);
    assert.equal(get('authSettings').disabled,false);
    get('rightPadDefault').value='1';
    await get('saveController').onclick();
    assert.equal(savedPad,1);
    await pendingTimer();
    assert.equal(get('batteryValue').textContent,'75%');
    reportState=2;await pendingTimer();assert.match(get('inputStatus').textContent,/no recent input reports/);
    assert.equal(get('batteryValue').textContent,'75%');
    reportState=0;await pendingTimer();assert.match(get('inputStatus').textContent,/activity unknown/);
    reportState=3;await pendingTimer();assert.match(get('inputStatus').textContent,/live input/);
  }else{
    const warning=get('diagnosticsCompatibility');
    assert.equal(warning.hidden,false);
    assert.match(warning.textContent,/not compatible.*Debug firmware/);
    assert.match(get('status').textContent,/unavailable in Standard/);
    for(const id of ['auto','arm','cancel','erase','all','export','copy','advancedSettings','saveLogs','armMode','padArm','padCancel','padExport','padErase'])
      assert.equal(get(id).disabled,true,id);
    assert.equal(get('bootsel').disabled,false);
    assert.equal(get('refresh').disabled,false);
    await pendingTimer();
    assert.match(get('diagnosticLink').textContent,/connected · receiving input/);
    get('langIt').onclick();
    assert.match(warning.textContent,/non è compatibile/);
    get('langEn').onclick();
    await get('refresh').onclick();
    assert.equal(warning.hidden,false);
    assert.match(warning.textContent,/not compatible/);
  }
  await get('disconnect').onclick();
  if(!config)assert.equal(get('diagnosticsCompatibility').hidden,true);
  standard=false;old=true; await get('connect').onclick();
  if(!config)assert.match(get('diagnosticLink').textContent,/input status unavailable/);
  assert.match(get('status').textContent,/Pico connected/);
  device.opened=false;listener({device});
  assert.match(get('status').textContent,/Pico disconnected/);
  old=false;await get('connect').onclick();
  if(!config){assert.equal(get('diagnosticsCompatibility').hidden,true);assert.equal(get('arm').disabled,false);}
  await get('bootsel').onclick();
  assert.match(get('status').textContent,/BOOTSEL reboot requested/);
  // Reopen after BOOTSEL in the mock, with a clean session.
  await Promise.resolve();await Promise.resolve();
  const flush=()=>new Promise(r=>setImmediate(r));
  const timeout=async()=>{await flush();assert.ok(deadlineTimer,'transaction timeout armed');clock+=deadlineMs;deadlineTimer();await flush()};
  const gate=()=>{let resolve,reject;const promise=new Promise((r,j)=>{resolve=r;reject=j});return {promise,resolve,reject}};
  await get('connect').onclick();assert.equal(device.opened,true);
  // A hung send must time out without issuing a receive or closing underneath it.
  const sg=gate();sendGate=sg.promise;
  let previousReceives=receiveCount,previousCloses=closeCount;
  const sendOp=get('refresh').onclick();await timeout();await sendOp;
  assert.match(get('status').textContent,/timed out/);
  assert.equal(get('connect').disabled,false);assert.equal(get('refresh').disabled,true);
  assert.equal(receiveCount,previousReceives);assert.equal(closeCount,previousCloses);
  const oldSends=sendCount;await get('connect').onclick();
  assert.match(get('status').textContent,/still pending/);assert.equal(sendCount,oldSends);
  sendGate=null;sg.resolve();await flush();assert.equal(closeCount,previousCloses+1);
  await get('connect').onclick();assert.match(get('status').textContent,/Pico connected/);
  // The deadline includes time spent in the send; late receive resolves after unplug.
  const slowSend=gate(),slowReceive=gate();sendGate=slowSend.promise;receiveGate=slowReceive.promise;
  const pending=get('refresh').onclick();await flush();assert.equal(deadlineMs,8000);
  clock+=3000;sendGate=null;slowSend.resolve();await flush();assert.equal(deadlineMs,5000);
  await timeout();await pending;assert.match(get('status').textContent,/timed out/);
  get('langIt').onclick();assert.match(get('status').textContent,/Timeout WebHID/);get('langEn').onclick();
  device.opened=false;listener({device});receiveGate=null;
  await get('connect').onclick();assert.match(get('status').textContent,/Pico connected/);
  const afterReconnect=sendCount;slowReceive.resolve();await flush();
  assert.equal(sendCount,afterReconnect);assert.match(get('status').textContent,/Pico connected/);
  // An outstanding preview must not leave the UI busy or start a queued write.
  const pg=gate();previewGate=pg.promise;
  const preview=pendingTimer();await flush();
  const beforeQueued=sendCount;const queued=get('refresh').onclick();await timeout();await preview;await queued;
  assert.equal(sendCount,beforeQueued);assert.equal(get('connect').disabled,false);
  device.opened=false;listener({device});previewGate=null;
  await get('connect').onclick();pg.resolve();await flush();
  assert.match(get('status').textContent,/Pico connected/);
  // A physical detach while a receive is stuck cancels the waiter immediately.
  const dg=gate();receiveGate=dg.promise;const detachOp=get('refresh').onclick();await flush();
  device.opened=false;listener({device});await detachOp;
  assert.equal(get('connect').disabled,false);receiveGate=null;await get('connect').onclick();
  dg.reject(Error('late USB failure'));await flush();assert.match(get('status').textContent,/Pico connected/);
  // Completed but mismatched replies cannot extend the overall deadline.
  wrongReply=true;const badReply=get('refresh').onclick();await flush();clock+=8000;
  await badReply;assert.match(get('status').textContent,/timed out/);
  wrongReply=false;await flush();await get('connect').onclick();
  assert.match(get('status').textContent,/Pico connected/);
  // Open and close are bounded; until the old operation settles no second open.
  await get('disconnect').onclick();await flush();const og=gate();openGate=og.promise;
  const opening=get('connect').onclick();await timeout();await opening;assert.match(get('status').textContent,/timed out/);
  await get('connect').onclick();assert.match(get('status').textContent,/still pending/);
  openGate=null;og.resolve();await flush();assert.equal(device.opened,false);
  await get('connect').onclick();assert.equal(device.opened,true);
  const cg=gate();closeGate=cg.promise;const closing=get('disconnect').onclick();await timeout();await closing;
  assert.match(get('status').textContent,/timed out/);
  await get('connect').onclick();assert.match(get('status').textContent,/still pending/);
  closeGate=null;cg.resolve();await flush();await get('connect').onclick();
  assert.match(get('status').textContent,/Pico connected/);
  await get('disconnect').onclick();
  console.log(file+': A13 send/receive/preview/open/close deadline, detach, late response and reconnect passed');
  console.log(file+': actual page IDs, navigation, EN/IT, device lifecycle, Standard warning and settings passed');
}
(async()=>{await testPage('index.html',true);await testPage('diagnostics.html',false)})().catch(e=>{console.error(e);process.exitCode=1});
