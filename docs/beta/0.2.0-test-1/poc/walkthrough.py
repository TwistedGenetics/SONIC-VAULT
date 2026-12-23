from playwright.sync_api import sync_playwright
F='file:///home/claude/sonic-vault/docs/beta/0.2.0-test-1/poc/groups-save-and-add.html'; res=[]
def ok(c,t): res.append(bool(c)); print('ok   ' if c else 'FAIL ',t)
with sync_playwright() as p:
    b=p.chromium.launch(executable_path='/usr/bin/google-chrome',args=['--no-sandbox','--autoplay-policy=no-user-gesture-required'])
    pg=b.new_page(viewport={'width':1600,'height':960}); E=[]; pg.on('pageerror',lambda e:E.append((e.stack or str(e))[:400]))
    pg.goto(F); pg.wait_for_timeout(600); pg.screenshot(path='/tmp/poc/n0.png')
    nm=lambda t:pg.locator('#grp .nd',has=pg.locator('.nm',has_text=t)).first
    names=lambda:pg.locator('#grp .nm').all_inner_texts()
    panel=lambda:pg.locator('.gp').count()==1
    rows=lambda:pg.locator('.main .r').count()
    c=lambda l,fx=.3,fy=.5:(lambda B:(B['x']+B['width']*fx,B['y']+B['height']*fy))(l.bounding_box(timeout=3000))
    ok(not panel() and rows()==11,'Groups hidden, browser full')
    def grab(l): x,y=c(l); pg.mouse.move(x,y); pg.mouse.down(); pg.mouse.move(x+12,y+4,steps=3)
    grab(pg.locator('.r').nth(1)); pg.mouse.move(*c(pg.locator('#gstrip'),.5),steps=10); pg.wait_for_timeout(450); ok(panel(),'hidden panel opens during a drag'); ok(rows()==11,'browser still there')
    pg.mouse.move(*c(nm('Next Track')),steps=8); n0=len(names()); pg.wait_for_timeout(300); pg.screenshot(path='/tmp/poc/n1.png'); pg.wait_for_timeout(650); ok(len(names())>n0 and 'Breaks' in names(),'closed divider springs open')
    L=pg.locator('#grp .nd'); i=max(k for k,t in enumerate(names()) if t=='Breaks'); pg.mouse.move(*c(L.nth(i)),steps=6); pg.wait_for_timeout(950); ok('Originals' in names(),'closed nested folder springs open'); pg.mouse.move(*c(nm('Originals')),steps=5); pg.wait_for_timeout(100); pg.screenshot(path='/tmp/poc/n2.png'); pg.mouse.up(); pg.wait_for_timeout(200)
    ok(not panel() and rows()==11,'after the drop it hides again, browser unchanged'); print('   ',pg.locator('.toast').inner_text().replace('\n',' '))
    pg.locator('#gstrip').click(); ok(panel() and pg.locator('.gp.over').count()==1,'opens over the browser when not pinned'); ok('Originals' in names(),'way to the target stayed open'); nm('Originals').click(); ok(pg.locator('.gi').count()==1 and rows()==11,'folder contents in the panel, browser unchanged')
    pg.locator('.main .r').nth(5).click(); ok(not panel(),'unpinned: a click elsewhere hides it')
    # spring opened on the way closes again / Escape
    grab(pg.locator('.r').nth(1)); pg.mouse.move(*c(pg.locator('#gstrip'),.5),steps=8); pg.wait_for_timeout(450); pg.mouse.move(*c(nm('Drum Library')),steps=8); pg.wait_for_timeout(950); ok('Kicks' in names(),'Drum Library sprang open'); pg.keyboard.press('Escape'); pg.mouse.up(); pg.wait_for_timeout(100); pg.locator('#gstrip').click(); ok('Kicks' not in names(),'cancelled drag closes it again')
    # leave the peek
    pg.locator('.main .r').nth(5).click(); grab(pg.locator('.r').nth(1)); pg.mouse.move(*c(pg.locator('#gstrip'),.5),steps=8); pg.wait_for_timeout(450); pg.mouse.move(1100,500,steps=8); pg.wait_for_timeout(1100); ok(not panel(),'leaving it during the drag hides it'); pg.mouse.up()
    # pin, resize
    pg.locator('#gstrip').click(); pg.locator('[data-act=pin]').click(); W0=pg.locator('.main').bounding_box()['width']; ok(pg.locator('.gp.over').count()==0 and rows()==11,'pinned beside the browser'); pg.locator('.main .r').nth(5).click(); ok(panel(),'pinned: stays'); x,y=c(pg.locator('#grz'),.5); pg.mouse.move(x,y); pg.mouse.down(); pg.mouse.move(x+120,y,steps=6); pg.mouse.up(); ok(abs(pg.locator('.gp').bounding_box()['width']-420)<2 and pg.locator('.main').bounding_box()['width']<W0-100,'resized to 420'); pg.screenshot(path='/tmp/poc/n3.png')
    for v in('collections','packs','review','browse'): pg.locator(f'[data-v={v}]').first.click(); ok(panel(),'stays in '+v)
    # finder-like ops in the panel
    grab(nm('Reese Bass')); pg.mouse.move(*c(nm('Pads'),.3,.1),steps=6); pg.mouse.up(); L=names(); ok(L.index('Reese Bass')<L.index('Pads'),'reorder a folder'); pg.locator('#undo').click()
    nm('Reese Bass').click(); pg.locator('.gi').nth(0).click(); pg.locator('.gi').nth(1).click(modifiers=['Shift']); ok('Export 2' in pg.locator('.cts').inner_text(),'two selected in the panel'); grab(pg.locator('.gi').first); pg.mouse.move(*c(nm('Atmospheric')),steps=6); pg.mouse.up(); ok(pg.locator('.gi').count()==0,'moved out'); nm('Atmospheric').click(); ok(pg.locator('.gi').count()==3,'moved in'); pg.locator('#undo').click()
    nm('Reese Bass').click(button='right'); pg.get_by_text('New subfolder').click(); pg.keyboard.type('Rolling'); pg.keyboard.press('Enter'); ok('Rolling' in names(),'nested folder made and named')
    pg.locator('[data-act=gshow]').click() if pg.locator('[data-act=gshow]').is_enabled() else None
    nm('Pads').click(); pg.locator('[data-act=gshow]').click(); ok(rows()==2 and pg.get_by_text('Back to all samples').count()==1,'Show in browser only when asked'); pg.get_by_text('Back to all samples').click(); ok(rows()==11,'and back')
    # editor with panel, hidden panel opens over the editor
    pg.locator('.main .r').first.dblclick(); ok(panel() and pg.locator('#edh').is_visible(),'editor beside pinned Groups'); pg.screenshot(path='/tmp/poc/n4.png'); pg.locator('[data-act=hide]').click(); pg.locator('[data-crop="0,.5"]').click(); pg.locator('[data-st="1"]').click()
    B=pg.locator('#eT').bounding_box(); pg.mouse.move(B['x']+30,B['y']+20); pg.mouse.down(); pg.mouse.move(B['x']+60,B['y']+10,steps=3); pg.mouse.move(*c(pg.locator('#gstrip'),.5),steps=8); pg.wait_for_timeout(450); ok(panel(),'opens over the editor'); pg.mouse.move(*c(nm('Amen')),steps=8); pg.wait_for_timeout(100); pg.mouse.up(); pg.wait_for_timeout(150); ok('Amen' in pg.locator('.sa').inner_text() and not panel(),'edited sample dropped, panel hidden again'); pg.locator('#eC').click()
    # large
    pg.locator('#gstrip').click(); pg.get_by_role('button',name='More').first.click(); pg.get_by_text('Fill with many').click(); t=pg.locator('.gp .tree'); h=t.evaluate('e=>[e.scrollHeight,e.clientHeight]'); ok(h[0]>4*h[1],f'long list scrolls inside the panel {h}'); mb=pg.evaluate('document.documentElement.scrollTop'); 
    pg.mouse.move(*c(t,.4)); pg.mouse.wheel(0,2600); pg.wait_for_timeout(250); ok(t.evaluate('e=>e.scrollTop')>1500 and pg.evaluate('document.documentElement.scrollTop')==mb and rows()==11,'only Groups scrolls'); st=pg.evaluate("(()=>{const t=document.querySelector('.gp .tree').getBoundingClientRect();const e=document.elementFromPoint(t.left+90,t.top+14).closest('.nd');return e&&e.classList.contains('div')})()"); ok(st,'divider heading stays at the top'); pg.screenshot(path='/tmp/poc/n5.png')
    pg.locator('#gq').fill('rollers reese'); ok('Reese' in names() and all(('Reese' in x) or ('Rollers' in x) for x in names()),'search in Groups: '+str(len(names()))); pg.locator('#gq').press('Escape')
    # auto-scroll during a drag
    t.evaluate('e=>e.scrollTop=0'); grab(pg.locator('.r').nth(1)); B=t.bounding_box(); pg.mouse.move(B['x']+100,B['y']+B['height']-10,steps=10); pg.wait_for_timeout(1500); ok(t.evaluate('e=>e.scrollTop')>150,'scrolls by itself at the edge during a drag'); pg.keyboard.press('Escape'); pg.mouse.up()
    x,y=c(pg.locator('#gsp'),.5); h0=pg.locator('.cts').bounding_box()['height']; pg.mouse.move(x,y); pg.mouse.down(); pg.mouse.move(x,y+150,steps=5); pg.mouse.up(); ok(pg.locator('.cts').bounding_box()['height']<h0-100,'sample list made smaller')
    pg.reload(); pg.wait_for_timeout(500); ok(panel() and abs(pg.locator('.gp').bounding_box()['width']-420)<2,'pinned state and width kept after a restart')
    pg.evaluate("document.querySelector('#q-side-right').click()"); pg.wait_for_timeout(100); ok(pg.locator('.gp').bounding_box()['x']>1000,'right edge'); pg.screenshot(path='/tmp/poc/n6.png'); pg.evaluate("document.querySelector('#q-side-left').click()")
    # guided
    pg.evaluate("localStorage.clear()"); pg.reload(); pg.wait_for_timeout(500)
    for i in range(11):
        pg.locator('#next').click(); pg.wait_for_function("!document.querySelector('#next').disabled||document.querySelector('.veil')",timeout=40000); pg.wait_for_timeout(250); pg.screenshot(path=f'/tmp/poc/g{i+1}.png')
    pg.wait_for_timeout(2600); tx=pg.locator('.sheet').last.inner_text(); ok('Pack ready' in tx,'workflow ends in a pack: '+tx.replace('\n',' | ')[:150])
    for w in(1240,720,390):
        pg.set_viewport_size({'width':w,'height':850}); pg.reload(); pg.wait_for_timeout(400); 
        if not panel(): pg.locator('#gstrip').click()
        ok(pg.evaluate('document.documentElement.scrollWidth')<=w,f'no sideways scroll at {w}'); pg.screenshot(path=f'/tmp/poc/v{w}.png')
    ok(not E,'no script errors '+str(E[:3])); b.close()
print(res.count(False),'failed of',len(res))
