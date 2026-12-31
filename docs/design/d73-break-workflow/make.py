#!/usr/bin/env python3
"""Writes the four mock-up pages and renders each at 1220 x 748 and 1680 x 1014 (headless Chrome). Fails when text is under
16 px, is cut off, or leaves the window. The waveform is drawn from made-up numbers; it is no recording."""
import html, json, re, subprocess, sys
from pathlib import Path
here = Path(__file__).resolve().parent
MARK = '<svg viewBox="0 0 32 20"><path d="M1 10C6 0 10 0 16 10S26 20 31 10M1 10C6 20 10 20 16 10S26 0 31 10" fill="none" stroke="currentColor" stroke-width="2.4"/><path d="M6 4.6v10.8M11 3.4v13.2M21 3.4v13.2M26 4.6v10.8" stroke="currentColor" stroke-width="1.4"/></svg>'
TOP = f'<div class="top">{MARK}<span class="name">Amen_Break_Chopped_170</span><span class="tag yes">Source is only read</span><span class="grow"></span><span class="seg"><span>Edit</span><span class="on">Break</span></span><span class="btn">↶ Undo Beat Grid Slices</span><span class="btn">✕ Close</span></div>'
# a made-up two-bar break: (place in sixteenths, a little early or late; loudness)
HITS = [(0, 1), (2.03, .55), (4.05, .95), (6.1, .4), (7.06, .6), (8.02, .5), (9.12, .55), (10, .9), (12.07, .95), (14.1, .5), (16, 1), (18.05, .5), (20.04, .95),
        (22.1, .45), (23.08, .6), (25.1, .55), (26, .9), (28.06, .98), (30.1, .5), (31.05, .4)]


def wave(per_bar):
    """Drawn in the page at the size it has there, so that the letters keep their size."""
    return f'<svg id="wave" data-per-bar="{per_bar}" font-family="DM Sans"></svg>'


def workflow(per_bar, target, foot):
    count = 2 * per_bar
    return f'''{TOP}
<div class="line"><span><b>Selected part</b> 1.412 s to 4.235 s</span><span class="dim">124,518 frames, 44.1 kHz stereo</span><span class="grow"></span>
<span><i class="key" style="background:#F3F5F8"></i>bar</span><span><i class="key" style="background:#6BBBF3"></i>beat</span><span><i class="key" style="background:#33B9A9"></i>1/{per_bar}</span></div>
<div class="wave">{wave(per_bar)}</div>
<div class="cards">
<div class="card"><h2><i>1</i>Original tempo</h2><div class="row"><span>This part is</span><span class="btn">−</span><span class="field">2</span><span class="btn">+</span><span>bars</span></div>
<div class="big">170.00 <small>BPM</small></div><span class="dim">Worked out from the length, in 4/4</span></div>
<div class="card"><h2><i>2</i>Slices</h2><div class="seg" style="align-self:flex-start"><span>Hits</span><span class="{'on' if per_bar == 8 else ''}">1/8</span><span class="{'on' if per_bar == 16 else ''}">1/16</span></div>
<div class="big">{count} <small>slices</small></div><span class="dim">On the grid, not on zero crossings. “Hits” keeps the break’s own timing.</span></div>
<div class="card"><h2><i>3</i>Target tempo</h2>{target}</div>
</div>
<div class="foot">{foot}<span class="grow"></span><span class="btn">▶ Play original</span><span class="btn pri">Break Out {count} slices…</span></div>'''


WAYS = '''<div class="way no"><span>Slices to tempo</span><span class="tag no">Not available yet</span></div>
<div class="way"><span>Classic Akai style</span><span class="tag yes">Available</span></div>'''
typed = f'''<div class="row"><span class="seg"><span class="on">Typed</span><span>Project</span></span><span class="field">174.00</span><span>BPM</span></div>
<span><b>2.824 s → 2.759 s</b> <span class="dim">a little faster</span></span>{WAYS}'''
project = f'''<div class="row"><span class="seg"><span>Typed</span><span class="on">Project</span></span><span class="field calm">Dark Jungle Track 001 ▾</span></div>
<span><b>174.00 BPM</b> <span class="dim">from this song project</span></span>{WAYS}'''


def sheet(folder_note, right, button, title='Break Out'):
    return f'''{TOP}
<div class="scrim"><div class="sheet"><div class="head"><h1>{title}</h1><span class="dim">Amen_Break_Chopped_170, 2 bars at 170.00 BPM, 16 slices</span></div>
<div class="two"><div><h2>Where</h2><div class="row"><span class="field calm" style="flex:1">Music › Ableton › Breaks</span><span class="btn">Choose…</span></div>
<h2>Name of the new folder</h2><span class="field">Amen 170 Kit</span>{folder_note}
<h2>Sound</h2><span>WAV, 44.1 kHz, 16-bit stereo, like the source</span>
<h2>Tempo</h2><span>The break’s own: 170.00 BPM. The target tempo is not used here.</span></div>
<div>{right}</div></div>
<div class="foot" style="border-radius:0 0 12px 12px;border-top:1px solid var(--line)"><span class="dim">Your source file is not changed.</span><span class="grow"></span>{button}</div></div></div>'''


tree = '''<h2>What is written</h2><div class="tree"><div><b>Amen 170 Kit</b><span class="dim">folder</span></div>
<div class="in"><span>Amen S01.wav to Amen S16.wav</span><span class="dim">16 slices</span></div>
<div class="in"><span>Amen 170 Kit.sfz</span><span class="dim">kit, C1 to D#2</span></div>
<div class="in"><span>Amen 170 Kit.mid</span><span class="dim">MIDI, 16 notes</span></div>
<div class="in"><span>sonic-vault-manifest.json</span><span class="dim">list of the files</span></div></div>
<div class="steps"><b>In Ableton</b><span>1. Put a Drum Rack on a MIDI track.</span><span>2. Drop the 16 WAV files on its pad C1.</span><span>3. Drop the MIDI file on the same track.</span>
<span class="dim">The SFZ file is for samplers that read SFZ.</span></div>
<div class="note"><b>Not tried yet</b> in Ableton or in an SFZ sampler.</div>'''
PAGES = {
    '1-break-workflow': workflow(8, typed, '<span class="dim">Making slices is one Undo step.</span>'),
    '2-break-workflow-project-tempo': workflow(16, project, '<span class="dim">Making slices is one Undo step.</span>'),
    '3-break-out': sheet('<span class="dim">Nothing with this name is there yet.</span>', tree, '<span class="btn">Cancel</span><span class="btn pri">Write 19 files</span>'),
    '4-break-out-folder-exists': sheet('<div class="note bad"><b>This folder is already there.</b> It has 12 files. Nothing in it is changed. Choose another name.</div>', tree,
                                       '<span class="btn">Cancel</span><span class="btn pri">Use “Amen 170 Kit 2”</span>'),
}
DRAW = '<script>const draw=()=>{const v=document.getElementById("wave");if(!v)return;const HITS=' + json.dumps(HITS) + r''';
const W=v.clientWidth,H=v.clientHeight,per=+v.dataset.perBar,step=16/per,t=W>1400?21:18,top=t+16,foot=H-t-18,mid=(top+foot)/2,amp=(foot-top)/2-3;
const L=50,R=W-60,x=s=>L+(R-L)*s/32;let r=4,o='';const rnd=()=>(r=(r*16807)%2147483647)/2147483647;
for(let X=0;X<W;X+=1.5){const s=(X-L)/(R-L)*32;let a=s<0?.35*Math.exp(-(s+1.8)/1.1):s>=32?Math.exp(-(s-32)/1.1):0;
if(s>=0&&s<32)for(const[h,g]of HITS)if(s>=h)a=Math.max(a,g*Math.exp(-(s-h)/1.1));a=Math.min(1,a)*amp*(.55+.45*rnd())+2;
o+=`<path d="M${X} ${mid-a}V${mid+a}" stroke="${s>=0&&s<32?'#DDE3EC':'#59606C'}" stroke-width="1.2"/>`}
for(let k=0;k<=32;k+=step){const bar=k%16===0,beat=k%4===0;
o+=`<path d="M${x(k)} ${top}V${foot}" stroke="${bar?'#F3F5F8':beat?'#6BBBF3':'#33B9A9'}" stroke-width="${bar?3:beat?2:1.5}"/>`;
if(beat&&k<32)o+=`<text x="${x(k)+6}" y="${t+5}" font-size="${bar?t+3:t}" font-weight="${bar?700:500}" fill="${bar?'#F3F5F8':'#C9CED8'}">${(k>>4)+1}${bar?'':'.'+((k%16>>2)+1)}</text>`;
if(k<32){const c=x(k+step/2),f=per===16?t-1:t;o+=`<rect x="${c-f*.8}" y="${foot+6}" width="${f*1.6}" height="${t+8}" rx="5" fill="#4A5361"/><text x="${c}" y="${foot+6+t*.75+6}" text-anchor="middle" font-size="${f}" font-weight="700" fill="#F3F5F8">${k/step+1}</text>`}}
v.innerHTML=o};document.fonts.ready.then(draw);addEventListener('resize',draw)</script>'''
CHECK = '''<script>addEventListener('load',()=>document.fonts.ready.then(()=>{if(window.draw||typeof draw==='function')draw();const bad=[];const W=innerWidth,H=innerHeight;
document.querySelectorAll('body *').forEach(e=>{const own=[...e.childNodes].some(n=>n.nodeType===3&&n.textContent.trim());const r=e.getBoundingClientRect();
if(e.closest('svg')){if(e.tagName==='text'){const m=e.getScreenCTM().a*parseFloat(e.getAttribute('font-size'));if(m<16)bad.push('small '+m.toFixed(1)+' '+e.textContent)}return}
if(!own)return;const t=e.textContent.trim().slice(0,30),f=parseFloat(getComputedStyle(e).fontSize);if(f<16)bad.push('small '+f+' '+t);
if(e.scrollWidth>e.clientWidth+1&&getComputedStyle(e).display!=='inline')bad.push('cut '+t);if(r.right>W+.5||r.bottom>H+.5||r.left<0)bad.push('outside '+t);
let p=e.parentElement;while(p&&p!==document.body){const q=p.getBoundingClientRect();if(r.right>q.right+1||r.bottom>q.bottom+1){bad.push('leaves '+p.className+': '+t);break}p=p.parentElement}});
document.documentElement.dataset.check=bad.join(' | ')||'fine'}))</script>'''
status = 0
for name, body in PAGES.items():
    page = here / f'{name}.html'
    page.write_text(f'<!doctype html><html lang="en"><head><meta charset="utf-8"><title>{html.escape(name)}</title><link rel="stylesheet" href="look.css"></head><body>{body}{DRAW}{CHECK}</body></html>\n', encoding='utf-8')
    for w, h in ((1220, 748), (1680, 1014)):
        chrome = ['google-chrome', '--headless=new', '--no-sandbox', '--disable-gpu', '--hide-scrollbars', '--allow-file-access-from-files', f'--window-size={w},{h}', '--virtual-time-budget=4000']
        subprocess.run(chrome + [f'--screenshot={here}/{name}-{w}x{h}.png', page.as_uri()], check=True, capture_output=True)
        dom = subprocess.run(chrome + ['--dump-dom', page.as_uri()], capture_output=True, text=True).stdout
        said = re.search(r'data-check="([^"]*)"', dom)
        print(f'{name} {w}x{h}: {said.group(1) if said else "ERROR: no check"}')
        status |= not said or said.group(1) != 'fine'
sys.exit(status)
