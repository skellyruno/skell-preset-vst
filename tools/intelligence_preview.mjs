#!/usr/bin/env node
// Offline developer preview only. Never loads a plugin or modifies project state.
import {execFileSync} from 'node:child_process';
import {readFileSync} from 'node:fs';
import {resolve,dirname} from 'node:path';
import {fileURLToPath,pathToFileURL} from 'node:url';
const CORE_COMMIT='4655972059a93f5f359e837bf3f670ae6070679f';
const here=dirname(fileURLToPath(import.meta.url));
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
 console.log(JSON.stringify({schema:'skell.intelligence.preview',version:1,coreCommit:head,ready:false,catalog,...draft},null,2));
}catch(e){console.error(e.message);process.exitCode=1;}
