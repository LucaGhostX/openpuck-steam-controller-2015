// Run with Node.js. Simulates WebHID reports and the browser UI; no device required.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const vm=require('node:vm');
const {webcrypto,generateKeyPairSync}=require('node:crypto');
const nodes=new Map();
function node(){return {disabled:false,hidden:false,textContent:'',value:0,classList:{toggle(){}},replaceChildren(){},append(){},setAttribute(k,v){this[k]=v}}}
const indicators=[15,26,27,23].map(bit=>({dataset:{bit:String(bit)},classList:{toggle(_,v){this.pressed=v}}}));
const analogIndicators=[37,38].map(trigger=>({dataset:{trigger:String(trigger)},classList:{toggle(_,v){this.pressed=v}}}));
const document={getElementById(id){if(!nodes.has(id))nodes.set(id,node());return nodes.get(id)},querySelectorAll(q){return q==='[data-bit]'?indicators:q==='[data-trigger]'?analogIndicators:[]},createElement(){return node()}};
class DataTransfer{constructor(){this.files=[];this.items={add:f=>this.files.push(f)}}}
const ctx=vm.createContext({DataTransfer,document,navigator:{hid:{addEventListener(){}}},console,indicators,analogIndicators,performance,setTimeout,clearTimeout,confirm:()=>true,Uint8Array,DataView,ArrayBuffer,crypto:webcrypto,atob,generateKeyPairSync});
const html=fs.readFileSync('tools/webui.template.html','utf8');
const shortcutKeys=[...html.matchAll(/<kbd>([^<]+)<\/kbd>/g)].map(m=>m[1]);
assert.deepEqual(shortcutKeys,['Left Grip','X','A','B','Left Bumper','Y'].flatMap(last=>['Start','Back',last]));
assert.ok(/<label class="unavailable"><input[^>]*id="mode7" disabled> DualSense <small>Temporarily disabled<\/small><\/label>/.test(html),'disabled DualSense card missing');
assert.ok(/<option value="7" disabled>DualSense \(temporarily disabled\)<\/option>/.test(html),'disabled DualSense one-shot option missing');
assert.ok(!/DualShock 4 \/ DualSense|PS4\/PS5/.test(html),'retired mode referenced outside diagnostics');
assert.ok(!/Back\s*\+\s*Start/.test(html),'Back-first shortcut');
vm.runInContext(html.split('<script>')[1].split('</script>')[0],ctx);
(async()=>{
 await vm.runInContext(`(async()=>{
  const c={usagePage:0xff60,usage:0x61,featureReports:[{reportId:REPORT}]};
  const pico={vendorId:0x2e8a,productId:0xa,collections:[c]};
  if(!hasLogReport(pico)||hasLogReport({...pico,collections:[]})||hasLogReport({...pico,collections:[{...c,usagePage:1}]}))throw Error('wrong device matching');
  const blob=new Uint8Array(16+5*16); const d=new DataView(blob.buffer);
  d.setUint32(0,MAGIC,true);d.setUint32(4,7,true);d.setUint32(8,5,true);
  d.setUint32(16,0,true);d.setUint8(20,7);
  d.setUint32(32,10,true);d.setUint8(36,1);d.setUint8(37,0x80);d.setUint8(38,6);d.setUint16(40,0x100,true);d.setUint16(44,18,true);
  d.setUint32(48,20,true);d.setUint8(52,3);d.setUint8(53,3);d.setUint8(54,3);d.setUint16(56,47,true);d.setUint16(58,47,true);
  d.setUint32(64,1000,true);d.setUint8(68,10);d.setUint8(69,232);d.setUint8(70,3);
  d.setUint16(72,250,true);d.setUint16(74,249,true);d.setUint16(76,1,true);d.setUint16(78,100,true);
  d.setUint32(80,30000,true);d.setUint8(84,8);
  let ptrBytes=new Uint8Array(16+2*PAD_SAMPLE);const ptrView=new DataView(ptrBytes.buffer);
  put32(ptrBytes,0,PAD_MAGIC);put32(ptrBytes,4,2);put32(ptrBytes,12,1);
  put32(ptrBytes,16,8000);ptrView.setUint16(20,77,true);ptrView.setUint16(22,0x33,true);
  ptrView.setInt16(24,-1234,true);ptrView.setInt16(26,432,true);ptrView.setInt16(28,2558,true);ptrView.setInt16(30,1279,true);ptrView.setInt16(32,20,true);ptrView.setInt16(34,10,true);
  put32(ptrBytes,36,4000);ptrView.setUint16(40,77,true);ptrView.setUint16(42,0x2f,true);
  let rightPadFirmware=false,rightPadValue=1;
  let padFirmware=false,ptrArmed=false,ptrSaved=false,ptrInterrupted=false,ptrValid=true,padReads=0,padExported=null;
  download=(name,text)=>{padExported={name,text}};
  let q, polls=0, prefix=false, ready=false, autoEnabled=false, oldFirmware=false, bootRequested=false, chunks=0, advancedFirmware=false, mask=1<<8, flags=1, armTarget=0, authFirmware=false, authBackendFirmware=false, dualFirmware=false, crossedFirmware=false, gcFirmware=false, hapticFirmware=false, hapticModeFirmware=false, hapticMask=7, leftHaptic=5, rightHaptic=5, gcFlag=true, dualFlag=0, authBytes=null, authOffset=0, stored=false;
  dev={opened:true,async sendFeatureReport(id,data){if(id!==REPORT||data.length!==PACKET)throw Error('wrong outgoing size');q=data.slice();polls=0},async receiveFeatureReport(id){if(id!==REPORT)throw Error('wrong report ID');const r=new Uint8Array(PACKET);r[0]=VERSION;r[1]=q[1];r[2]=q[2];r[3]=polls++===0?1:0;if(!r[3])switch(q[2]){case OP.info:r[62]=padFirmware?1:0;r[4]=ready?1:0;r[6]=!oldFirmware&&autoEnabled?1:0;r[7]=oldFirmware?0:advancedFirmware?(authFirmware?7:3):1;if(authBackendFirmware)r[7]|=128;if(dualFirmware)r[7]|=24;if(crossedFirmware)r[7]|=32;if(gcFirmware)r[7]|=64;r[54]=gcFlag;r[53]=dualFlag;if(hapticFirmware){r[57]=1;r[58]=leftHaptic;r[59]=rightHaptic;if(hapticModeFirmware){r[60]=hapticMask;r[61]=1;}}r[52]=stored;put32(r,44,mask);r[48]=flags&1;r[49]=!!(flags&2);r[51]=armTarget;put32(r,8,7);put32(r,12,blob.length);break;case OP.rightPadDefault:if(!rightPadFirmware)throw Error('unsupported right pad');rightPadValue=q[3];break;case OP.padInfo:r[36]=rightPadFirmware?1:0;r[37]=rightPadValue;if(!padFirmware)throw Error('unsupported pad trace info');r[4]=ptrArmed;r[5]=ptrInterrupted;r[6]=ptrSaved;r[7]=ptrSaved&&ptrValid;if(r[7]){put32(r,8,ptrBytes.length);put32(r,12,u32(ptrBytes,4));put32(r,16,u32(ptrBytes,8));put32(r,20,u32(ptrBytes,12));if(u32(ptrBytes,0)===PAD2_MAGIC){put32(r,24,PAD2_MAGIC);put32(r,28,u32(ptrBytes,16));put32(r,32,u32(ptrBytes,20))}}break;case OP.padArm:if(ptrSaved||ready)throw Error('arm conflict');ptrArmed=true;break;case OP.padCancel:ptrArmed=false;break;case OP.padRead:{if(!ptrSaved||u32(q,8)!==ptrBytes.length)throw Error('bad pad block');const off=u32(q,4),n=Math.min(CHUNK,ptrBytes.length-off);r[4]=n;put32(r,5,off);r.set(ptrBytes.subarray(off,off+n),11);padReads++;break}case OP.padErase:ptrSaved=ptrInterrupted=false;break;case OP.arm:ready=true;armTarget=q[3];break;case OP.cancel:ready=false;break;case OP.auto:autoEnabled=!!q[3];break;case OP.bootsel:bootRequested=true;break;case OP.settings:mask=u32(q,4);flags=u32(q,8);break;case OP.dualTouch:dualFlag=q[3];break;case OP.controllerSettings:dualFlag=q[3];flags=(flags&2)|(u32(q,4)&1);gcFlag=!!(u32(q,4)&2);break;case OP.hapticSettings:leftHaptic=q[3];rightHaptic=u32(q,4);break;case OP.hapticModeSettings:if(!hapticModeFirmware)throw Error("unsupported");leftHaptic=q[3];rightHaptic=u32(q,4);hapticMask=u32(q,8);break;case OP.preview:r[4]=1;put32(r,5,(1<<25)|(1<<21)|1);new DataView(r.buffer).setInt16(9,-12345,true);new DataView(r.buffer).setInt16(21,16000,true);r[37]=10;r[38]=20;break;case OP.authBegin:authBytes=new Uint8Array(u32(q,4));authOffset=0;break;case OP.authChunk:if(u32(q,4)!==authOffset)throw Error("wrong offset");authBytes.set(q.subarray(12,12+q[3]),authOffset);authOffset+=q[3];put32(r,4,authOffset);break;case OP.authCommit:if(authOffset!==authBytes.length||authCrc(authBytes.subarray(0,-4))!==u32(authBytes,authBytes.length-4))throw Error("bad bundle");stored=true;break;case OP.authCancel:authBytes=null;break;case OP.authErase:stored=false;break;case OP.read:{const off=u32(q,4);if(q[3]!==0||u32(q,8)!==7)throw Error('bad read selector');const n=Math.min(CHUNK,blob.length-off);r[4]=n;put32(r,5,off);r.set(blob.subarray(off,off+n),11);chunks++;break}default:throw Error('unexpected op')};prefix=!prefix;if(prefix){const a=new Uint8Array(64);a[0]=REPORT;a.set(r,1);return new DataView(a.buffer)}return new DataView(r.buffer)}};
  await refresh();if(!$('padArm').disabled||!$('padExport').disabled)throw Error('old firmware pad controls active');
  padFirmware=true;await refresh();if($('padArm').disabled||!$('padExport').disabled)throw Error('pad capability not shown');
  await $('padArm').onclick();if(!padArmed||!ptrArmed||!$('arm').disabled||!$('padArm').disabled||$('padCancel').disabled)throw Error('pad arm not isolated');
  await $('padCancel').onclick();if(padArmed||ptrArmed||$('padArm').disabled)throw Error('pad cancel');
  ptrSaved=true;await refresh();if(!$('padArm').disabled||$('padExport').disabled||$('padErase').disabled||padIndex.count!==2)throw Error('saved pad index');
  await $('padExport').onclick();if(padReads!==2||padExported?.name!=='openpuck_trackpad_trace.csv'||!padExported.text.includes('0,8000,77,-1234,432,2558,1279,20,10,51,')||!padExported.text.includes('repeated_contact'))throw Error('pad CSV export');
  const xbytes=new Uint8Array(24+PAD2_SAMPLE+3*PAD2_EVENT),xv=new DataView(xbytes.buffer);
  put32(xbytes,0,PAD2_MAGIC);put32(xbytes,4,1);put32(xbytes,12,8);put32(xbytes,16,3);
  put32(xbytes,24+20,1000);put32(xbytes,24+24,8000);xv.setFloat32(24+28,-123.5,true);
  xv.setFloat32(24+36,123.25,true);xbytes[24+47]=0x55;
  let ep=24+PAD2_SAMPLE;
  put32(xbytes,ep,1200);xbytes.set([1,200,50,7],ep+4);xv.setUint16(ep+8,128,true);
  ep+=PAD2_EVENT;put32(xbytes,ep,1300);xbytes.set([2,0,1,250],ep+4);
  xv.setUint16(ep+8,200,true);xv.setUint16(ep+10,4000,true);xv.setUint16(ep+12,1,true);
  ep+=PAD2_EVENT;put32(xbytes,ep,1400);xbytes.set([3,0,1,0],ep+4);xv.setUint16(ep+8,64,true);
  const xindex={magic:PAD2_MAGIC,count:1,overwritten:0,mode:8,events:3,eventOverwritten:0,size:xbytes.length};
  const rows=decodePadTrace(xbytes,xindex).trim().split('\\n').slice(1).map(l=>l.split(','));
  const get=(r,k)=>rows[r][rows[0].indexOf(k)];
  if(rows.some(r=>r.length!==rows[0].length)||get(1,'input_velocity_x')!=='-123.5'||
     get(1,'filter_x_float')!=='123.25'||get(2,'ds4_rx')!=='200'||get(2,'ds4_sequence')!=='7'||
     get(3,'haptic_gain_db')!=='-6'||get(3,'haptic_off_us')!=='4000'||get(4,'haptic_complete_len')!=='64')
    throw Error('extended CSV content');
  let badExtended=false;try{decodePadTrace(xbytes,{...xindex,events:2})}catch(e){badExtended=true}
  if(!badExtended)throw Error('invalid extended trace accepted');
  const legacyBytes=ptrBytes;
  ptrBytes=xbytes;await refresh();
  if(padIndex.magic!==PAD2_MAGIC||padIndex.events!==3||$('padExport').disabled)throw Error('extended pad index');
  await $('padExport').onclick();
  if(!padExported.text.includes('OpenPuck PTR2')||!padExported.text.includes('haptic_complete'))throw Error('extended pad export');
  ptrBytes=legacyBytes;await refresh();
  let invalidPad=false;try{decodePadTrace(ptrBytes,{...padIndex,count:1})}catch(e){invalidPad=true}if(!invalidPad)throw Error('bad pad header accepted');
  setLanguage('it');if(translate('Saved trackpad trace: 2 samples · 0 overwritten')!=='Traccia trackpad salvata: 2 campioni · 0 sovrascritti')throw Error('pad status translation');setLanguage('en');
  ptrValid=false;await refresh();if(!$('padExport').disabled||$('padErase').disabled)throw Error('unreadable trace not recoverable');
  await $('padErase').onclick();if(padSaved||ptrSaved||$('padArm').disabled)throw Error('pad erase');
  ptrInterrupted=true;await refresh();if($('padErase').disabled||!$('padExport').disabled)throw Error('interrupted pad status');
  await $('padErase').onclick();if(padInterrupted)throw Error('pad interruption not cleared');
  padFirmware=false;
  await refresh();if(logs.length!==1||logs[0].seq!==7||armed)throw Error('bad list');
  if(automatic||!enhanced||$('auto').textContent!=='Enable automatic capture')throw Error('auto default-off or capability missing');
  oldFirmware=true;await refresh();if(enhanced||!$('auto').disabled||!$('bootsel').disabled)throw Error('old firmware controls enabled');
  oldFirmware=false;await refresh();
  await command(OP.auto,0);await refresh();if(automatic)throw Error('auto disable failed');
  await command(OP.auto,1);await refresh();if(!automatic)throw Error('auto enable failed');
  await command(OP.arm);await refresh();if(!armed)throw Error('arm failed');
  await command(OP.cancel);await refresh();if(armed)throw Error('cancel failed');
  const log=await readLog(logs[0]);if(chunks!==2||!log.text.includes('SETUP bmRequestType=0x80 bRequest=0x06 wValue=0x0100')||!log.text.includes('GET_REPORT id=0x03 type=3 requested=47 returned=47')||!log.text.includes('INPUT WINDOW duration=1000ms queued=250 completed64=249 failed_or_short=1 PS_queued=100')||!log.text.includes('CAPTURE END'))throw Error('decode failed');
  const partial=blob.slice(0,blob.length-16);put32(partial,8,4);if(!decode(partial,{seq:7}).includes('CAPTURE INCOMPLETE')||log.text.includes('CAPTURE INCOMPLETE'))throw Error('partial log status failed');
  const diagnostic=new Uint8Array(16+4*16);const dv=new DataView(diagnostic.buffer);
  dv.setUint32(0,MAGIC,true);dv.setUint32(4,8,true);dv.setUint32(8,4,true);
  for(let i=0;i<4;i++){const p=16+i*16;dv.setUint8(p+4,i===3?8:13+i);dv.setUint8(p+5,i===3?1:4);dv.setUint8(p+6,3);dv.setUint16(p+8,6721,true)}
  const diag=decode(diagnostic,{seq:8});if(!diag.includes('STEAM HOST WINDOW interfaces=4 initialized=1 connected=1 reports=6721')||!diag.includes('core1_max_gap_since_boot_ms=6721')||!diag.includes('HOST COMMANDS')||!diag.includes('GP14 manual save'))throw Error('host diagnostic decode failed');
  dv.setUint8(16+3*16+5,2);if(!decode(diagnostic,{seq:8}).includes('pairing shortcut manual save'))throw Error('shortcut save reason missing');
  dv.setUint8(16+16+4,16);dv.setUint8(16+32+4,17);
  const moved=decode(diagnostic,{seq:8});if(!moved.includes('HOST TIMING host_core=0')||!moved.includes('host_max_task_gap_since_boot_ms=6721')||!moved.includes('HOST COMMANDS host_core=0 host_sample_age_ms=772')||moved.includes('core1_max_gap_since_boot_ms'))throw Error('moved host diagnostic decode failed');
  let rejected=false;try{decode(blob,{seq:8})}catch(e){rejected=true}if(!rejected)throw Error('bad sequence accepted');
  advancedFirmware=true;await refresh();if(!advanced||!savedSwap||$('saveLogs').disabled)throw Error('advanced capability missing');
  if(!$('rightPadSettings').disabled)throw Error('legacy right pad control enabled');
  padFirmware=rightPadFirmware=true;await refresh();if($('rightPadSettings').disabled||savedRightPad!==1)throw Error('right pad default missing');
  $('rightPadDefault').value='0';await $('saveController').onclick();if(savedRightPad!==0||rightPadValue!==0)throw Error('right pad save failed');
  $('rightPadDefault').value='1';await $('saveController').onclick();if(savedRightPad!==1||rightPadValue!==1)throw Error('right pad restore failed');
  padFirmware=rightPadFirmware=false;await refresh();
  if(MODE_MASK!==((1<<1)|(1<<4)|(1<<8)|(1<<9)|(1<<14)))throw Error('unavailable mode in selection');
  mask|=1<<7;await refresh();if(savedMask&(1<<7)||$('mode7').checked)throw Error('retired legacy mode restored');
  $('scope').value='selected';$('mode12').checked=true;$('mode7').checked=true;$('mode8').checked=true;if(selectedMask()&((1<<7)|(1<<12)))throw Error('unavailable mode selected');
  $('armMode').value='7';await $('arm').onclick();if(armed||armTarget===7)throw Error('retired mode armed');
  setLanguage('it');if(translate('Temporarily disabled')!=='Temporaneamente disabilitato'||translate('DualSense (temporarily disabled)')!=='DualSense (temporaneamente disabilitato)')throw Error('retired mode translation missing');setLanguage('en');
  $('scope').value='all';$('duration').value='1';await $('saveLogs').onclick();if(savedMask!==MODE_MASK||!savedLong||!savedSwap)throw Error('all-mode log settings failed');
  $('swap').checked=false;await $('saveController').onclick();if(savedSwap||!savedLong||savedMask!==MODE_MASK)throw Error('layout changed log settings');
  $('armMode').value='4';await $('arm').onclick();if(!armed||armTarget!==4)throw Error('target mode not armed');await command(OP.cancel);await refresh();
  if(!$('dualTouchSettings').disabled||$('saveController').disabled)throw Error('unsupported dual touch control');dualFirmware=true;await refresh();if($('dualTouchSettings').disabled||$('saveController').disabled||savedDualTouch)throw Error('dual touch default');if(!$('crossedLayout').disabled)throw Error('old firmware crossed layout enabled');crossedFirmware=true;await refresh();if($('crossedLayout').disabled)throw Error('crossed layout unavailable');$('dualTouch').value='3';await $('saveController').onclick();if(savedDualTouch!==3||savedSwap||!savedLong||savedMask!==MODE_MASK)throw Error('crossed layout save failed');$('dualTouch').value='2';$('swap').checked=true;await $('saveController').onclick();if(savedDualTouch!==2||!savedSwap||!savedLong||savedMask!==MODE_MASK||!$('controllerFeedback').textContent.includes('saved'))throw Error('combined save or settings isolation');$('dualTouch').value='1';await $('saveController').onclick();if(savedDualTouch!==1||!savedSwap||!savedLong||savedMask!==MODE_MASK)throw Error('shared layout save failed');$('dualTouch').value='0';$('swap').checked=false;await $('saveController').onclick();if(savedDualTouch||savedSwap||!savedLong||savedMask!==MODE_MASK)throw Error('combined disable failed');await $('saveController').onclick();if(!$('controllerFeedback').textContent.includes('No changes'))throw Error('no-op save failed');
  if(!$('gameCubeSettings').disabled)throw Error('old firmware GC enabled');gcFirmware=true;await refresh();if($('gameCubeSettings').disabled||!savedGcSwap)throw Error('GC default');$('gcSwap').checked=false;$('dualTouch').value='3';$('swap').checked=true;await $('saveController').onclick();if(savedGcSwap||!savedSwap||savedDualTouch!==3||!savedLong||savedMask!==MODE_MASK)throw Error('GC atomic save failed');$('duration').value='0';await $('saveLogs').onclick();if(savedGcSwap||!savedSwap||savedDualTouch!==3||savedLong)throw Error('log changed GC');
  if(!$('saveHaptics').disabled)throw Error('legacy firmware haptics enabled');
  hapticFirmware=true;await refresh();if($('saveHaptics').disabled||savedLeftHaptic!==5||savedRightHaptic!==5)throw Error('haptic default');
  $('leftHaptic').checked=false;$('leftHapticLevel').value='1';$('rightHapticLevel').value='3';await $('saveHaptics').onclick();
  if(savedLeftHaptic!==1||savedRightHaptic!==7||savedGcSwap||!savedSwap||savedDualTouch!==3||savedLong)throw Error('haptic save or settings isolation');
  const hapticToken=token;await $('saveHaptics').onclick();if(token!==hapticToken)throw Error('haptic no-op sent report');
  if(!$('hapticModeSettings').disabled)throw Error('legacy mode controls enabled');
  hapticModeFirmware=true;await refresh();if($('hapticModeSettings').disabled||savedHapticModes!==7)throw Error('mode default');
  for(let m=0;m<8;m++){
   hapticModeIds.forEach((id,i)=>$(id).checked=!!(m&(1<<i)));
   await $('saveHaptics').onclick();
   if(hapticMask!==m||savedHapticModes!==m||savedLeftHaptic!==1||savedRightHaptic!==7||savedGcSwap||!savedSwap||savedDualTouch!==3||savedLong)throw Error('mask save or isolation');
   await refresh();if(hapticModeIds.some((id,i)=>$(id).checked!==!!(m&(1<<i))))throw Error('mask restore');
  }
  $('hapticMouse').checked=false;await $('saveHaptics').onclick();const modeToken=token;await $('saveHaptics').onclick();if(token!==modeToken)throw Error('mask no-op');
  setLanguage('it');if(translate('Enable haptics in')!=='Attiva il feedback aptico in'||savedHapticModes!==6)throw Error('mode translation or state');
  setLanguage('it');if(translate('Trackpad haptics')!=='Feedback aptico dei trackpad')throw Error('haptic translation');setLanguage('en');
  const live=await command(OP.preview);showInput(live);if(!$('leftValues').textContent.includes('-12345')||$('rightContact').visibility!=='visible'||$('triggerValues').textContent!=='10 / 20')throw Error('preview rendering failed');put32(live,5,(1<<26)|(1<<15));showInput(live);if(!indicators[0].classList.pressed||indicators[1].classList.pressed)throw Error('L3 lit pad');put32(live,5,(1<<26)|(1<<25)|(1<<15));showInput(live);if(!indicators[0].classList.pressed||!indicators[1].classList.pressed)throw Error('simultaneous pad click lost');put32(live,5,0);live[37]=255;live[38]=80;showInput(live);if(indicators[2].classList.pressed||indicators[3].classList.pressed||!analogIndicators.every(x=>x.classList.pressed)||$('triggerClicks').textContent!=='Released / Released')throw Error('analog travel lit digital trigger');
  put32(live,5,1<<27);live[37]=0;showInput(live);if(!indicators[2].classList.pressed||indicators[3].classList.pressed||analogIndicators[0].classList.pressed||$('triggerClicks').textContent!=='Pressed / Released')throw Error('left digital click not independent');
  put32(live,5,1<<23);live[38]=255;showInput(live);if(indicators[2].classList.pressed||!indicators[3].classList.pressed||!analogIndicators[1].classList.pressed||$('triggerClicks').textContent!=='Released / Pressed')throw Error('right digital click not independent');
  put32(live,5,(1<<27)|(1<<23));showInput(live);if(!indicators[2].classList.pressed||!indicators[3].classList.pressed||$('triggerClicks').textContent!=='Pressed / Pressed')throw Error('simultaneous digital clicks lost');
  // Reserved zero from old firmware is not an empty battery.
  live[39]=0;showInput(live);if($('batteryValue').textContent!=='Unavailable'||$('batteryFill').width!=='0')throw Error('legacy battery');
  for(let pct=0;pct<=100;pct++){
   live[39]=pct+1;showInput(live);
   if($('batteryValue').textContent!==pct+'%'||Number($('batteryFill').width)!==208*pct/100)throw Error('battery percent or fill');
  }
  live[39]=102;showInput(live);if($('batteryValue').textContent!=='Unavailable')throw Error('invalid battery');
  setLanguage('it');showInput(live);if($('batteryValue').textContent!=='Non disponibile'||translate('Battery')!=='Batteria')throw Error('battery localization');
  setLanguage('en');live[39]=71;showInput(live);
  live[4]=0;showInput(live);if($('batteryValue').textContent!=='Unavailable'||$('batteryFill').width!=='0')throw Error('disconnected battery');
  live[4]=1;showInput(live);showBattery(null);if($('batteryValue').textContent!=='Unavailable')throw Error('failed preview battery');
  showInput(null);if($('batteryValue').textContent!=='Unavailable'||$('batteryFill').width!=='0')throw Error('stale battery');
  showInput(null);if($('rightContact').visibility!=='hidden'||indicators.some(x=>x.classList.pressed)||analogIndicators.some(x=>x.classList.pressed)||$('triggerClicks').textContent!=='—')throw Error('preview stale contact or trigger');
  if(authSupported||!$('authUpload').disabled)throw Error('unsupported auth enabled');
  authFirmware=true;await refresh();if(!authSupported||$('authUpload').disabled||!$('authDelete').disabled)throw Error('auth controls');
  const dropFiles=[{name:'sig.bin',size:256},{name:'key.pem',size:1704},{name:'serial.txt',size:16},{name:'password.jpg',size:123}];
  const classified=classifyAuthDrop(dropFiles);if(classified.found.size!==3||classified.ignored!==1)throw Error('drop classification');
  let prevented=false,stopped=false;const event={preventDefault(){prevented=true},stopPropagation(){stopped=true},dataTransfer:{files:dropFiles,types:['Files']}};
  $('authDrop').ondrop(event);if(!prevented||!stopped||$('authKey').files[0]!==dropFiles[1]||$('authSerial').files[0]!==dropFiles[2]||$('authSignature').files[0]!==dropFiles[0]||!$('authDropStatus').textContent.includes('3/3')||!$('authDropStatus').textContent.includes('ignored: 1')||authBytes!==null)throw Error('drop did not select files locally');
  $('authDrop').ondrop({...event,dataTransfer:{files:[dropFiles[1],{name:'other.pem',size:1704}]}});if(!$('authDropStatus').textContent.includes('Multiple files')||$('authKey').files[0]!==dropFiles[1])throw Error('duplicate not rejected');
  busy=true; $('authDrop').ondrop({...event,dataTransfer:{files:[{name:'other.pem',size:100}]}});busy=false;if($('authKey').files[0]!==dropFiles[1])throw Error('busy drop accepted');
  $('authDrop').ondrop({...event,dataTransfer:{files:[{name:'replacement.pem',size:1704}]}});if($('authKey').files[0].name!=='replacement.pem'||$('authSerial').files[0]!==dropFiles[2])throw Error('single drop replaced other inputs');
  const globalBefore=$('status').textContent;
  $('authSignature').files=[{name:'sig.bin',size:255}];authSelectionStatus();
  if(!$('authFeedback').textContent.includes('sig.bin')||!$('authFeedback').textContent.includes('255 byte')||!$('authFeedback').textContent.includes('256 byte')||$('authFeedback').hidden)throw Error('missing local size feedback');
  await $('authUpload').onclick();
  if($('status').textContent!==globalBefore||!$('authFeedback').textContent.includes('sig.bin')||$('authSignature').files[0].size!==255||!$('authDelete').disabled||authBytes!==null)throw Error('invalid upload feedback or selection lost');
  $('authSignature').files=[dropFiles[0]];authSelectionStatus();
  if(!$('authFeedback').hidden||!$('authDropStatus').textContent.includes('256 byte'))throw Error('corrected file status stale');
  // Ephemeral locally generated test key, never saved or included in artifacts.
  const pair=generateKeyPairSync('rsa',{modulusLength:2048});
  const textFile=t=>({size:t.length,async text(){return t}});
  const serial=textFile('0123456789abcdef0123456789abcdef\\n');
  const signature={size:256,async arrayBuffer(){return new Uint8Array(256).buffer}};
  for(const type of ['pkcs1','pkcs8']){
   const pem=textFile(pair.privateKey.export({type,format:'pem'}));
   const bundle=await parseAuthFiles(pem,serial,signature);
   if(u32(bundle,0)!==0x3143504f||u32(bundle,4)<512)throw Error('bad normalized bundle');
   await uploadAuth(bundle);if(bundle.some(Boolean)||!stored)throw Error('upload/wipe failed');
  }
  const testPem=textFile(pair.privateKey.export({type:'pkcs8',format:'pem'}));
  for(const sample of ['0123456789abcdef','0123456789ABCDEF\\r\\n']){
   const shortBundle=await parseAuthFiles(testPem,textFile(sample),signature);
   const expected=[0,0,0,0,0,0,0,0,1,35,69,103,137,171,205,239];
   if(!expected.every((v,i)=>shortBundle[8+i]===v))throw Error('incorrect short serial encoding');
   shortBundle.fill(0);
  }
  const longBundle=await parseAuthFiles(testPem,serial,signature);
  if(longBundle[8]!==1||longBundle[15]!==239||longBundle[16]!==1||longBundle[23]!==239)throw Error('incorrect long serial encoding');
  longBundle.fill(0);
  for(const invalid of ['a'.repeat(15),'a'.repeat(17),'z'.repeat(16),'a'.repeat(31),'a'.repeat(33)]){
   let invalidRejected=false;try{await parseAuthFiles(testPem,textFile(invalid),signature)}catch{invalidRejected=true}if(!invalidRejected)throw Error('invalid serial accepted');
  }
  await refresh();if(!authStored||$('authDelete').disabled)throw Error('stored status absent');
   if(!$('authState').textContent.includes('firmware does not implement authentication yet.'))throw Error('legacy auth status incorrect');
   authBackendFirmware=true;await refresh();if($('authState').textContent!=='PS4 credentials installed successfully. Authentication is performed automatically when connected to a PS4.')throw Error('current auth status incorrect');
  let badSerial=false;try{await parseAuthFiles(textFile(pair.privateKey.export({type:'pkcs8',format:'pem'})),textFile('z'.repeat(32)),signature)}catch{badSerial=true}if(!badSerial)throw Error('invalid serial accepted');
  await command(OP.authErase);await refresh();if(authStored)throw Error('erase failed');
  await command(OP.bootsel);if(!bootRequested)throw Error('BOOTSEL failed');
  // Switching the language must not send a HID command or reset the device.
  const oldDevice=dev, oldMask=savedMask, oldToken=token;
  if(translate('Hold for 1 full second')!=='Hold for 1 full second')throw Error('English pairing hold text');
  setLanguage('it');controls();
  if(translate('Hold for 1 full second')!=='Tieni premuto per un secondo intero'||translate('Enter WebHID pairing mode')!=='Entra in modalità pairing WebHID')throw Error('Italian pairing guide');
  if(!$('pairingGuide').hidden)throw Error('pairing guide visible when connected');
  if(translate('No credentials stored.')!=='Nessuna credenziale salvata.'||
     translate('Pressed / Released')!=='Premuto / Rilasciato'||
     translate('Pico connected · 2/3 log · capture armed')!=='Pico connesso · 2/3 log · registrazione predisposta')throw Error('Italian status translation');
  if(dev!==oldDevice||savedMask!==oldMask||token!==oldToken)throw Error('language changed device state');
  setLanguage('en');controls();
  if(translate('Pressed / Released')!=='Pressed / Released')throw Error('English restore');
  dev=null;controls();if($('pairingGuide').hidden)throw Error('pairing guide hidden after disconnect');
  return true;
 })()`,ctx).then(x=>assert.equal(x,true));
 console.log('WebHID UI: mock list, arm/cancel, automatic toggle, BOOTSEL, legacy compatibility, chunk read and decoding passed');
})().catch(e=>{console.error(e);process.exitCode=1});
