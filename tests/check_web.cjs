const assert=require("node:assert/strict");
const fs=require("node:fs");
const path=require("node:path");
const vm=require("node:vm");
const page=fs.readFileSync(path.join(__dirname,"../sketch_sep23a2.ino"),"utf8").split('R"HTML(')[1].split(')HTML"')[0];
const script=page.split("<script>")[1].split("</script>")[0];
class Element {
 constructor(tag){this.tag=tag;this.nodes=[];this.attributes={};this.textContent="";this.checked=false;}
 setAttribute(key,value){this.attributes[key]=value}
 focus(){this.focused=true}
 append(...children){this.nodes.push(...children)}
 replaceChildren(...children){this.nodes=children}
 querySelectorAll(){return this.nodes.flatMap(row=>row.nodes.filter(x=>x.type==="text"))}
}
const elements=new Map([...page.matchAll(/ id="([^"]+)"/g)].map(m=>[m[1],new Element()]));
const el=id=>{assert.ok(elements.has(id),id);return elements.get(id)};
let data={time:"23:32",ip:"192.168.0.180",wifi:true,ntp:true,hardware:true,auto:true,
 manual:false,sleepEnabled:true,wakeEnabled:false,sleepMinute:250,wakeMinute:1420,slotLimit:12,
 slots:[{minute:1439,enabled:true},{minute:119,enabled:false}],ntpTarget:"--",ntpSource:"SIRIM",
 ntpServer:"ntp1.sirim.my",saved:true,tx:"WAIT SCHEDULE",shutdown:"18/11/2026 04:10:00 AM",
 wakeup:"Auto Wakeup OFF",bootInfo:"POWER_ON",started:0,aborted:0};
let log=[{time:"--",type:"Boot",message:"POWER_ON"}, {time:"23:32",type:"NTP",message:'<tag> "test"'}];
let pending,offline=false,preventSave=false;
const posts=[];
const ctx={document:{getElementById:el,createElement:tag=>new Element(tag)},AbortController,URLSearchParams,
 setTimeout,clearTimeout,setInterval:()=>{},fetch:async(url,opts)=>{
  if(offline)throw Error("offline");
  if(url==="/api/status")return pending || {ok:true,json:async()=>({...data})};
  if(url==="/api/log")return {ok:true,json:async()=>({saved:true,entries:log})};
  assert.equal(url,"/api/control");
  assert.equal(opts.method,"POST");
  assert.equal(opts.headers["X-MB6-Token"],"__TOKEN__");
  const form=Object.fromEntries(new URLSearchParams(opts.body));posts.push(form);
  if(preventSave)return {ok:false,text:async()=>"Save failed"};
  if(form.cmd==="config"){
   const minute=t=>Number(t.slice(0,2))*60+Number(t.slice(3));
   data={...data,auto:form.auto==="1",sleepEnabled:form.sleepOn==="1",wakeEnabled:form.wakeOn==="1",
    sleepMinute:minute(form.sleep),wakeMinute:minute(form.wake),
    slots:form.slots?form.slots.split(",").map(s=>({minute:minute(s.slice(1)),enabled:s[0]==="1"})):[]};
  }else if(form.cmd==="stop")data.auto=false;
  return {ok:true,text:async()=>"Saved"};
 }};
vm.createContext(ctx);vm.runInContext(script,ctx);
const run=s=>vm.runInContext(s,ctx);
const tick=()=>new Promise(r=>setImmediate(r));
const event={preventDefault(){}};
(async()=>{
 await tick();
 assert.equal(el("tx").textContent,"WAIT SCHEDULE");
 assert.equal(el("slots").nodes.length,2);
 assert.equal(el("bootInfo").textContent,"POWER_ON");
 el("tabConfig").onclick();
 assert.equal(el("panelStatus").hidden,true);assert.equal(el("panelConfig").hidden,false);
 assert.equal(el("tabConfig").attributes["aria-selected"],"true");
 el("addSlot").onclick();
 let newTime=el("slots").querySelectorAll()[2];
 newTime.value="23:99";newTime.oninput();
 await el("settings").onsubmit(event);assert.equal(posts.length,0);
 assert.match(el("message").textContent,/HH:MM/);
 newTime.value="01:59";newTime.oninput();
 await el("settings").onsubmit(event);assert.equal(posts.length,0);
 assert.match(el("message").textContent,/berbeza/);
 newTime.value="05:42";newTime.oninput();
 const added=el("slots").nodes[2].nodes[0].nodes[0];added.checked=true;added.onchange();
 el("sleepTime").value="05:55";el("sleepTime").oninput();
 el("wakeTime").value="22:10";el("wakeTime").oninput();
 el("autoWake").checked=true;el("autoWake").onchange();
 await run("refresh()");
 assert.strictEqual(el("slots").querySelectorAll()[2],newTime);
 assert.equal(el("sleepTime").value,"05:55");
 preventSave=true;await el("settings").onsubmit(event);
 assert.equal(el("message").textContent,"Save failed");
 assert.equal(el("editState").textContent,"Perubahan belum disimpan.");
 preventSave=false;
 let resolve;pending=new Promise(r=>{resolve=r});const oldPoll=run("refresh()");await tick();
 await el("settings").onsubmit(event);
 assert.deepEqual(posts.at(-1),{cmd:"config",auto:"1",sleepOn:"1",wakeOn:"1",sleep:"05:55",wake:"22:10",slots:"123:59,001:59,105:42"});
 resolve({ok:true,json:async()=>({...data,sleepMinute:250})});pending=null;await oldPoll;
 assert.equal(el("sleepTime").value,"05:55");
 await run("refresh()");
 const inputs=el("slots").nodes.map(x=>x.nodes[0].nodes[0]);
 for(const input of inputs){input.checked=false;input.onchange()}
 assert.equal(el("auto").disabled,true);assert.equal(el("auto").checked,false);
 // Removing the final row serializes an explicitly empty schedule.
 while(el("slots").nodes.length)el("slots").nodes[0].nodes[2].onclick();
 await el("settings").onsubmit(event);assert.equal(posts.at(-1).slots,"");
 assert.equal(posts.at(-1).auto,"0");
 el("tabConfig").onkeydown({key:"ArrowRight",preventDefault(){}});
 await tick();
 assert.equal(el("panelLog").hidden,false);assert.equal(el("tabLog").focused,true);
 assert.equal(el("logList").nodes.length,2);
 assert.equal(el("logList").nodes[1].nodes[1].textContent,'<tag> "test"');
 offline=true;await run("refresh()");assert.equal(el("fields").disabled,true);
 await run("refreshLog()");assert.match(el("logState").textContent,/Offline/);
 offline=false;await run("refresh()");assert.equal(el("fields").disabled,false);
 assert.equal(/sleep_test|60s TEST/.test(page),false);
 console.log("PASS: tabs and keyboard navigation, slot add/remove/validation, protected saves, poll races, draft preservation, log and offline handling.");
})().catch(err=>{console.error(err);process.exitCode=1});
