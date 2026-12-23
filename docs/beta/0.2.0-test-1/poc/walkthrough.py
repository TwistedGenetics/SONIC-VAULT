# Uses the page like a person: real mouse moves in Chrome. python3 walkthrough.py [folder for pictures]
import os,sys
from playwright.sync_api import sync_playwright
F='file://'+os.path.join(os.path.dirname(os.path.abspath(__file__)),'groups-save-and-add.html'); O=sys.argv[1] if len(sys.argv)>1 else '/tmp/poc3'; os.makedirs(O,exist_ok=True); res=[]
def ok(c,t): res.append(bool(c)); print('ok   ' if c else 'FAIL ',t,flush=True)
with sync_playwright() as p:
    b=p.chromium.launch(executable_path='/usr/bin/google-chrome',args=['--no-sandbox','--autoplay-policy=no-user-gesture-required'])
    pg=b.new_page(viewport={'width':1600,'height':1000}); pg.set_default_timeout(5000); E=[]; pg.on('pageerror',lambda e:E.append((e.stack or str(e))[:300]))
    pg.goto(F); pg.wait_for_timeout(600); shot=lambda n:pg.screenshot(path=f'{O}/{n}.png'); shot('1')
    gn=lambda t:pg.locator('#grp .nd',has=pg.locator('.nm',has_text=t)).first
    ln=lambda t:pg.locator('#side .nd',has=pg.locator('.nm',has_text=t)).first
    names=lambda:pg.locator('#grp .nm').all_inner_texts()
    top=lambda:pg.locator('#main .r b').all_inner_texts(); bot=lambda:pg.locator('#gmain .r b').all_inner_texts()
    box=lambda s:pg.locator(s).bounding_box()
    c=lambda l,fx=.3,fy=.5:(lambda B:(B['x']+B['width']*fx,B['y']+B['height']*fy))(l.bounding_box())
    def grab(l): x,y=c(l); pg.mouse.move(x,y); pg.mouse.down(); pg.mouse.move(x+12,y+4,steps=3)
    ok(ln('Samples SSD').is_visible() and gn('Jungle Samples').is_visible() and len(top())==11 and len(bot())==1,'Libraries, Groups and both sample lists in view at once')
    A,B,C,D=[box(x) for x in('#side','#main','#grp','#gmain')]; ok(abs(A['y']+A['height']-B['y']-B['height'])<1 and abs(C['y']-D['y'])<1 and C['y']>A['y']+A['height'],'the halves line up on both sides')
    # library folders in and out
    ln('Samples SSD').click(); pg.locator('#main .subs').get_by_text('Breaks').click(); ok(top()==['Amen_Vinyl_170','Think_Dusty_165','Hot_Pants_Loop_172'],'into a library folder'); g0=bot(); pg.locator('#main .subs').get_by_text('Think').click(); ok(top()==['Think_Dusty_165'],'and deeper'); pg.locator('[data-act=lup]').click(); ok(len(top())==3,'up again'); ok(bot()==g0 and gn('Jungle Samples').is_visible(),'Groups did not change')
    # groups folder
    t0=top(); gn('Reese Bass').click(); ok(bot()==['Reese_Rolling_F1','Sub_Drop_G1'] and top()==t0 and ln('Samples SSD').is_visible(),'a Groups folder shows its samples below; Libraries stays'); shot('2')
    # info follows both
    info=lambda:pg.locator('#insp h2').inner_text(); w0=box('#insp'); pg.locator('#main .r').first.click(); ok(info()=='Amen_Vinyl_170','info from the library half'); pg.locator('#gmain .r').nth(1).click(); ok(info()=='Sub_Drop_G1' and box('#insp')==w0,'info from the Groups half; the panel does not move'); ok(pg.locator('#main .r.on').count()==0,'one selection at a time')
    # double click edits in both
    pg.locator('#gmain .r').nth(1).dblclick(); ok('Sub_Drop_G1' in pg.locator('.eh').inner_text() and gn('Reese Bass').is_visible() and ln('Samples SSD').is_visible(),'double-click in Groups edits; both folder lists stay'); shot('3'); pg.locator('#eC').click(); pg.locator('#main .r').first.dblclick(); ok('Amen_Vinyl_170' in pg.locator('.eh').inner_text(),'and in the library half'); pg.locator('#eC').click()
    pg.locator('#gmain .r').first.click(button='right'); ok('Open in the sample editor' in pg.locator('.menu').inner_text(),'same menu on a right click'); pg.keyboard.press('Escape'); pg.locator('#gmain .r').first.click(); pg.locator('#gmain .r').nth(1).click(modifiers=['Shift']); ok('2 selected' in pg.locator('#gmain .cnt').inner_text(),'several selected in Groups')
    # the bar moves both sides
    def bar(dy,f=.7): x,y=c(pg.locator('#csp'),f); pg.mouse.move(x,y); pg.mouse.down(); pg.mouse.move(x,y+dy,steps=8); pg.mouse.up()
    h=lambda:[round(box(x)['height']) for x in('#side','#main','#grp','#gmain')]; h0=h(); bar(-220); h1=h(); ok(h1[0]==h1[1] and h1[2]==h1[3] and abs(h0[0]-h1[0]-220)<4,f'bar up, held on the sample side: {h0} to {h1}'); ov=lambda s:pg.locator(s).evaluate('e=>e.scrollHeight>e.clientHeight+4'); pg.locator('#side .nd').first.click(); ok(ov('#main .rows'),'the smaller library half scrolls'); shot('4'); bar(480,.08); h2=h(); ok(h2[0]>h1[0]+450 and ov('#grp .tree'),'bar down, held on the folder side; Groups scrolls'); shot('5'); pg.locator('#csp').dblclick(); ok(abs(h()[0]-h()[2])<4,'double-click: half and half')
    # drag and drop
    pg.locator('#side .nd').first.click(); pg.mouse.move(*c(pg.locator('#grp .tree'))); pg.mouse.wheel(0,200); pg.wait_for_timeout(200); grab(pg.locator('#main .r').nth(1)); pg.mouse.move(*c(gn('Next Track')),steps=10); pg.wait_for_timeout(950); pg.mouse.move(*c(gn('Next Track')),steps=2); i=[k for k,t in enumerate(names()) if t=='Breaks'][-1]; pg.mouse.move(*c(pg.locator('#grp .nd').nth(i)),steps=6); pg.wait_for_timeout(950); ok('Originals' in names(),'closed divider and folder open during the drag'); pg.mouse.move(*c(gn('Originals')),steps=4); pg.wait_for_timeout(80); shot('6'); pg.mouse.up(); pg.wait_for_timeout(150); ok(bot()==['Think_Dusty_165'] and len(top())==11,'dropped: the lower half shows it there, the library is unchanged')
    grab(pg.locator('#main .r').nth(2)); x,y=c(pg.locator('#gmain'),.5,.8); pg.mouse.move(x,y,steps=10); pg.wait_for_timeout(100); shot('7'); pg.mouse.up(); pg.wait_for_timeout(100); ok(bot()==['Think_Dusty_165','Hot_Pants_Loop_172'],'dropped straight on the Groups samples')
    grab(pg.locator('#gmain .r').first); T=gn('Edited'); pg.mouse.move(*c(T),steps=8); pg.mouse.up(); pg.wait_for_timeout(100); ok(bot()==['Hot_Pants_Loop_172'],'moved to another folder'); pg.locator('#undo').click(); ok(len(bot())==2,'undo')
    pg.locator('[data-act=gtoggle]').click(); ok(box('#main')['height']>650,'Groups closed: the library has the room'); grab(pg.locator('#main .r').nth(3)); pg.mouse.move(*c(pg.locator('#ghead'),.4),steps=8); pg.wait_for_timeout(500); ok(pg.locator('#grp .tree').count()==1,'closed Groups opens during a drag'); pg.keyboard.press('Escape'); pg.mouse.up(); pg.wait_for_timeout(80); ok(pg.locator('#grp .tree').count()==0,'and closes again'); pg.locator('[data-act=gtoggle]').click()
    # other tabs keep Libraries and Groups
    for v in('collections','packs','review'): pg.locator(f'[data-v={v}]').first.click(); ok(ln('Samples SSD').is_visible() and gn('Jungle Samples').count()==1,'Libraries and Groups stay in '+v)
    pg.locator('[data-v=collections]').first.click(); shot('8'); pg.locator('[data-v=browse]').first.click()
    # many
    pg.locator('[data-act=gmenu]').click(); pg.get_by_text('Fill with many').click(); t=pg.locator('#grp .tree'); q=t.evaluate('e=>[e.scrollHeight,e.clientHeight]'); ok(q[0]>5*q[1],f'many groups scroll inside {q}'); s0=pg.locator('#side .tree').evaluate('e=>e.scrollTop'); pg.mouse.move(*c(t,.4)); pg.mouse.wheel(0,2400); pg.wait_for_timeout(250); ok(t.evaluate('e=>e.scrollTop')>1500 and pg.locator('#side .tree').evaluate('e=>e.scrollTop')==s0 and pg.evaluate('document.documentElement.scrollTop')==0,'only Groups scrolled'); shot('9'); pg.locator('#gq').fill('rollers reese'); ok(0<len(names())<20,'Find in Groups'); pg.locator('#gq').press('Escape')
    x,y=c(pg.locator('#grz'),.5,.3); pg.mouse.move(x,y); pg.mouse.down(); pg.mouse.move(x+100,y,steps=5); pg.mouse.up(); ok(abs(box('#side')['width']-400)<4 and abs(box('#grp')['width']-400)<4,'folder lists made wider together')
    bar(100); keep=h(); pg.reload(); pg.wait_for_timeout(500); ok(h()==keep,'sizes kept after a restart')
    pg.locator('[data-act=lmenu]').click(); pg.get_by_text('example drop').click(); pg.wait_for_timeout(500); ok('Already part of Samples SSD' in pg.locator('#side').inner_text(),'folders from Finder still work')
    # guide
    pg.evaluate('localStorage.clear()'); pg.reload(); pg.wait_for_timeout(500); n=0
    while n<13:
        pg.locator('#next').click(); n+=1; pg.wait_for_function("!document.querySelector('#next').disabled",timeout=45000); pg.wait_for_timeout(200); shot(f'g{n}')
    pg.wait_for_timeout(2600); tx=pg.locator('.sheet').last.inner_text().replace('\n',' | '); ok('Pack ready' in tx and '1 copied, 1 rendered' in tx,'the workflow ends in a pack: '+tx[:120]); pg.keyboard.press('Escape')
    for w in(1280,1000,720,390): pg.set_viewport_size({'width':w,'height':900}); pg.reload(); pg.wait_for_timeout(350); ok(pg.evaluate('document.documentElement.scrollWidth')<=w,f'no sideways scroll at {w}'); shot(f'w{w}')
    ok(not E,'no script errors '+str(E[:2])); b.close()
print(res.count(False),'failed of',len(res))
