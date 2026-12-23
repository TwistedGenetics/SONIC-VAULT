# gdb -batch -x trace.py --args app ... : the order of events round the Space and Return check, without changing the app.
import gdb, time
gdb.execute("set pagination off"); gdb.execute("set confirm off"); gdb.execute("set breakpoint pending off")
gdb.execute("handle SIGPIPE SIGUSR1 SIGCHLD nostop noprint pass")
T0=[None]; on=[False]; last=[None]; engine=[None]
def say(s):
    t=time.monotonic()
    if T0[0] is None: T0[0]=t
    print("TRACE %8.1f ms  %s"%((t-T0[0])*1000,s),flush=True)
def atom(v): 
    try: return int(v['_M_i'])
    except Exception: return int(v['_M_base']['_M_i'])
def eng(e): return "playing=%d playingId=%d clipsStarted=%d"%(atom(e['playing']),atom(e['playingId']),atom(e['startedCount']))
class Tick(gdb.Breakpoint):
    def stop(self):
        try:
            me=gdb.selected_frame().read_var('this').dereference()
            s=int(me['step'])
            now=33<=s<=36
            if now!=on[0]:
                on[0]=now
                for b in others: b.enabled=now
            if now or s==37:
                w=int(me['waits'])
                if w<3 or w>98 or s==37: say("test tick: step=%d waits=%d shownId=%d  %s"%(s,w,int(me['shownId']),eng(engine[0].dereference()) if engine[0] is not None else ''))
        except Exception as e: say("tick error %s"%e)
        return False
class Fn(gdb.Breakpoint):
    def __init__(self,spec,what): super().__init__(spec); self.what=what; self.enabled=False
    def stop(self):
        try:
            f=gdb.selected_frame(); extra=''
            if self.what=='engine.play':
                c=f.read_var('clip')['_M_ptr'].dereference(); extra=' clip sampleId=%d'%int(c['sampleId'])
            if self.what=='voice starts':
                c=f.read_var('c')['clip']['_M_ptr'].dereference(); extra=' clip sampleId=%d (audio thread)'%int(c['sampleId'])
            if self.what=='block':
                engine[0]=f.read_var('this'); e=engine[0].dereference(); p=atom(e['playing'])
                if p!=last[0]: last[0]=p; say("engine after the previous block: "+eng(e))
                return False
            say(self.what+extra)
        except Exception as e: say("%s error %s"%(self.what,e))
        return False
gdb.execute("break main"); gdb.execute("run")
gdb.execute("delete")
t=[l for l in gdb.execute("info functions SelectionSelfTest::timerCallback",to_string=True).splitlines() if 'timerCallback' in l]; print(t)
Tick("SelectionSelfTest::timerCallback")
others=[Fn("sv::gui::AppModel::auditionSelected","key press: auditionSelected"),Fn("sv::engine::AuditionEngine::play","engine.play"),
        Fn("sv::engine::AuditionEngine::stop","engine.stop"),Fn("sv::engine::AuditionEngine::startVoice","voice starts"),Fn("sv::engine::AuditionEngine::process","block")]
gdb.execute("continue")
