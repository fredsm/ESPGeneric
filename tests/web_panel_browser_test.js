"use strict";
const assert=require("node:assert/strict"), fs=require("node:fs"), vm=require("node:vm");
const html=fs.readFileSync(process.argv[2],"utf8");
const script=html.split("<script>")[1].split("</script>")[0];
const token={value:""},status={textContent:""},result={textContent:""},lock={};
const buttons=[{dataset:{op:"1"},textContent:"Capabilities"},{dataset:{op:"2",arg:"5"},textContent:"Target"}];
let sent=[],reply;
const context={document:{getElementById:id=>({token,status,result,lock})[id],querySelectorAll:()=>buttons},
 addEventListener(){},TextDecoder,Uint8Array,DataView,AbortController,Date,setTimeout,clearTimeout,
 fetch:async(url,options)=>{sent.push({url,options});return reply}};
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
 reply={status:401,ok:false};await buttons[0].onclick();assert.equal(token.value,"");assert.match(status.textContent,/rejected/);
 token.value=valid;lock.onclick();assert.equal(token.value,"");assert.equal(result.textContent,"No data loaded.");
})().catch(e=>{console.error(e);process.exitCode=1});
