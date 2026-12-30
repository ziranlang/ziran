"""Application lifecycle, posted work, logging and timers on a running application."""
from pathlib import Path
import headless_audio_cases

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.'
APP, ADAPTER, LOGGER, LIFE, LISTENER = (G+name for name in ('Application', 'ApplicationAdapter', 'ApplicationLogger', 'LifecycleListener', 'ApplicationListener'))
TIMER, TASK = G+'utils.Timer', G+'utils.Timer$Task'
STR, ERR = 'java.lang.String', 'java.lang.Throwable'
IMPORTS = [(TIMER, 'game.c'), (ADAPTER, 'game.c')]


def run(step, stop=0):
    """Run one application. Frame zero is create; later frames are render."""
    return f'var trace=new AppTrace(); trace.stopAfter={stop}; trace.run(new AppStep() {{ public void at(int frame) {{ {step} }} }}); return trace.log;'


def applications():
    post = f'postRunnable(java.lang.Runnable)'
    yield APP, post, run('if(frame==0) { Runnable a=()->trace.add("a"); Runnable b=()->trace.add("b"); Gdx.app.postRunnable(a); Gdx.app.postRunnable(b); trace.add("c"); } if(frame==1) { trace.add("r"); Gdx.app.exit(); }')
    yield APP, post, run('if(frame==1) { Runnable n=()->trace.add("n"); Runnable a=()->{ trace.add("a"); Gdx.app.postRunnable(n); }; Gdx.app.postRunnable(a); trace.add("r"); } if(frame==2) trace.add("s"); if(frame==3) { trace.add("t"); Gdx.app.exit(); }')
    yield APP, post, run('if(frame==1) for(int i=0;i<4;i++) { var id=""+i; Runnable a=()->trace.add(id); Gdx.app.postRunnable(a); } if(frame==2) { trace.add("r"); Gdx.app.exit(); }')
    for frame in (0, 1, 3):
        yield APP, 'exit()', run(f'trace.add("f"+frame); if(frame=={frame}) {{ Gdx.app.exit(); trace.add("later"); }}')
    yield APP, 'exit()', run('if(frame==1) { Runnable a=()->trace.add("before"); Runnable b=()->trace.add("after"); Gdx.app.postRunnable(a); Gdx.app.exit(); Gdx.app.postRunnable(b); } trace.add("f"+frame);')
    yield LIFE, 'resume()', run('if(frame==0) { var a=trace.watcher("a"); Gdx.app.addLifecycleListener(a); a.resume(); Gdx.app.exit(); }')
    add, remove = f'addLifecycleListener({LIFE})', f'removeLifecycleListener({LIFE})'
    both = 'if(frame==0) { var a=trace.watcher("a"); var b=trace.watcher("b"); Gdx.app.addLifecycleListener(a); Gdx.app.addLifecycleListener(b); '
    for method, extra in ((add, ''), (add, 'Gdx.app.addLifecycleListener(a); '), (remove, 'Gdx.app.removeLifecycleListener(a); '),
                          (remove, 'Gdx.app.addLifecycleListener(a); Gdx.app.removeLifecycleListener(a); '), (remove, 'Gdx.app.removeLifecycleListener(trace.watcher("c")); ')):
        body = run(both + extra + 'Gdx.app.exit(); }')
        yield APP, method, body
        if method == add:
            yield LIFE, 'pause()', body
            yield LIFE, 'dispose()', body
    for method, expr in (('getGraphics()', 'Gdx.app.getGraphics()==Gdx.graphics'), ('getInput()', 'Gdx.app.getInput()==Gdx.input'), ('getVersion()', 'Gdx.app.getVersion()'),
                         ('getApplicationListener()', 'Gdx.app.getApplicationListener()==trace.listener()'), ('getLogLevel()', 'Gdx.app.getLogLevel()'),
                         ('getType()', 'Gdx.app.getType().toString()'), ('getApplicationLogger()', 'Gdx.app.getApplicationLogger()!=null')):
        yield APP, method, run(f'trace.add(""+({expr})); Gdx.app.exit();')
    for name in ('getJavaHeap', 'getNativeHeap'):
        yield APP, name+'()', run(f'var bytes=Gdx.app.{name}(); trace.add(""+(bytes>0 && bytes%1==0)); Gdx.app.exit();')
    yield APP, 'getFiles()', run('trace.add(""+(Gdx.app.getFiles()==Gdx.files)); Gdx.app.exit();')
    # Not flushed, so nothing is stored in the user's own preference folder.
    yield APP, 'getPreferences(java.lang.String)', run('var p=Gdx.app.getPreferences("gdx-probe-none"); trace.add(p.getString("a","none")); p.putString("a","1"); trace.add(p.getString("a")+(Gdx.app.getPreferences("gdx-probe-none")==p)); Gdx.app.exit();')
    yield APP, 'getApplicationLogger()', run('var logger=trace.logger(); Gdx.app.setApplicationLogger(logger); trace.add(""+(Gdx.app.getApplicationLogger()==logger)); Gdx.app.exit();')
    logs = 'Gdx.app.setApplicationLogger(trace.logger()); '
    names = ('error', 'log', 'debug')
    for level in range(4):
        every = ''.join(f'Gdx.app.{name}("{name}","m"); Gdx.app.{name}("{name}","x",trace.failure("bad")); ' for name in names)
        yield APP, 'setLogLevel(int)', run(logs + f'Gdx.app.setLogLevel({level}); {every}trace.add(""+Gdx.app.getLogLevel()); Gdx.app.exit();')
        for name in names:
            for method, arg in ((f'{name}({STR},{STR})', ''), (f'{name}({STR},{STR},{ERR})', ',trace.failure("bad")')):
                body = run(logs + f'Gdx.app.setLogLevel({level}); Gdx.app.{name}("tag","text"{arg}); trace.add("end"); Gdx.app.exit();')
                yield APP, method, body
                yield LOGGER, method, body
    yield APP, f'setApplicationLogger({LOGGER})', run(logs + 'Gdx.app.error("tag","text"); Gdx.app.exit();')
    # A listener that adds nothing completes the same create, render and dispose cycle.
    yield ADAPTER, '<init>()', 'var trace=new AppTrace(); trace.idle(); return trace.log;'
    for call in ('create()', 'resize(3,4)', 'render()', 'pause()', 'resume()', 'dispose()'):
        name = call.split('(')[0]
        yield ADAPTER, 'resize(int,int)' if name == 'resize' else name+'()', f'var trace=new AppTrace(); var idle=trace.adapter(); idle.{call}; return trace.log;'


def timers():
    one, two, three = f'schedule({TASK},float)', f'schedule({TASK},float,float)', f'schedule({TASK},float,float,int)'
    def wait(body, stop, extra=''):
        return run(f'if(frame==0) {{ {body} }} {extra}', stop)
    yield TIMER, one, wait('Timer.schedule(trace.task("a"),0.06f); Timer.schedule(trace.task("b"),0.02f); Timer.schedule(trace.task("c"),0);', 3)
    yield TIMER, two, wait('Timer.schedule(trace.task("a"),0.01f,0.05f); Timer.schedule(trace.task("b"),0.035f,1);', 3)
    yield TIMER, three, wait('Timer.schedule(trace.task("a"),0.01f,0.01f,2); Timer.schedule(trace.task("b"),0.2f);', 4)
    yield TIMER, three, wait('Timer.schedule(trace.task("a"),0,0,0); Timer.schedule(trace.task("b"),0.06f);', 2)
    yield TIMER, f'post({TASK})', wait('Timer.schedule(trace.task("a"),0.05f); Timer.post(trace.task("b"));', 2)
    own = 'var t=new Timer(); '
    for args, method in (('0.03f', f'scheduleTask({TASK},float)'), ('0.03f,1', f'scheduleTask({TASK},float,float)'), ('0.03f,0.01f,1', f'scheduleTask({TASK},float,float,int)')):
        stop = 4 if args.endswith(',1') and args.count(',') == 2 else 3
        yield TIMER, method, wait(own + f't.scheduleTask(trace.task("a"),{args}); t.scheduleTask(trace.task("b"),0.12f); Timer.post(trace.task("c"));', stop)
    yield TIMER, f'postTask({TASK})', wait(own + 't.scheduleTask(trace.task("a"),0.05f); t.postTask(trace.task("b"));', 2)
    yield TIMER, '<init>()', wait(own + 'trace.add(""+t.isEmpty()+(t==Timer.instance())); t.postTask(trace.task("a"));', 2)
    yield TIMER, 'instance()', wait('trace.add(""+(Timer.instance()==Timer.instance())); Timer.instance().postTask(trace.task("a"));', 2)
    yield TIMER, 'isEmpty()', wait('trace.add(""+Timer.instance().isEmpty()); Timer.schedule(trace.task("a"),0.02f); trace.add(""+Timer.instance().isEmpty());', 0,
                                   'if(trace.count==3) { trace.add(""+Timer.instance().isEmpty()); Gdx.app.exit(); }')
    yield TIMER, 'clear()', wait('Timer.schedule(trace.task("a"),0.02f); Timer.schedule(trace.task("b"),0); Timer.instance().clear(); trace.add(""+Timer.instance().isEmpty()); Timer.schedule(trace.task("c"),0.06f);', 2)
    yield TIMER, 'clear()', wait('var a=trace.task("a"); Timer.schedule(a,0.02f); Timer.instance().clear(); trace.add(""+a.isScheduled()+a.getExecuteTimeMillis()); Timer.schedule(a,0.02f);', 2)
    yield TIMER, 'delay(long)', wait('Timer.schedule(trace.task("a"),0.02f); Timer.instance().delay(90); Timer.schedule(trace.task("b"),0.05f);', 2)
    yield TIMER, 'stop()', wait(own + 't.scheduleTask(trace.task("a"),0.02f); t.stop(); t.stop(); Timer.schedule(trace.task("b"),0.08f);', 1)
    yield TIMER, 'start()', wait('var t=trace.timer(); t.scheduleTask(trace.task("a"),0.03f); t.stop(); Timer.schedule(trace.task("b"),0.08f);', 2, 'if(trace.count==1) trace.timer().start();')
    yield TIMER, 'start()', wait(own + 't.start(); t.start(); t.postTask(trace.task("a")); Timer.schedule(trace.task("b"),0.08f);', 2)
    cancel = 'var a=trace.task("a"); Timer.schedule(a,0.02f); '
    yield TASK, 'cancel()', wait(cancel + 'a.cancel(); a.cancel(); trace.add(""+a.isScheduled()); Timer.schedule(trace.task("b"),0.06f);', 2)
    yield TASK, 'cancel()', wait('var a=trace.task("a"); Timer.schedule(a,0.01f,0.01f); trace.held=a;', 0, 'if(trace.count==3) trace.held.cancel(); if(trace.count>=3 && frame>200) Gdx.app.exit();')
    yield TASK, 'isScheduled()', wait('var a=trace.task("a"); trace.add(""+a.isScheduled()); Timer.schedule(a,0.02f); trace.add(""+a.isScheduled()); trace.held=a;', 0,
                                    'if(trace.count==3) { trace.add(""+trace.held.isScheduled()); Gdx.app.exit(); }')
    yield TASK, 'getExecuteTimeMillis()', wait(cancel + 'var b=trace.task("b"); trace.add(""+b.getExecuteTimeMillis()); Timer.schedule(b,1.02f); var gap=b.getExecuteTimeMillis()-a.getExecuteTimeMillis(); trace.add(""+(gap>=1000 && gap<1200)); a.cancel(); trace.add(""+a.getExecuteTimeMillis());', 3)
    yield TASK, 'run()', wait('trace.task("a").run();', 1)
    yield TASK, '<init>()', wait('var a=trace.task("a"); trace.add(""+a.isScheduled()+a.getExecuteTimeMillis());', 1)
    yield TASK, '<init>()', 'var trace=new AppTrace(); return trace.early();'
    twice = cancel + 'try { Timer.schedule(a,0.5f); } catch(Exception e) { trace.add(e.getMessage()); }'
    yield TIMER, one, wait(twice, 2)


def fixtures():
    yield from applications()
    yield from timers()
    for owner, method, setup, result in headless_audio_cases.observations():
        yield owner, method, run(f'if(frame==1) {{ var a=Gdx.audio; {setup}trace.add(""+({result})); Gdx.app.exit(); }}')


def type_checks():
    for owner, name in ((TIMER, 'Timer'), (TASK, 'Task'), (ADAPTER, 'ApplicationAdapter')):
        yield owner, '@type', f'app{name}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'appCase{i}()'


def convert(body):
    body = body.replace('new AppStep() { public void at(int frame) {', '(frame:number)=>{').replace(' } }); return trace.log', ' }); return trace.log').replace('->', '=>').replace('for(int ', 'for(let ').replace('var ', 'let ').replace('Runnable ', 'let ')
    body = body.replace('catch(Exception e)', 'catch(e:any)').replace('e.getMessage()', 'e.message')
    import re
    body = re.sub(r'new (?:short|float)\[\]\{([^}]*)\}', r'[\1]', body)
    return re.sub(r'(?<=\d)f\b', '', body)


def helpers(language):
    java = language == 'java'
    for name, value, other in (('Timer', 'trace.newTimer()', 'trace.adapter()'), ('Task', 'trace.newTask()', 'trace.newTimer()'), ('ApplicationAdapter', 'trace.adapter()', 'trace.newTask()')):
        if java:
            yield (f'static Object app{name}Type() {{ var trace=new AppTrace(); trace.begin(); Object wide={value}; Object other={other}; '
                   f'var answer=wide instanceof {name} && !(other instanceof {name}); trace.end(); return answer; }}\n')
        else:
            yield (f'function app{name}Type() {{ const trace=new AppTrace(); trace.begin(); const wide:unknown={value}; const other:unknown={other}; '
                   f'const answer=ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},other); trace.end(); return answer; }}\n')
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object appCase{i}() {{ {body} }}\n' if java else f'function appCase{i}():any {{ {convert(body)} }}\n'


def imports(directory):
    """Drive the pinned headless backend and the ZX host through the same script."""
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/AppStep.java').write_text('package probes;\npublic interface AppStep { void at(int frame); }\n')
    (directory/'fixture/AppTrace.java').write_text('''package probes;
import com.badlogic.gdx.*;
import com.badlogic.gdx.backends.headless.*;
import com.badlogic.gdx.utils.Timer;
public class AppTrace implements ApplicationListener {
    static final class Host extends HeadlessApplication {
        Host(ApplicationListener listener, HeadlessApplicationConfiguration config) { super(listener, config); }
        void join() { try { mainLoopThread.join(); } catch (InterruptedException e) { throw new RuntimeException(e); } }
    }
    public String log = "";
    public int stopAfter, count;
    public Timer.Task held;
    private Timer shared;
    private AppStep step;
    private int frame;
    private long start;
    private Application app; private Files files; private Net net; private Audio audio; private Graphics graphics; private Input input;
    public void add(String text) { log += text + ";"; count++; }
    public void begin() {
        app = Gdx.app; files = Gdx.files; net = Gdx.net; audio = Gdx.audio; graphics = Gdx.graphics; input = Gdx.input;
        var config = new HeadlessApplicationConfiguration();
        config.updatesPerSecond = -1;
        var host = new Host(new ApplicationAdapter() {}, config);
        host.join();
    }
    public void end() { Gdx.app = app; Gdx.files = files; Gdx.net = net; Gdx.audio = audio; Gdx.graphics = graphics; Gdx.input = input; }
    public boolean finish(boolean value) { end(); return value; }
    private void host(ApplicationListener listener) {
        app = Gdx.app; files = Gdx.files; net = Gdx.net; audio = Gdx.audio; graphics = Gdx.graphics; input = Gdx.input;
        var config = new HeadlessApplicationConfiguration();
        config.updatesPerSecond = 500;
        new Host(listener, config).join();
        end();
    }
    public void run(AppStep value) { step = value; start = System.nanoTime(); host(this); }
    public void idle() { host(new ApplicationAdapter() { public void render() { add("r"); Gdx.app.exit(); } }); }
    public ApplicationListener listener() { return this; }
    public ApplicationListener adapter() { return new ApplicationAdapter() {}; }
    public void create() { step.at(0); }
    public void resize(int width, int height) {}
    public void render() {
        step.at(++frame);
        if (stopAfter > 0 && count >= stopAfter || System.nanoTime() - start > 5000000000L) Gdx.app.exit();
    }
    public void pause() { log += "pause;"; }
    public void resume() { log += "resume;"; }
    public void dispose() { log += "dispose"; }
    public Timer.Task task(String name) { return new Timer.Task() { public void run() { add(name); } }; }
    public Timer.Task newTask() { return task("n"); }
    public Timer newTimer() { return new Timer(); }
    public Timer timer() { if (shared == null) shared = new Timer(); return shared; }
    public String early() {
        app = Gdx.app;
        Gdx.app = null;
        try { task("a"); return "made"; } catch (IllegalStateException e) { return e.getMessage(); } finally { Gdx.app = app; }
    }
    public Throwable failure(String text) { return new RuntimeException(text); }
    public LifecycleListener watcher(String name) {
        return new LifecycleListener() {
            public void pause() { log += name + ":pause;"; }
            public void resume() { log += name + ":resume;"; }
            public void dispose() { log += name + ":dispose;"; }
        };
    }
    public ApplicationLogger logger() {
        return new ApplicationLogger() {
            public void log(String tag, String text) { add("log:" + tag + "/" + text); }
            public void log(String tag, String text, Throwable e) { add("log:" + tag + "/" + text + "/" + e.getMessage()); }
            public void error(String tag, String text) { add("error:" + tag + "/" + text); }
            public void error(String tag, String text, Throwable e) { add("error:" + tag + "/" + text + "/" + e.getMessage()); }
            public void debug(String tag, String text) { add("debug:" + tag + "/" + text); }
            public void debug(String tag, String text, Throwable e) { add("debug:" + tag + "/" + text + "/" + e.getMessage()); }
        };
    }
}
''')
    (directory/'app-trace.ts').write_text(f'''import {{createApplication, ApplicationAdapter, Gdx, Timer, type Application, type ApplicationListener, type ApplicationLogger, type LifecycleListener, type Task}} from "{ROOT}/modules/gdx/game.c";
import {{ApplicationType}} from "{ROOT}/modules/gdx/contracts.c";
import {{closeViewHost}} from "./views.ts";
''' + '''
export class AppStep { at(frame:number):void {} }
export class AppTrace {
    log=""; stopAfter=0; count=0; held:any=null;
    shared:Timer|null=null;
    app:any=null;
    script:ApplicationListener|null=null;
    add(text:string){ this.log+=text+";"; this.count++; }
    graphics:any=null; input:any=null;
    hold(){ this.app=Gdx.app; this.graphics=Gdx.graphics; this.input=Gdx.input; }
    begin(){ this.hold(); closeViewHost(); createApplication(new ApplicationAdapter()).dispose(); }
    end(){ Gdx.app=this.app; Gdx.graphics=this.graphics; Gdx.input=this.input; }
    finish(value:boolean){ this.end(); return value; }
    host(listener:ApplicationListener){
        this.hold();
        closeViewHost();
        const previousAudio=Gdx.audio;
        const host=createApplication(listener,ApplicationType.HeadlessDesktop);
        while(host.frame(Date.now(),640,360)) {}
        if(Gdx.audio!==previousAudio) throw new Error("headless audio leaked past disposal");
        this.end();
    }
    run(script:AppStep|((frame:number)=>void)){
        const step=typeof script==="function" ? script : (frame:number)=>script.at(frame);
        const trace=this, start=Date.now();
        let frame=0;
        this.script={
            create(){ step(0); }, resize(){},
            render(){
                step(++frame);
                if(trace.stopAfter>0 && trace.count>=trace.stopAfter || Date.now()-start>5000) Gdx.app.exit();
            },
            pause(){ trace.log+="pause;"; }, resume(){ trace.log+="resume;"; }, dispose(){ trace.log+="dispose"; }
        };
        this.host(this.script);
    }
    idle(){ const trace=this, listener=new ApplicationAdapter(); listener.render=()=>{ trace.add("r"); Gdx.app.exit(); }; this.host(listener); }
    listener(){ return this.script; }
    adapter(){ return new ApplicationAdapter(); }
    task(name:string):Task{ const trace=this, task=new Timer.Task(); task.run=()=>{ trace.add(name); }; return task; }
    newTask(){ return this.task("n"); }
    newTimer(){ return new Timer(); }
    timer():Timer{ if(this.shared===null) this.shared=new Timer(); return this.shared as Timer; }
    early(){
        this.app=Gdx.app;
        Gdx.app=null as any;
        let answer="made";
        try { this.task("a"); } catch(e:any) { answer=e.message; }
        Gdx.app=this.app;
        return answer;
    }
    failure(text:string){ return new Error(text); }
    watcher(name:string):LifecycleListener{
        const trace=this;
        return {pause(){ trace.log+=name+":pause;"; },resume(){ trace.log+=name+":resume;"; },dispose(){ trace.log+=name+":dispose;"; }};
    }
    logger():ApplicationLogger{
        const trace=this;
        const line=(kind:string)=>(tag:string,text:string,error?:any)=>trace.add(kind+":"+tag+"/"+text+(error===undefined?"":"/"+error.message));
        return {log:line("log"),error:line("error"),debug:line("debug")};
    }
}
''')
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.AppTrace app-trace.ts\nprobes.AppStep app-trace.ts\n')
    return f'import probes.AppTrace;\nimport probes.AppStep;\nimport {TIMER};\nimport {TIMER}.Task;\nimport {ADAPTER};\n', 'import {AppTrace} from "./app-trace.ts";\n'
