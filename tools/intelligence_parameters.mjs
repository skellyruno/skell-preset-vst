function seedFor(type,prompt,variant=0){
 const text=prompt.toLowerCase(),v=Math.min(2,Math.max(0,variant)),lerp=(x,min,max)=>(x-min)/(max-min),p=Array(16).fill(.5);
 let wet=1,values=[];
 switch(type){
 case 1:{
  const dark=/\b(dark|muffled|harsh|harshness)\b/.test(text)||/\b(?:less|reduce|cut)\s+(?:highs|brightness|air|treble)\b/.test(text);
  const bright=!dark&&/\b(bright|brightness|air|airy)\b/.test(text);
  const warm=!dark&&!bright&&/\b(warm|warmth)\b/.test(text);
  const hz=dark?3200:bright?3600:350,db=dark?-1.5-v*.5:bright?1+v*.5:warm?1+v*.3:0;
  values=[Math.log(hz/40)/Math.log(300),lerp(db,-12,12),lerp(.85,.3,7.3),lerp(65+v*5,20,270)];break;}
 case 2:values=[lerp(-18-v*2,-48,-6),lerp(2.5+v*.35,1,12),lerp(20,2,100),lerp(120,20,500),.5];break;
 case 3:values=[lerp(Math.pow(10,-1.5/20),.12,.99),0];break;
 case 4:values=[lerp(-55+v*3,-75,-5),lerp(150,40,640),35/120,4/8];wet=.8;break;
 case 5:values=[(2.4+v*.9)/24,.5];wet=.12+v*.04;break;
 case 6:values=[lerp(1.0+v*.25,.15,6.15),lerp(.55,.12,.92)];wet=.10+v*.035;break;
 case 7:values=[lerp(230+v*45,55,905),(.23+v*.04)/.8,lerp(5500,500,18000)];wet=.12+v*.04;break;
 case 11:values=[lerp(6500,3500,11500),lerp(-30-v*2,-53,-14),lerp(4+v,2,22),lerp(90,35,280)];break;
 case 16:values=[(1.15+v*.10)/2,lerp(120,60,400),.5,.75];wet=.75;break;
 case 19:values=[lerp(-20-v*2,-55,-2),lerp(2.5+v*.35,1,12),6/18,lerp(140,40,450)];break;
 case 20:values=[lerp(.24,.08,3.98),lerp(3,1,11),lerp(3,2,5),.5];wet=.10+v*.035;break;
 default:return null;
 }
 if(!values.every(x=>Number.isFinite(x)&&x>=0&&x<=1)||wet<0||wet>1)throw Error("invalid normalized seed");
 values.forEach((x,i)=>p[i]=x);
 return {params:p,wet};
}

function parameterCandidates(draft,prompt){
 if(!draft||!Array.isArray(draft.plans)||draft.plans.length>8||typeof prompt!=="string")throw Error("invalid draft");
 const out=[],seen=new Set();
 for(const plan of draft.plans){
  if(!/^candidate-[1-8]$/.test(plan.id)||!Array.isArray(plan.stages)||plan.stages.length<1||plan.stages.length>16||!Array.isArray(plan.unresolved))throw Error("invalid chain");
  if(plan.unresolved.length)continue;
  for(let v=0;v<3;v++){
   const used=new Set(),chain=[];let supported=true;
   for(const stage of plan.stages){
    const m=/^skellpreset:([1-9][0-9]*)$/.exec(stage.effectId||"");
    if(!m||used.has(stage.effectId)||stage.requiresParameterMapping!==true){supported=false;break;}
    used.add(stage.effectId);const type=Number(m[1]),seed=seedFor(type,prompt,v);
    if(!seed){supported=false;break;}
    chain.push({slotId:chain.length,type,enabled:true,...seed});
   }
   if(!supported)continue;
   const k=JSON.stringify(chain);if(seen.has(k))continue;seen.add(k);
   const activeSlotCount=Math.max(10,chain.length);
   while(chain.length<16)chain.push({slotId:chain.length,type:0,enabled:false,wet:1,params:Array(16).fill(.5)});
   const id=plan.id+"-seed-"+(v+1);
   out.push({id,approval:"experimental-unrendered",requiresMeasuredRender:true,document:{schemaVersion:2,name:"Intelligence "+id,author:"Skell Audio",bank:"Intelligence Experiments",activeSlotCount,globals:{mode:1,inputDb:0,mix:1,outputDb:-3,macros:Array(8).fill(.5)},chain}});
  }
 }
 return out;
}

function mappingTests(){
 let passed=0;const check=(x,msg)=>{if(!x)throw Error(msg);passed++;};
 for(const type of [1,2,3,4,5,6,7,11,16,19,20])for(let v=0;v<3;v++){const s=seedFor(type,"warm wide rap vocal",v);check(s.params.length===16&&s.params.every(x=>x>=0&&x<=1)&&s.wet>=0&&s.wet<=1,"bounded "+type);}
 check(seedFor(99,"test")===null,"unmapped");
 check(seedFor(1,"dark vocals").params[1]<.5,"dark cut");
 check(seedFor(1,"bright vocals").params[1]>.5,"bright boost");
 check(seedFor(1,"less brightness").params[1]<.5,"corrective EQ");
 check(Math.abs(1+11*seedFor(2,"vocal").params[1]-2.5)<1e-8,"ratio");
 check(Math.abs(55+850*seedFor(7,"delay").params[0]-230)<1e-8,"delay ms");
 check(Math.abs(20*Math.log10(.12+.87*seedFor(3,"limiter").params[0])+1.5)<1e-8,"limiter ceiling");
 const plan={plans:[{id:"candidate-1",unresolved:[],stages:[{effectId:"skellpreset:1",requiresParameterMapping:true},{effectId:"skellpreset:2",requiresParameterMapping:true}]}]};
 const out=parameterCandidates(plan,"vocal");
 check(out.length===3,"three alternatives");
 check(out[0].document.chain.length===16&&out[0].document.chain[2].type===0&&!out[0].document.chain[2].enabled,"empty slots");
 check(out.every(x=>x.approval==="experimental-unrendered"&&x.requiresMeasuredRender),"no promotion");
 check(parameterCandidates({plans:[{...plan.plans[0],unresolved:["delay"]}]},"vocal").length===0,"unresolved blocked");
 check(parameterCandidates({plans:[{...plan.plans[0],stages:[{effectId:"skellpreset:999",requiresParameterMapping:true}]}]},"vocal").length===0,"unmapped blocked");
 check(parameterCandidates({plans:[{id:"candidate-1",unresolved:[],stages:[{effectId:"skellpreset:3",requiresParameterMapping:true}]}]},"limiter").length===1,"identical seeds deduplicated");
 return {passed,failed:0};
}

export {seedFor,parameterCandidates,mappingTests};
