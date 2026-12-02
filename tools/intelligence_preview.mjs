#!/usr/bin/env node
// Offline developer preview only. Never loads a plugin or modifies project state.
import {execFileSync} from 'node:child_process';
import {readFileSync} from 'node:fs';
import {resolve,dirname} from 'node:path';
import {fileURLToPath,pathToFileURL} from 'node:url';
const CORE_COMMIT='24c93a408b3b7ff598fdcb2370fae8fef5d8867a';
const here=dirname(fileURLToPath(import.meta.url));
import {seedFor,parameterCandidates} from './intelligence_parameters.mjs';
const sourceBlobs={
  "Source/PluginProcessor.cpp": "128825d92c0f2ccd9887321aff60dce81a151f86",
  "Source/PluginProcessor.h": "e732e6a84292f53c7251de4f9241cca516915762",
  "Source/chain/EffectRegistry.h": "af317e7bf7138630e413468ed08e1c6a4f651304",
  "Source/chain/PresetPackage.cpp": "76bb6690d78bcd91e27ae14441c61ef7cdd9ccc0",
  "Source/chain/PresetPackage.h": "89bf7b0e3df1ab945da5e6f8b868654564faad97"
};
try {
 const [coreRoot,prompt]=process.argv.slice(2);
 if(!coreRoot||!prompt)throw Error('usage: node tools/intelligence_preview.mjs /path/to/pinned-core "prompt"');
 const root=resolve(coreRoot);
 const head=execFileSync('git',['-C',root,'rev-parse','HEAD'],{encoding:'utf8',timeout:10000}).trim();
 if(head!==CORE_COMMIT)throw Error('SkellCore revision must be '+CORE_COMMIT);
 const dirty=execFileSync('git',['-C',root,'status','--porcelain','--','tools/intelligence'],{encoding:'utf8',timeout:10000});
 if(dirty.trim())throw Error('SkellCore intelligence worker has local changes');
 const {presetRegistryCatalog,generatePlans}=await import(pathToFileURL(resolve(root,'tools/intelligence/core.mjs')).href);
 const catalog=presetRegistryCatalog(readFileSync(resolve(here,'../Source/chain/EffectRegistry.h'),'utf8'));
 if(!catalog.length)throw Error('No supported stable effect IDs found');
 const draft=generatePlans({prompt,catalog,maxCandidates:3});
 for(const [path,expected] of Object.entries(sourceBlobs)){
 const actual=execFileSync('git',['-C',resolve(here,'..'),'hash-object','--path='+path,path],{encoding:'utf8',timeout:10000}).trim();
 if(actual!==expected)throw Error('Re-audit parameter mapping after source change: '+path);
 }
 const mappedCatalog=catalog.filter(e=>seedFor(Number(e.id.split(':')[1]),prompt)!==null);
 const mappedDraft=generatePlans({prompt,catalog:mappedCatalog,maxCandidates:3,maxStages:10});
 const seeds=parameterCandidates(mappedDraft,prompt);
 console.log(JSON.stringify({parameterCandidates:seeds,mappedMissing:mappedDraft.missing,sourceBlobs,schema:'skell.intelligence.preview',version:1,coreCommit:head,ready:false,catalog,...draft},null,2));
}catch(e){console.error(e.message);process.exitCode=1;}
