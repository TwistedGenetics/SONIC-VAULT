// node render.mjs [state...]: every state at three sizes into png/. Reports text that is cut or outside the window.
import {createRequire} from 'module';import {fileURLToPath} from 'url';import path from 'path';
const {chromium}=createRequire('/opt/node22/lib/node_modules/')('playwright');
const dir=path.dirname(fileURLToPath(import.meta.url));
const states=process.argv.length>2?process.argv.slice(2):['filter-new','shaper-new','normal','pending','over','output-over','question','turned-down','refused','refused-range','original'];
const sizes=[['smallest-1220x748',1220,748,1],['full-1680x1014',1680,1014,1],['115-percent-1680x1014',1461,882,1.15]];
const b=await chromium.launch({executablePath:'/usr/bin/google-chrome'});let bad=0;
for(const [n,w,h,k] of sizes){const c=await b.newContext({viewport:{width:w,height:h},deviceScaleFactor:k}),p=await c.newPage();
for(const s of states){await p.goto('file://'+dir+'/editor.html?state='+s);await p.evaluate(()=>document.fonts.ready);const f=await p.evaluate(()=>faults());bad+=f.length;await p.screenshot({path:`${dir}/png/${s}--${n}.png`});console.log(s,n,f.length?f:'ok')}}
{const c=await b.newContext({viewport:{width:1220,height:748}}),p=await c.newPage();await p.goto('file://'+dir+'/editor.html?state=over&lines=1');await p.evaluate(()=>document.fonts.ready);const f=await p.evaluate(()=>faults());bad+=f.length;console.log('all lines',f.length?f:'ok');await p.screenshot({path:dir+'/png/over--smallest-with-every-line.png'})}
{const c=await b.newContext({viewport:{width:1220,height:900}}),p=await c.newPage();await p.goto('file://'+dir+'/lines.html');await p.evaluate(()=>document.fonts.ready);const f=await p.evaluate(()=>[...document.querySelectorAll('.peak')].filter(e=>e.scrollWidth>e.clientWidth).map(e=>'cut: '+e.textContent));bad+=f.length;console.log('lines',f.length?f:'ok');await p.screenshot({path:dir+'/png/lines.png',fullPage:true})}
await b.close();process.exit(bad?1:0);
