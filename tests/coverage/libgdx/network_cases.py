"""Sockets, HTTP requests, and input sent from one program to another. Both sides run against the same small web server, and
sockets only reach servers of the same program."""
import json
import re
import socket
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from app_cases import run
from device_cases import INPUT
from pixmap_cases import FAIL
from skin_file_cases import ts
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.'
NET, CLIENT = G+'Net', G+'net.NetJavaImpl'
REPLY, HEARD = NET+'$HttpResponse', NET+'$HttpResponseListener'
SOCKET, SERVER = G+'net.Socket', G+'net.ServerSocket'
LINK, LISTEN = G+'net.NetJavaSocketImpl', G+'net.NetJavaServerSocketImpl'
REMOTE, SENDER = G+'input.RemoteInput', G+'input.RemoteSender'
WATCH = REMOTE+'$RemoteInputListener'
TEXT, PROTOCOL = 'java.lang.String', NET+'$Protocol'
REQUEST, HINTS, SERVER_HINTS = NET+'$HttpRequest', G+'net.SocketHints', G+'net.ServerSocketHints'
ASK, KIND, OBSERVER = INPUT+'$TextInputListener', INPUT+'$OnscreenKeyboardType', INPUT+'$KeyboardHeightObserver'


def free_ports(count):
    held = [socket.socket() for _ in range(count)]
    for each in held:
        each.bind(('127.0.0.1', 0))
    ports = [each.getsockname()[1] for each in held]
    for each in held:
        each.close()
    return ports


# The web server, sockets, a port where nobody listens, the sender, and one port for each remote input.
WEB, OPEN, CLOSED, SEND, *REMOTES = free_ports(8)


class Pages(BaseHTTPRequestHandler):
    """Every address of the test server."""
    protocol_version = 'HTTP/1.1'

    def log_message(self, *_):
        pass

    def answer(self, status, body=b'', *headers):
        # Fetch cannot expose a manual redirect or repeated field lines. Send
        # the same response metadata explicitly to clients that request it.
        if self.headers.get('Ziran-Accept-Metadata') == '1':
            metadata = json.dumps(dict(status=status, headers=headers))
            headers = (*headers, ('Ziran-Http-Metadata', metadata))
            if 300 <= status < 400:
                status = 200
        self.send_response(status)
        for name, value in (*headers, ('Access-Control-Allow-Origin', '*'), ('Access-Control-Expose-Headers', '*'), ('Content-Length', str(len(body)))):
            if name != 'Content-Length' or status != 204:
                self.send_header(name, value)
        self.end_headers()
        self.wfile.write(body)

    def do_OPTIONS(self):
        self.answer(204, b'', ('Access-Control-Allow-Methods', 'GET, POST, PUT, DELETE, OPTIONS'),
                    ('Access-Control-Allow-Headers', 'Content-Type, X-Ask, Ziran-Accept-Metadata'))

    def serve(self):
        body = self.rfile.read(int(self.headers.get('Content-Length') or 0))
        path = self.path.split('?')[0]
        if path == '/moved':
            return self.answer(302, b'moved', ('Location', '/echo?from=moved'))
        if path == '/near/moved':
            return self.answer(301, b'', ('Location', 'echo'))
        if path == '/round':
            return self.answer(302, b'', ('Location', '/round'))
        if path == '/bytes':
            return self.answer(200, bytes(range(256)), ('Content-Type', 'application/octet-stream'))
        if path == '/none':
            return self.answer(204)
        if path == '/gone':
            return self.answer(404, 'not hére'.encode())
        if path == '/broken':
            return self.answer(500, b'broken')
        if path == '/slow':
            time.sleep(0.4)
        if path == '/tags':
            return self.answer(200, b'tags', ('X-Tag', 'one'), ('X-Tag', 'two'), ('X-Other', 'three'))
        # libcurl names a type for every body, so ziran/http does as well; Java does so for POST only.
        kind = self.headers.get('Content-Type') or '' if self.command == 'POST' else ''
        text = '|'.join((self.command, self.path, body.hex(), self.headers.get('X-Ask') or '', kind))
        self.answer(200, text.encode(), ('X-Tag', 'echo'))

    do_GET = do_POST = do_PUT = do_DELETE = serve


def serve():
    web = ThreadingHTTPServer(('127.0.0.1', WEB), Pages)
    web.daemon_threads = True
    web.handle_error = lambda *_: None  # A cancelled request closes its connection.
    threading.Thread(target=web.serve_forever, daemon=True).start()


STARTED = []
BEGIN, END = 'var g=new NetTrace(); ', ' return g.log;'

MAKES = f'<init>({PROTOCOL},{TEXT},int,{HINTS})', f'<init>(java.net.Socket,{HINTS})'
SERVES = f'<init>({PROTOCOL},int,{SERVER_HINTS})', f'<init>({PROTOCOL},{TEXT},int,{SERVER_HINTS})'
WIRE = 'isConnected()', 'getInputStream()', 'getOutputStream()', 'getRemoteAddress()'


def sockets():
    def body(call):
        return BEGIN+f'try {{ {call} }} {FAIL}'+END
    for way in range(6):
        talk = body(f'g.talk({way});')
        for member in WIRE:
            yield SOCKET, member, talk
            yield LINK, member, talk
        yield LINK, MAKES[way == 5], talk
        yield LISTEN, SERVES[way % 2], talk
        for owner in (SERVER, LISTEN):
            yield owner, f'accept({HINTS})', talk
            yield owner, 'getProtocol()', talk
        yield LINK, 'dispose()', talk
        yield LISTEN, 'dispose()', talk
    for way, owner, member in ((0, LINK, MAKES[0]), (1, LISTEN, SERVES[0]), (1, LISTEN, SERVES[1]), (2, LISTEN, f'accept({HINTS})'), (3, LISTEN, 'dispose()'), (4, LINK, 'getInputStream()'),
                               (4, LINK, 'getOutputStream()'), (4, LINK, 'dispose()'), (4, LINK, 'isConnected()'), (5, LINK, 'getRemoteAddress()')):
        yield owner, member, body(f'g.refuse({way});')
    services = {'newServerSocket(%s,int,%s)' % (PROTOCOL, SERVER_HINTS): 0, 'newServerSocket(%s,%s,int,%s)' % (PROTOCOL, TEXT, SERVER_HINTS): 1, 'newClientSocket(%s,%s,int,%s)' % (PROTOCOL, TEXT, HINTS): 0}
    for member, way in services.items():
        yield NET, member, BEGIN+run(f'g.serving({way}); trace.add(g.log); Gdx.app.exit();')
    yield NET, f'openURI({TEXT})', BEGIN+run('Gdx.app.setApplicationLogger(trace.logger()); trace.add(""+Gdx.net.openURI("::")); Gdx.app.exit();')


def requests():
    replies = f'getStatus() getResult() getResultAsString() getResultAsStream() getHeader({TEXT}) getHeaders()'.split()
    ways = 21
    for own in (False, True):
        for way in range(ways):
            body = BEGIN+run(f'if(frame==0) g.request({way},{str(own).lower()}); if(g.finished()) {{ trace.add(g.log); Gdx.app.exit(); }}')
            owner = CLIENT if own else NET
            for member in (f'sendHttpRequest({REQUEST},{HEARD})', f'isHttpRequestPending({REQUEST})'):
                yield owner, member, body
            if way == 15:
                yield owner, f'cancelHttpRequest({REQUEST})', body
                yield HEARD, 'cancelled()', body
            if way in (12, 13, 14, 18):
                yield HEARD, 'failed(java.lang.Throwable)', body
            elif way != 15:
                yield HEARD, f'handleHttpResponse({REPLY})', body
                for member in replies:
                    yield REPLY, member, body
            if own:
                yield CLIENT, '<init>(int)' if way % 2 else '<init>()', body


STATES = ('getAccelerometerX() getAccelerometerY() getAccelerometerZ() getGyroscopeX() getGyroscopeY() getGyroscopeZ() getMaxPointers() getX() getX(int) getY() getY(int) getDeltaX() getDeltaX(int) getDeltaY() getDeltaY(int) '
          'isTouched() justTouched() isTouched(int) getPressure() getPressure(int) isButtonPressed(int) isButtonJustPressed(int) isKeyPressed(int) isKeyJustPressed(int) getAzimuth() getPitch() getRoll() getInputProcessor() '
          'getRotation() getNativeOrientation() isCursorCatched() isCatchKey(int) getCurrentEventTime() getRotationMatrix(float[]) isConnected() getIPs() ips run()').split()
STATES += [f'setInputProcessor({G}InputProcessor)', f'isPeripheralAvailable({INPUT}$Peripheral)', 'setOnscreenKeyboardVisible(boolean)', f'setOnscreenKeyboardVisible(boolean,{KIND})', f'openTextInputField({G}input.NativeInputConfiguration)',
           'closeTextInputField(boolean)', f'setKeyboardHeightObserver({OBSERVER})', 'vibrate(int)', 'vibrate(int,boolean)', 'vibrate(int,int,boolean)', f'vibrate({INPUT}$VibrationType)', 'setCatchKey(int,boolean)',
           'setCursorCatched(boolean)', 'setCursorPosition(int,int)']
SHARED = ('getMaxPointers()', 'getInputProcessor()', f'setInputProcessor({G}InputProcessor)', 'isTextInputFieldOpened()', f'closeTextInputField(boolean,{G}input.NativeInputConfiguration$NativeInputCloseCallback)')


def remotes():
    makes = f'<init>(int,{WATCH})', f'<init>({WATCH})', '<init>(int)', '<init>()'
    for way, make in enumerate(makes):
        body = BEGIN+run(f'if(frame==0) g.remote({way}); if(g.arrived()) {{ trace.add(g.log); Gdx.app.exit(); }}')
        for member in (*STATES, make):
            yield REMOTE, member, body
        for member in SHARED:
            yield INPUT, member, body
        if way < 2:
            yield WATCH, 'onConnected()', body
            yield WATCH, 'onDisconnected()', body
        else:
            yield REMOTE, 'DEFAULT_PORT', body
    for way, extra in ((0, ''), (1, ','+KIND)):
        body = BEGIN+f'g.question({way});'+END
        member = f'getTextInput({ASK},{TEXT},{TEXT},{TEXT}{extra})'
        yield REMOTE, member, body
        yield INPUT, member, body
        yield ASK, f'input({TEXT})' if way else 'canceled()', body
    for way in range(3):
        body = BEGIN+f'try {{ g.sender({way}); }} {FAIL}'+END
        for member in f'<init>({TEXT},int) isConnected() sendUpdate() keyDown(int) keyUp(int) keyTyped(char) touchDown(int,int,int,int) touchUp(int,int,int,int) touchCancelled(int,int,int,int) touchDragged(int,int,int) mouseMoved(int,int) scrolled(float,float)'.split():
            yield SENDER, member, body


TYPES = NET, REPLY, HEARD, SOCKET, SERVER, CLIENT, LINK, LISTEN, REMOTE, WATCH


def fixtures():
    for group in (sockets, requests, remotes):
        yield from group()


def type_checks():
    for i, owner in enumerate(TYPES):
        yield owner, TYPE, f'new NetTrace().family({i})'


def cases():
    yield from type_checks()
    seen = {}
    for owner, member, body in fixtures():
        yield owner, member, f'netCase{seen.setdefault(body, len(seen))}()'


def helpers(language):
    for i, body in enumerate(dict.fromkeys(body for _, _, body in fixtures())):
        # A remote input holds its port until the program ends, so one body runs once for all of its members.
        if language == 'java':
            yield f'static Object netHeld{i}; static Object netCase{i}() {{ if(netHeld{i}==null) netHeld{i}=netRun{i}(); return netHeld{i}; }} static Object netRun{i}() {{ {body} }}\n'
        else:
            text = re.sub(r'new AppStep\(\) \{ public void at\(int frame\) \{(.*)\} \}\); return', r'(frame:number)=>{\1}); return', body)
            yield f'let netHeld{i}:any; function netCase{i}():any {{ if(netHeld{i}===undefined) netHeld{i}=netRun{i}(); return netHeld{i}; }} function netRun{i}():any {{ {ts(text)} }}\n'


JAVA = r"""package probes;
import com.badlogic.gdx.*;
import com.badlogic.gdx.Net.*;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.input.*;
import com.badlogic.gdx.net.*;
import java.io.*;
import java.lang.reflect.Proxy;
import java.net.HttpURLConnection;
import java.util.*;
public class NetTrace extends DeviceTrace {
    static final int WEB = %WEB%, OPEN = %OPEN%, CLOSED = %CLOSED%, SEND = %SEND%; static final int[] REMOTES = {%REMOTES%};
    static {
        System.setProperty("java.awt.headless", "true");
        System.setOut(new PrintStream(new FileOutputStream(FileDescriptor.out), true) { @Override public void println(String text) { if (text == null || !text.startsWith("listening, port")) super.println(text); } });
    }
    interface Answer { Object give(String name, Object[] args); }
    /** An interface whose methods all go to one place. */
    @SuppressWarnings("unchecked") static <T> T fake(Class<T> type, Answer answer) {
        return (T)Proxy.newProxyInstance(type.getClassLoader(), new Class[] {type}, (self, method, args) -> {
            Object value = answer.give(method.getName(), args); Class<?> kind = method.getReturnType();
            return value != null || !kind.isPrimitive() || kind == void.class ? value : kind == boolean.class ? (Object)false : kind == float.class ? (Object)0f : (Object)0;
        });
    }
    private void gather(InputStream in, int count) throws IOException { for (int i = 0; i < count; i++) log += in.read() + ","; }
    public void talk(int way) throws IOException {
        ServerSocket server = way % 2 == 0 ? new NetJavaServerSocketImpl(Protocol.TCP, OPEN, way < 2 ? null : new ServerSocketHints()) : new NetJavaServerSocketImpl(Protocol.TCP, "localhost", OPEN, way < 2 ? null : new ServerSocketHints());
        Socket a = null, b = null;
        try {
            a = way == 5 ? new NetJavaSocketImpl(new java.net.Socket("127.0.0.1", OPEN), way < 4 ? null : new SocketHints()) : new NetJavaSocketImpl(Protocol.TCP, way < 3 ? "localhost" : "127.0.0.1", OPEN, way < 4 ? null : new SocketHints());
            b = server.accept(way < 3 ? null : new SocketHints());
            log += server.getProtocol() + "" + a.isConnected() + b.isConnected() + (way == 5 ? "" : a.getRemoteAddress().replace("" + OPEN, "PORT")) + b.getRemoteAddress().startsWith("/127.0.0.1:") + ";";
            OutputStream out = a.getOutputStream(); out.write(7); out.write(new byte[] {1, -2, 3}); out.write(new byte[] {9, 8, 7, 6}, 1, 2); out.flush(); gather(b.getInputStream(), 6);
            int size = way < 3 ? 9000 : 1500; byte[] sent = new byte[size]; for (int i = 0; i < sent.length; i++) sent[i] = (byte)(i * 7); b.getOutputStream().write(sent); b.getOutputStream().write(5);
            byte[] got = new byte[1000]; int all = 0, sum = 0; while (all < size + 1) { int n = a.getInputStream().read(got, 0, 999); for (int i = 0; i < n; i++) sum = sum * 31 + got[i]; all += n; }
            log += all + "/" + sum + "/" + a.getInputStream().read(got, 3, 0) + ";";
            if (way == 3) a.getOutputStream().close(); else a.dispose(); gather(b.getInputStream(), 2); log += a.isConnected();
        } finally { if (a != null) a.dispose(); if (b != null) b.dispose(); server.dispose(); }
    }
    private void cause(Exception e) { log += fault(e) + (e.getCause() != null) + ";"; }
    public void refuse(int way) {
        ServerSocketHints soon = new ServerSocketHints(); soon.acceptTimeout = 30; ServerSocket s = way == 0 ? null : new NetJavaServerSocketImpl(Protocol.TCP, OPEN, soon);
        if (way == 0) for (String host : new String[] {"localhost", "127.0.0.1"}) try { new NetJavaSocketImpl(Protocol.TCP, host, CLOSED, null); log += "open"; } catch (Exception e) { log += e.getMessage().replace("" + CLOSED, "PORT") + (e.getCause() != null) + ";"; }
        if (way == 1) for (int i = 0; i < 2; i++) try { if (i == 0) new NetJavaServerSocketImpl(Protocol.TCP, OPEN, null); else new NetJavaServerSocketImpl(Protocol.TCP, "127.0.0.1", OPEN, null); log += "open"; } catch (Exception e) { log += e.getMessage().replace("" + OPEN, "PORT") + (e.getCause() != null) + ";"; }
        if (way == 2) try { s.accept(null); } catch (Exception e) { cause(e); }
        if (way == 3) { s.dispose(); s.dispose(); try { s.accept(null); } catch (Exception e) { cause(e); } }
        if (way > 3) {
            Socket c = new NetJavaSocketImpl(Protocol.TCP, "localhost", OPEN, null); s.accept(null).dispose(); c.dispose(); c.dispose(); log += c.isConnected();
            if (way == 4) { try { c.getInputStream(); } catch (Exception e) { cause(e); } try { c.getOutputStream(); } catch (Exception e) { cause(e); } }
            else try { c.getRemoteAddress(); } catch (NullPointerException e) { log += "null"; }
        }
        if (s != null) s.dispose();
    }
    public void serving(int way) {
        ServerSocket s = way == 0 ? Gdx.net.newServerSocket(Protocol.TCP, OPEN, null) : Gdx.net.newServerSocket(Protocol.TCP, "localhost", OPEN, null); Socket c = Gdx.net.newClientSocket(Protocol.TCP, "localhost", OPEN, null), d = s.accept(null);
        try { c.getOutputStream().write(65); gather(d.getInputStream(), 1); } catch (IOException e) { log += e; } c.dispose(); d.dispose(); s.dispose();
    }
    private volatile boolean done;
    public boolean finished() { return done; }
    public void request(int way, boolean own) {
        NetJavaImpl client = !own ? null : way % 2 == 1 ? new NetJavaImpl(2) : new NetJavaImpl(); String[] at = {"/echo", "/echo", "/echo", "/echo", "/echo", "/echo", "/gone", "/moved", "/moved", "/bytes", "/bytes", "/tags", "", "", "", "/slow", "/moved", "/none", "/tags", "/broken", "/near/moved"};
        String[] how = {"GET", "GET", "POST", "POST", "PUT", "DELETE", "GET", "GET", "GET", "GET", "GET", "GET", "GET", "GET", "GET", "GET", "POST", "GET", "GET", "GET", "get"};
        HttpRequest r = new HttpRequest(way == 20 ? "GET" : how[way]); r.setUrl(way == 12 ? null : way == 13 ? "nope" : way == 14 ? "http://127.0.0.1:" + CLOSED + "/" : "http://127.0.0.1:" + WEB + at[way]); r.setTimeOut(way % 3 == 0 ? 0 : 5000);
        if (way == 0) r.setHeader("X-Ask", "yes"); if (way == 1) r.setContent("a=1&b=2"); if (way == 2 || way == 4 || way == 16) r.setContent("héllo\u20ac"); if (way == 3) { r.setHeader("Content-Type", "text/x"); r.setContent(new ByteArrayInputStream(new byte[] {1, 2, -3}), 3); }
        HttpURLConnection.setFollowRedirects(way != 8); r.setFollowRedirects(way != 8);
        HttpResponseListener heard = new HttpResponseListener() {
            public void handleHttpResponse(HttpResponse a) {
                if (way == 18) { log += "got;"; throw new IllegalStateException("mine"); }
                log += a.getStatus().getStatusCode() + "/" + a.getHeader("x-tag") + a.getHeader("X-None") + a.getHeader("location");
                List<String> tags = a.getHeaders().get("X-Tag"); if (tags != null) for (String tag : tags) log += tag + ",";
                if (way == 10) try { InputStream in = a.getResultAsStream(); gather(in, 5); byte[] rest = new byte[300]; int all = 0, n; while ((n = in.read(rest)) != -1) all += n; log += all; } catch (IOException e) { log += e; }
                else if (way == 9) { byte[] all = a.getResult(); int sum = 0; for (byte b : all) sum = sum * 31 + b; log += all.length + "/" + sum; }
                else log += a.getResultAsString();
                log += ";" + a.getResult().length; done = true;
            }
            public void failed(Throwable t) { log += "failed" + (way == 12 || way == 18 ? t.getMessage() : ""); done = true; }
            public void cancelled() { log += "cancelled;"; }
        };
        if (own) client.sendHttpRequest(r, heard); else Gdx.net.sendHttpRequest(r, heard);
        if (way == 15) {
            log += own ? client.isHttpRequestPending(r) : Gdx.net.isHttpRequestPending(r); if (own) client.cancelHttpRequest(r); else Gdx.net.cancelHttpRequest(r); if (own) client.cancelHttpRequest(r); else Gdx.net.cancelHttpRequest(r);
            log += own ? client.isHttpRequestPending(r) : Gdx.net.isHttpRequestPending(r); done = true;
        }
    }
    private RemoteInput far; private Socket near; private Graphics screen; private volatile int left, joined; private int stage, kind;
    private void word(ByteArrayOutputStream to, int... values) { for (int v : values) for (int i = 24; i >= 0; i -= 8) to.write(v >> i); }
    private void singles(ByteArrayOutputStream to, float... values) { for (float v : values) word(to, Float.floatToIntBits(v)); }
    private Graphics display() { return fake(Graphics.class, (name, args) -> name.equals("getWidth") ? (Object)640 : name.equals("getHeight") ? (Object)480 : null); }
    private InputProcessor ears() {
        return new InputProcessor() {
            public boolean keyDown(int k) { log += "down" + k + ";"; return true; } public boolean keyUp(int k) { log += "up" + k + ";"; return true; } public boolean keyTyped(char c) { log += "typed" + (int)c + ";"; return true; }
            public boolean touchDown(int x, int y, int p, int b) { log += "press" + x + "," + y + "," + p + "," + b + ";"; return true; } public boolean touchUp(int x, int y, int p, int b) { log += "lift" + x + "," + y + "," + p + "," + b + ";"; return true; }
            public boolean touchCancelled(int x, int y, int p, int b) { return true; } public boolean touchDragged(int x, int y, int p) { log += "drag" + x + "," + y + "," + p + "," + far.getX(p) + ";"; return true; } public boolean mouseMoved(int x, int y) { return true; } public boolean scrolled(float x, float y) { return true; }
        };
    }
    public void remote(int way) {
        kind = way; screen = Gdx.graphics; Gdx.graphics = display(); int port = REMOTES[way]; if (way % 2 == 1) RemoteInput.DEFAULT_PORT = port;
        RemoteInput.RemoteInputListener watch = new RemoteInput.RemoteInputListener() { public void onConnected() { joined++; } public void onDisconnected() { left++; } };
        far = way == 0 ? new RemoteInput(port, watch) : way == 1 ? new RemoteInput(watch) : way == 2 ? new RemoteInput(port) : new RemoteInput(); InputProcessor ears = way == 2 ? null : ears(); far.setInputProcessor(ears); log += (far.getInputProcessor() == ears) + ";";
        near = new NetJavaSocketImpl(Protocol.TCP, "127.0.0.1", port, null); ByteArrayOutputStream b = new ByteArrayOutputStream(); b.write(way == 1 ? 0 : 1);
        if (way != 1) { word(b, RemoteSender.SIZE); singles(b, 320, 240); } word(b, RemoteSender.ACCEL); singles(b, 1.5f, -2, 0.1f); word(b, RemoteSender.COMPASS); singles(b, 3, 4, 5.25f); word(b, RemoteSender.GYRO); singles(b, 7, 8, 9);
        word(b, RemoteSender.TOUCH_DOWN, 10, 21, 0, RemoteSender.TOUCH_DRAGGED, 33, 50, 0, RemoteSender.TOUCH_DOWN, 0, 5, 3, RemoteSender.KEY_DOWN, 29, RemoteSender.KEY_DOWN, 29, RemoteSender.KEY_DOWN, 30, RemoteSender.KEY_TYPED); b.write(0x20); b.write(0xac);
        word(b, RemoteSender.TOUCH_UP, 3, 4, 3, RemoteSender.KEY_UP, 30, RemoteSender.KEY_UP, 31); if (way == 3) word(b, 42); if (way % 2 == 0) word(b, RemoteSender.KEY_DOWN, 200); else word(b, RemoteSender.TOUCH_DRAGGED, 5, 6, 19, RemoteSender.TOUCH_DOWN, 7, 8, 19);
        try { near.getOutputStream().write(b.toByteArray()); } catch (IOException e) { log += e; }
    }
    /** True once the last event has arrived, everything is written down, and the connection has ended. */
    public boolean arrived() {
        if (stage == 0 && (far.isKeyPressed(200) || far.isTouched(19))) { state(far); near.dispose(); stage = 1; }
        if (stage != 1 || far.isConnected() || kind < 2 && left < 2) return false;
        if (kind < 2) log += joined + "/" + left; Gdx.graphics = screen; return true;
    }
    private void state(RemoteInput r) {
        Input i = r; log += r.isConnected() + "" + (r.ips.length > 0) + (r.getIPs() == r.ips) + (RemoteInput.DEFAULT_PORT == REMOTES[kind]) + i.getMaxPointers() + ";"; float[] m = {5, 6}; i.getRotationMatrix(m);
        r.setOnscreenKeyboardVisible(true); r.setOnscreenKeyboardVisible(true, Input.OnscreenKeyboardType.Email); r.openTextInputField(null); r.closeTextInputField(true); i.closeTextInputField(true, null); r.setKeyboardHeightObserver(null);
        r.vibrate(1); r.vibrate(1, true); r.vibrate(1, 2, true); r.vibrate(Input.VibrationType.LIGHT); r.setCatchKey(4, true); r.setCursorCatched(true); r.setCursorPosition(3, 4);
        log += n(r.getAccelerometerX()) + n(r.getAccelerometerY()) + n(r.getAccelerometerZ()) + "," + n(r.getGyroscopeX()) + n(r.getGyroscopeY()) + n(r.getGyroscopeZ()) + "," + n(r.getAzimuth()) + n(r.getPitch()) + n(r.getRoll()) + ";";
        log += r.getX() + "," + r.getY() + "," + r.getDeltaX() + "," + r.getDeltaY() + r.isTouched() + r.justTouched() + n(r.getPressure()) + r.getRotation() + r.getNativeOrientation() + r.isCursorCatched() + r.isCatchKey(4) + r.getCurrentEventTime() + i.isTextInputFieldOpened() + n(m[0]) + ";";
        for (int p : new int[] {0, 3, 19}) log += r.getX(p) + "," + r.getY(p) + "," + r.getDeltaX(p) + "," + r.getDeltaY(p) + r.isTouched(p) + n(r.getPressure(p)) + ";"; for (int b = 0; b < 2; b++) log += r.isButtonPressed(b) + "" + r.isButtonJustPressed(b);
        for (int k : new int[] {-1, 29, 30, 200, 256, -2}) log += r.isKeyPressed(k) + "" + r.isKeyJustPressed(k) + ";"; for (Input.Peripheral p : Input.Peripheral.values()) log += r.isPeripheralAvailable(p) ? 1 : 0;
        for (int p : new int[] {20, -1}) { try { r.getX(p); } catch (RuntimeException e) { log += "out"; } try { r.isTouched(p); } catch (RuntimeException e) { log += "out"; } } log += ";";
    }
    public void question(int way) {
        Application app = Gdx.app; Input.TextInputListener ears = new Input.TextInputListener() { public void input(String text) { log += "input " + text; } public void canceled() { log += "canceled"; } };
        Input asked = fake(Input.class, (name, args) -> { log += name + args.length + args[1] + args[2] + args[3] + (way == 1 ? args[4] : "") + ";"; if (way == 1) ((Input.TextInputListener)args[0]).input("typed"); else ((Input.TextInputListener)args[0]).canceled(); return null; });
        try { Gdx.app = fake(Application.class, (name, args) -> name.equals("getInput") ? asked : null); RemoteInput r = new RemoteInput(spare()); if (way == 1) r.getTextInput(ears, "title", "text", "hint", Input.OnscreenKeyboardType.Email); else r.getTextInput(ears, "title", "text", "hint"); }
        finally { Gdx.app = app; }
    }
    private int spare() { try (java.net.ServerSocket s = new java.net.ServerSocket(0)) { return s.getLocalPort(); } catch (IOException e) { throw new IllegalStateException(e); } }
    public void sender(int way) throws IOException {
        Application app = Gdx.app; Input input = Gdx.input; Graphics graphics = Gdx.graphics; ServerSocket s = way == 2 ? null : new NetJavaServerSocketImpl(Protocol.TCP, SEND, null); String[] axes = "getAccelerometerX getAccelerometerY getAccelerometerZ getAzimuth getPitch getRoll getGyroscopeX getGyroscopeY getGyroscopeZ".split(" ");
        Gdx.app = fake(Application.class, (name, args) -> { log += name + args[0] + ((String)args[1]).replace("" + CLOSED, "PORT") + ";"; return null; }); Gdx.graphics = display(); InputProcessor[] set = {null};
        Gdx.input = fake(Input.class, (name, args) -> { for (int i = 0; i < axes.length; i++) if (axes[i].equals(name)) return i * 1.25f - 2; if (name.equals("setInputProcessor")) { set[0] = (InputProcessor)args[0]; return null; } return way == 0; });
        try {
            RemoteSender r = new RemoteSender("127.0.0.1", way == 2 ? CLOSED : SEND); log += r.isConnected() + "" + (set[0] == r) + ";"; Socket d = way == 2 ? null : s.accept(null); r.sendUpdate();
            log += r.keyDown(29) + "" + r.keyUp(30) + r.keyTyped('\u20ac') + r.touchDown(1, -2, 3, 4) + r.touchUp(5, 6, 7, 8) + r.touchCancelled(9, 10, 11, 12) + r.touchDragged(13, 14, 15) + r.mouseMoved(1, 2) + r.scrolled(1, 2) + ";";
            if (way != 2) { gather(d.getInputStream(), 1 + 60 + 22 + 64); d.dispose(); for (int i = 0; i < 400 && r.isConnected(); i++) { r.sendUpdate(); try { Thread.sleep(1); } catch (InterruptedException e) { log += e; } } log += r.isConnected() + "" + r.keyDown(1); s.dispose(); }
        } finally { Gdx.app = app; Gdx.input = input; Gdx.graphics = graphics; }
    }
    @Override public String family(int i) { return new Class[] {%CLASSES%}[i].getSimpleName(); }
}
"""

TS = r'''
export class NetTrace extends DeviceTrace {
    WEB=%WEB%; OPEN=%OPEN%; CLOSED=%CLOSED%; SEND=%SEND%; REMOTES:number[]=[%REMOTES%];
    gather(input:any,count:number):void { for(let i=0;i<count;i++) this.log+=input.read()+","; }
    talk(way:number):void {
        const server:any=way%2===0 ? new NetJavaServerSocketImpl(Protocol.TCP,this.OPEN,way<2 ? null : new ServerSocketHints()) : new NetJavaServerSocketImpl(Protocol.TCP,"localhost",this.OPEN,way<2 ? null : new ServerSocketHints());
        let a:any=null, b:any=null;
        try {
            a=way===5 ? new NetJavaSocketImpl(tcpConnect("127.0.0.1",this.OPEN),way<4 ? null : new SocketHints()) : new NetJavaSocketImpl(Protocol.TCP,way<3 ? "localhost" : "127.0.0.1",this.OPEN,way<4 ? null : new SocketHints());
            b=server.accept(way<3 ? null : new SocketHints());
            this.log+=server.getProtocol().toString()+""+a.isConnected()+b.isConnected()+(way===5 ? "" : a.getRemoteAddress().replace(""+this.OPEN,"PORT"))+b.getRemoteAddress().startsWith("/127.0.0.1:")+";";
            const out=a.getOutputStream(); out.write(7); out.write([1,-2,3]); out.write([9,8,7,6],1,2); out.flush(); this.gather(b.getInputStream(),6);
            const size=way<3 ? 9000 : 1500, sent:number[]=[]; for(let i=0;i<size;i++) sent.push(((i*7)<<24)>>24); b.getOutputStream().write(sent); b.getOutputStream().write(5);
            const got:number[]=[]; for(let i=0;i<1000;i++) got.push(0); let all=0, sum=0; while(all<size+1) { const n=a.getInputStream().read(got,0,999); for(let i=0;i<n;i++) sum=(Math.imul(sum,31)+got[i])|0; all+=n; }
            this.log+=all+"/"+sum+"/"+a.getInputStream().read(got,3,0)+";";
            if(way===3) a.getOutputStream().close(); else a.dispose(); this.gather(b.getInputStream(),2); this.log+=a.isConnected();
        } finally { if(a!==null) a.dispose(); if(b!==null) b.dispose(); server.dispose(); }
    }
    cause(e:any):void { this.log+=this.fault(e)+(e.cause!==null)+";"; }
    refuse(way:number):void {
        const soon:any=new ServerSocketHints(); soon.acceptTimeout=30; const s:any=way===0 ? null : new NetJavaServerSocketImpl(Protocol.TCP,this.OPEN,soon);
        if(way===0) for(const host of ["localhost","127.0.0.1"]) try { new NetJavaSocketImpl(Protocol.TCP,host,this.CLOSED,null); this.log+="open"; } catch(e:any) { this.log+=e.message.replace(""+this.CLOSED,"PORT")+(e.cause!==null)+";"; }
        if(way===1) for(let i=0;i<2;i++) try { if(i===0) new NetJavaServerSocketImpl(Protocol.TCP,this.OPEN,null); else new NetJavaServerSocketImpl(Protocol.TCP,"127.0.0.1",this.OPEN,null); this.log+="open"; } catch(e:any) { this.log+=e.message.replace(""+this.OPEN,"PORT")+(e.cause!==null)+";"; }
        if(way===2) try { s.accept(null); } catch(e:any) { this.cause(e); }
        if(way===3) { s.dispose(); s.dispose(); try { s.accept(null); } catch(e:any) { this.cause(e); } }
        if(way>3) {
            const c:any=new NetJavaSocketImpl(Protocol.TCP,"localhost",this.OPEN,null); s.accept(null).dispose(); c.dispose(); c.dispose(); this.log+=c.isConnected();
            if(way===4) { try { c.getInputStream(); } catch(e:any) { this.cause(e); } try { c.getOutputStream(); } catch(e:any) { this.cause(e); } }
            else try { c.getRemoteAddress(); } catch(e:any) { this.log+=e.name==="NullPointerException" ? "null" : e.name; }
        }
        if(s!==null) s.dispose();
    }
    serving(way:number):void {
        const s:any=way===0 ? Gdx.net.newServerSocket(Protocol.TCP,this.OPEN,null) : Gdx.net.newServerSocket(Protocol.TCP,"localhost",this.OPEN,null), c:any=Gdx.net.newClientSocket(Protocol.TCP,"localhost",this.OPEN,null), d:any=s.accept(null);
        c.getOutputStream().write(65); this.gather(d.getInputStream(),1); c.dispose(); d.dispose(); s.dispose();
    }
    done=false;
    finished():boolean { return this.done; }
    request(way:number,own:boolean):void {
        const client:any=!own ? Gdx.net : way%2===1 ? new NetJavaImpl(2) : new NetJavaImpl(), at=["/echo","/echo","/echo","/echo","/echo","/echo","/gone","/moved","/moved","/bytes","/bytes","/tags","","","","/slow","/moved","/none","/tags","/broken","/near/moved"];
        const how=["GET","GET","POST","POST","PUT","DELETE","GET","GET","GET","GET","GET","GET","GET","GET","GET","GET","POST","GET","GET","GET","GET"];
        const r:any=new HttpRequest(how[way]); r.setUrl(way===12 ? null : way===13 ? "nope" : way===14 ? "http://127.0.0.1:"+this.CLOSED+"/" : "http://127.0.0.1:"+this.WEB+at[way]); r.setTimeOut(way%3===0 ? 0 : 5000);
        if(way===0) r.setHeader("X-Ask","yes"); if(way===1) r.setContent("a=1&b=2"); if(way===2 || way===4 || way===16) r.setContent("héllo\u20ac"); if(way===3) { r.setHeader("Content-Type","text/x"); const held=[1,2,253]; r.setContent({read:()=>held.length ? held.shift() : -1,close:()=>{}},3); }
        r.setFollowRedirects(way!==8); const g:any=this;
        client.sendHttpRequest(r,{
            handleHttpResponse(a:any) {
                if(way===18) { g.log+="got;"; throw new Error("mine"); }
                g.log+=a.getStatus().getStatusCode()+"/"+a.getHeader("x-tag")+a.getHeader("X-None")+a.getHeader("location");
                const tags=a.getHeaders().get("X-Tag"); if(tags) for(const tag of tags) g.log+=tag+",";
                if(way===10) { const input=a.getResultAsStream(); g.gather(input,5); const rest:number[]=[]; for(let i=0;i<300;i++) rest.push(0); let all=0, n=0; while((n=input.read(rest))!==-1) all+=n; g.log+=all; }
                else if(way===9) { const all=a.getResult(); let sum=0; for(const b of all) sum=(Math.imul(sum,31)+b)|0; g.log+=all.length+"/"+sum; }
                else g.log+=a.getResultAsString();
                g.log+=";"+a.getResult().length; g.done=true;
            },
            failed(e:any) { g.log+="failed"+(way===12 || way===18 ? e.message : ""); g.done=true; },
            cancelled() { g.log+="cancelled;"; }
        });
        if(way===15) { this.log+=client.isHttpRequestPending(r); client.cancelHttpRequest(r); client.cancelHttpRequest(r); this.log+=client.isHttpRequestPending(r); this.done=true; }
    }
    far:any=null; near:any=null; screen:any=null; left=0; joined=0; stage=0; which=0;
    word(to:number[],...values:number[]):void { for(const v of values) for(let i=24;i>=0;i-=8) to.push((v>>i)&255); }
    singles(to:number[],...values:number[]):void { for(const v of values) { const d=new DataView(new ArrayBuffer(4)); d.setFloat32(0,v); for(let i=0;i<4;i++) to.push(d.getUint8(i)); } }
    display():any { return {getWidth:()=>640,getHeight:()=>480}; }
    ears():any {
        const g:any=this;
        return {keyDown(k:number) { g.log+="down"+k+";"; return true; },keyUp(k:number) { g.log+="up"+k+";"; return true; },keyTyped(c:number) { g.log+="typed"+c+";"; return true; },
            touchDown(x:number,y:number,p:number,b:number) { g.log+="press"+x+","+y+","+p+","+b+";"; return true; },touchUp(x:number,y:number,p:number,b:number) { g.log+="lift"+x+","+y+","+p+","+b+";"; return true; },
            touchDragged(x:number,y:number,p:number) { g.log+="drag"+x+","+y+","+p+","+g.far.getX(p)+";"; return true; }};
    }
    remote(way:number):void {
        const S:any=RemoteSender, G:any=Gdx, g:any=this; this.which=way; this.screen=G.graphics; G.graphics=this.display(); const port=this.REMOTES[way]; if(way%2===1) RemoteInput.DEFAULT_PORT=port;
        const watch={onConnected() { g.joined++; },onDisconnected() { g.left++; }};
        this.far=way===0 ? new RemoteInput(port,watch) : way===1 ? new RemoteInput(watch) : way===2 ? new RemoteInput(port) : new RemoteInput(); const ears:any=way===2 ? null : this.ears(); this.far.setInputProcessor(ears); this.log+=(this.far.getInputProcessor()===ears)+";";
        this.near=new NetJavaSocketImpl(Protocol.TCP,"127.0.0.1",port,null); const b:number[]=[]; b.push(way===1 ? 0 : 1);
        if(way!==1) { this.word(b,S.SIZE); this.singles(b,320,240); } this.word(b,S.ACCEL); this.singles(b,1.5,-2,0.1); this.word(b,S.COMPASS); this.singles(b,3,4,5.25); this.word(b,S.GYRO); this.singles(b,7,8,9);
        this.word(b,S.TOUCH_DOWN,10,21,0,S.TOUCH_DRAGGED,33,50,0,S.TOUCH_DOWN,0,5,3,S.KEY_DOWN,29,S.KEY_DOWN,29,S.KEY_DOWN,30,S.KEY_TYPED); b.push(0x20); b.push(0xac);
        this.word(b,S.TOUCH_UP,3,4,3,S.KEY_UP,30,S.KEY_UP,31); if(way===3) this.word(b,42); if(way%2===0) this.word(b,S.KEY_DOWN,200); else this.word(b,S.TOUCH_DRAGGED,5,6,19,S.TOUCH_DOWN,7,8,19);
        this.near.getOutputStream().write(b);
    }
    arrived():boolean {
        if(this.stage===0 && (this.far.isKeyPressed(200) || this.far.isTouched(19))) { this.state(this.far); this.near.dispose(); this.stage=1; }
        if(this.stage!==1 || this.far.isConnected() || this.which<2 && this.left<2) return false;
        if(this.which<2) this.log+=this.joined+"/"+this.left; (Gdx as any).graphics=this.screen; return true;
    }
    state(r:any):void {
        this.log+=r.isConnected()+""+(r.ips.length>0)+(r.getIPs()===r.ips)+(RemoteInput.DEFAULT_PORT===this.REMOTES[this.which])+r.getMaxPointers()+";"; const m=[5,6]; r.getRotationMatrix(m);
        r.setOnscreenKeyboardVisible(true); r.setOnscreenKeyboardVisible(true,OnscreenKeyboardType.Email); r.openTextInputField(null); r.closeTextInputField(true); r.closeTextInputField(true,null); r.setKeyboardHeightObserver(null);
        r.vibrate(1); r.vibrate(1,true); r.vibrate(1,2,true); r.vibrate(VibrationType.LIGHT); r.setCatchKey(4,true); r.setCursorCatched(true); r.setCursorPosition(3,4);
        const n=(v:number)=>this.n(v);
        this.log+=n(r.getAccelerometerX())+n(r.getAccelerometerY())+n(r.getAccelerometerZ())+","+n(r.getGyroscopeX())+n(r.getGyroscopeY())+n(r.getGyroscopeZ())+","+n(r.getAzimuth())+n(r.getPitch())+n(r.getRoll())+";";
        this.log+=r.getX()+","+r.getY()+","+r.getDeltaX()+","+r.getDeltaY()+r.isTouched()+r.justTouched()+n(r.getPressure())+r.getRotation()+r.getNativeOrientation().toString()+r.isCursorCatched()+r.isCatchKey(4)+r.getCurrentEventTime()+r.isTextInputFieldOpened()+n(m[0])+";";
        for(const p of [0,3,19]) this.log+=r.getX(p)+","+r.getY(p)+","+r.getDeltaX(p)+","+r.getDeltaY(p)+r.isTouched(p)+n(r.getPressure(p))+";"; for(let b=0;b<2;b++) this.log+=r.isButtonPressed(b)+""+r.isButtonJustPressed(b);
        for(const k of [-1,29,30,200,256,-2]) this.log+=r.isKeyPressed(k)+""+r.isKeyJustPressed(k)+";"; for(const p of Peripheral.values()) this.log+=r.isPeripheralAvailable(p) ? 1 : 0;
        for(const p of [20,-1]) { try { r.getX(p); } catch(e:any) { this.log+="out"; } try { r.isTouched(p); } catch(e:any) { this.log+="out"; } } this.log+=";";
    }
    question(way:number):void {
        const G:any=Gdx, app=G.app, g:any=this, ears:any={input(text:string) { g.log+="input "+text; },canceled() { g.log+="canceled"; }};
        const asked={getTextInput(...args:any[]) { while(args[args.length-1]===undefined) args.pop(); g.log+="getTextInput"+args.length+args[1]+args[2]+args[3]+(way===1 ? args[4].toString() : "")+";"; if(way===1) args[0].input("typed"); else args[0].canceled(); }};
        try { G.app={getInput:()=>asked,postRunnable:()=>{}}; const r:any=new RemoteInput(39000+way); if(way===1) r.getTextInput(ears,"title","text","hint",OnscreenKeyboardType.Email); else r.getTextInput(ears,"title","text","hint"); }
        finally { G.app=app; }
    }
    sender(way:number):void {
        const G:any=Gdx, app=G.app, input=G.input, graphics=G.graphics, g:any=this, s:any=way===2 ? null : new NetJavaServerSocketImpl(Protocol.TCP,this.SEND,null), axes="getAccelerometerX getAccelerometerY getAccelerometerZ getAzimuth getPitch getRoll getGyroscopeX getGyroscopeY getGyroscopeZ".split(" ");
        G.app={log:(tag:string,text:string)=>{ g.log+="log"+tag+text.replace(""+g.CLOSED,"PORT")+";"; }}; G.graphics=this.display(); let set:any=null; const fake:any={setInputProcessor:(p:any)=>{ set=p; },isPeripheralAvailable:()=>way===0};
        for(let i=0;i<axes.length;i++) fake[axes[i]]=()=>i*1.25-2; G.input=fake;
        try {
            const r:any=new RemoteSender("127.0.0.1",way===2 ? this.CLOSED : this.SEND); this.log+=r.isConnected()+""+(set===r)+";"; const d:any=way===2 ? null : s.accept(null); r.sendUpdate();
            this.log+=r.keyDown(29)+""+r.keyUp(30)+r.keyTyped("\u20ac")+r.touchDown(1,-2,3,4)+r.touchUp(5,6,7,8)+r.touchCancelled(9,10,11,12)+r.touchDragged(13,14,15)+r.mouseMoved(1,2)+r.scrolled(1,2)+";";
            if(way!==2) { this.gather(d.getInputStream(),1+60+22+64); d.dispose(); for(let i=0;i<400 && r.isConnected();i++) r.sendUpdate(); this.log+=r.isConnected()+""+r.keyDown(1); s.dispose(); }
        } finally { G.app=app; G.input=input; G.graphics=graphics; }
    }
    family(i:number):string { return ClassReflection.getSimpleName(([%CLASSES%] as any[])[i]); }
}
'''

NAMES = {
    'network': 'Net HttpResponse HttpResponseListener Socket ServerSocket NetJavaImpl NetJavaSocketImpl NetJavaServerSocketImpl RemoteInput RemoteInputListener RemoteSender',
    'records': 'HttpRequest SocketHints ServerSocketHints', 'contracts': 'Protocol OnscreenKeyboardType VibrationType Peripheral',
}


def imports(directory):
    directory = Path(directory)
    if not STARTED:
        STARTED.append(True)
        serve()
    short = [n.replace(G, '').split('.')[-1] for n in TYPES]
    def fill(text, classes):
        for name, value in (('WEB', WEB), ('OPEN', OPEN), ('CLOSED', CLOSED), ('SEND', SEND), ('REMOTES', ','.join(map(str, REMOTES))), ('CLASSES', classes)):
            text = text.replace(f'%{name}%', str(value))
        return text
    (directory/'fixture/NetTrace.java').write_text(fill(JAVA, ', '.join(n.replace('$', '.')+'.class' for n in short)))
    trace = directory/'gl-trace.ts'
    text = trace.read_text()
    held = set(re.findall(r'\b\w+\b', ' '.join(n.split(' as ')[-1] for line in re.findall(r'import (?:type )?\{([^}]*)\}', text) for n in line.split(','))))
    head = 'import {tcpConnect} from "ziran/tcpip/tcpip";\n'
    for module, names in NAMES.items():
        wanted = [n for n in names.split() if n not in held]
        if wanted:
            head += f'import {{{", ".join(wanted)}}} from "{ROOT}/modules/gdx/{module}.c";\n'
    trace.write_text(head+text+fill(TS, ','.join(n.split('$')[-1] for n in short)))
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.NetTrace gl-trace.ts\n')
    return 'import probes.NetTrace;\n', f'import {{NetTrace}} from "./gl-trace.ts";\n'
