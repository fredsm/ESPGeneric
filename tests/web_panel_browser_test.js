"use strict";
const assert=require("node:assert/strict"), fs=require("node:fs"), vm=require("node:vm");
const html=fs.readFileSync(process.argv[2],"utf8");
const script=html.split("<script>")[1].split("</script>")[0];
const token={value:""},status={textContent:""},result={textContent:""},lock={};
const buttons=[{dataset:{op:"1"},textContent:"Capabilities"},{dataset:{op:"2",arg:"5"},textContent:"Target"},
 {dataset:{op:"10"},textContent:"Available tools"},{dataset:{op:"11",arg:"1"},textContent:"Run uptime"},
 {dataset:{op:"12"},textContent:"Storage"}];
if(html.includes('data-op="22"'))buttons.push({dataset:{op:"22"},textContent:"Firmware update status"});
let sent=[],reply,fetchError=false,lateAbort=false;
const context={document:{getElementById:id=>({token,status,result,lock})[id],querySelectorAll:()=>buttons},
 addEventListener(){},TextDecoder,Uint8Array,DataView,AbortController,Date,setTimeout,clearTimeout,
 fetch:async(url,options)=>{sent.push({url,options});if(fetchError)throw Error("Lost link");if(lateAbort)token.oninput();return reply}};
vm.runInNewContext(script,context);
const valid="11".repeat(32);
function response(op,payload,code=0){const data=new Uint8Array([1,code,op,0,0,0,0,0,payload.length,...payload]);return {ok:true,status:200,headers:{get:()=>"application/octet-stream"},arrayBuffer:async()=>data.buffer}}
(async()=>{
 await buttons[0].onclick();assert.equal(sent.length,0);
 token.value=valid;reply=response(1,new Uint8Array(16));await buttons[0].onclick();
 assert.equal(sent[0].url,"/api/v1");assert.equal(sent[0].options.headers.Authorization,"Bearer "+valid);
 assert.deepEqual([...sent[0].options.body],[1,1,0,0]);assert.match(result.textContent,/Silicon: 0x00000000/);
 reply=response(2,Buffer.from("esp32p4"));await buttons[1].onclick();
 assert.deepEqual([...sent[1].options.body],[1,2,0,1,5]);assert.equal(result.textContent,"esp32p4");
 reply=response(1,[],3);await buttons[0].onclick();assert.match(status.textContent,/Not available/);
 reply=response(2,[0]);await buttons[0].onclick();assert.match(status.textContent,/Invalid API response/);
 const before=sent.length;await buttons[3].onclick();assert.equal(sent.length,before);
 reply=response(10,[1,1,0,6]);await buttons[2].onclick();assert.match(result.textContent,/Uptime seconds: Ready/);
 const run=new Uint8Array(20);const v=new DataView(run.buffer);v.setUint32(0,1,true);v.setUint16(4,1,true);run[6]=4;run[7]=3;v.setUint32(8,123,true);
 reply=response(11,run);await buttons[3].onclick();assert.deepEqual([...sent.at(-1).options.body],[1,11,0,2,1,0]);assert.match(result.textContent,/Result: 123/);
 fetchError=true;await buttons[3].onclick();assert.match(status.textContent,/Refresh tools/);assert.equal(buttons[3].disabled,true);
 fetchError=false;const failed=sent.length;await buttons[3].onclick();assert.equal(sent.length,failed);
 reply=response(10,[2,1,0,6,1,0,6]);await buttons[2].onclick();assert.equal(buttons[3].disabled,true);assert.match(status.textContent,/Invalid tool descriptor/);
 reply=response(10,[1,1,0,6]);await buttons[2].onclick();assert.equal(buttons[3].disabled,false);
 reply=response(11,run);lateAbort=true;await buttons[3].onclick();lateAbort=false;assert.equal(buttons[3].disabled,true);assert.equal(result.textContent,"No data loaded.");
 reply=response(12,[0]);await buttons[4].onclick();assert.match(result.textContent,/No configured volumes/);
 if(buttons.length===6){
  const ota=new Uint8Array(32);ota[0]=1;ota[1]=1;ota[2]=6;ota[3]=1;ota[5]=1;ota[7]=1;
  reply=response(22,ota);await buttons[5].onclick();assert.deepEqual([...sent.at(-1).options.body],[1,22,0,0]);assert.match(result.textContent,/Activated/);assert.match(result.textContent,/Restart required: yes/);
  ota[8]=1;reply=response(22,ota);await buttons[5].onclick();assert.match(status.textContent,/Invalid firmware status/);
  if(process.argv[3]){
   // Replay the exact API responses captured by the paired owner-task test.
   const frames=fs.readFileSync(process.argv[3]);
   assert.equal(frames.length,5*41);
   for(const [i,state] of ["Idle","Staged","Staged","Staged","Activated"].entries()){
    const wire=Uint8Array.from(frames.subarray(i*41,(i+1)*41));
    reply={...response(22,[]),arrayBuffer:async()=>wire.buffer};
    await buttons[5].onclick();
    assert.ok(result.textContent.includes("State: "+state),result.textContent);
    assert.ok(result.textContent.includes("Restart required: "+(state==="Activated"?"yes":"no")));
    if(i)assert.match(result.textContent,/Written: 2064 \/ 2064 bytes/);
   }
  }
 }
 reply={status:401,ok:false};await buttons[0].onclick();assert.equal(token.value,"");assert.match(status.textContent,/rejected/);
 token.value=valid;lock.onclick();assert.equal(token.value,"");assert.equal(result.textContent,"No data loaded.");
 assert.equal(buttons[3].disabled,true);
})().catch(e=>{console.error(e);process.exitCode=1});
