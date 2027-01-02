"""Offline owner and browser acceptance tests for the enhanced Panel."""
import argparse
import base64
import copy
import json
from pathlib import Path
import statistics
import time
import uuid
import tracemalloc

from panel import Denied, Panel, open_panel, SIZES, PAGE


def deny(fn, *args, **kwargs):
    try:
        fn(*args, **kwargs)
    except Denied:
        return
    raise AssertionError("Unexpected authorization")


def owner(exe,size,ram,lvgl=False):
    app = Panel(exe,41001,size,ram,True,lvgl)
    local = app.local
    times = []
    def issue(role):
        code = local(role)["code"]
        return app.pair(code)["token"]
    def go(op,**kw):
        return app.dispatch(token,dict(op=op,request=uuid.uuid4().hex,**kw))
    def approve(op,**kw):
        go(op,**kw)
        local(9)
        return go("status")
    try:
        token = issue(3)
        assert go("status")["state"] == 1
        deny(go,"light",value=60,revision=1)
        deny(go,"control")
        deny(go,"backup")
        deny(go,"download",source="Internal/Notes/Welcome.txt",version=1)
        assert approve("view")["state"] == 5
        assert go("frame")["patch"][4]
        local(10)
        deny(go,"status")
        token = issue(5)
        s = go("status")
        assert s["state"]==3
        old = s["revision"]
        go("light",revision=old,value=55)
        deny(go,"light",revision=old,value=10)
        assert go("status")["light"] == 55
        s=go("status")
        backup=go("backup")
        go("layout",revision=s["revision"],layout=[0,2,1,3,3,0],controls=s["controls"][::-1])
        assert go("status")["layout"] == [0,2,1,3,3,0]
        corrupt=copy.deepcopy(backup)
        corrupt["config"]["layout"][1]=2
        deny(go,"restore",backup=corrupt)
        assert approve("restore",backup=backup)["layout"]==s["layout"]
        s=go("status")
        go("policy",revision=s["revision"],value=1)
        assert go("status")["disabled"][0]
        go("policy",revision=go("status")["revision"],value=1)
        assert not go("status")["disabled"][0]
        deny(go,"update",package="tampered")
        assert "pending" in approve("update",package="signed-demo")["trial"]
        local(31)
        assert go("status")["trial"]=="Rolled back"
        approve("update",package="signed-demo")
        local(30)
        assert go("status")["trial"]=="Trial accepted"
        assert any("signature verified" in event[1] for event in approve("addon")["events"])
        assert any("Dry run" in event[1] for event in approve("automation")["events"])
        assert approve("hint",accuracy=30,age=20)["hint"]
        go("clear")
        assert not go("status")["hint"]
        for source in ("../x","SD/../secret","Internal//a","Internal/wallet.egb","Internal/VAULT-out.bin",
                       "SD/.eg-vault-0.part","SD/%2f","Internal/a\\b","Internal/eg-private-0.bin"):
            deny(go,"mkdir",source=source,version=1)
        source="Internal/Tracks/Ridge.gpx"
        job=go("move",source=source,target="SD/tmp",version=1)
        assert go("status")["jobs"][0]["state"]=="Running"
        go("cancel",id=job["job"])
        assert source in app.entries and "SD/tmp" not in app.entries
        go("copy",source=source,target="SD/tmp",version=1)
        local(20,7)
        assert go("status")["jobs"][0]["state"]=="Interrupted"
        local(20,7)
        s=go("status")
        assert s["sd"]
        key={"op":"copy","request":"duplicate","source":source,"target":"SD/sample.gpx","version":s["version"]}
        app.dispatch(token,key)
        deny(app.dispatch,token,key)
        local(25)
        tracemalloc.start()
        baseline=[]
        for _ in range(4):
            t=time.perf_counter()
            off=go("status")
            baseline.append((time.perf_counter()-t)*1000)
        off_peak=tracemalloc.get_traced_memory()[1]
        tracemalloc.reset_peak()
        assert off["samples"]>0,off
        assert approve("view")["state"]==7
        assert approve("control")["state"]==15
        first=go("frame")
        assert first["patch"][4] and go("frame",seq=first["seq"])["patch"][4]==""
        go("gesture",serial=first["serial"],direction="l")
        deny(go,"gesture",serial=first["serial"],direction="l")
        total=0
        gestures=[]
        start=time.perf_counter()
        peak=0
        for i in range(65):
            local(26)
            then=time.perf_counter()
            status=go("status")
            peak=max(peak,sum(j["state"]=="Running" for j in status["jobs"]))
            if not i%5:
                first=go("frame",seq=first["seq"])
                total+=len(first["patch"][4])
                t=time.perf_counter()
                go("gesture",serial=first["serial"],direction="r" if i%10==0 else "l")
                gestures.append((time.perf_counter()-t)*1000)
            times.append((time.perf_counter()-then)*1000)
        peak_memory=tracemalloc.get_traced_memory()[1]
        tracemalloc.stop()
        fps=13/(time.perf_counter()-start)
        assert status["samples"]>off["samples"] and status["gaps"]==status["drops"]==0,status
        assert status["jobs"][0]["state"]=="Verified"
        assert app.entries[source]==app.entries["SD/sample.gpx"]
        assert base64.b64decode(go("download",source="SD/sample.gpx",version=status["version"])["data"])==app.entries[source]
        local(1)
        assert go("status")["state"]==7
        deny(go,"gesture",serial=first["serial"],direction="l")
        assert approve("control")["state"]==15
        local(23,61000)
        assert go("status")["state"]==7
        local(23,60000)
        assert go("status")["state"]==3
        assert approve("view")["state"]==7
        local(20,8)
        deny(go,"mkdir",source="Internal/Test",version=status["version"])
        deny(go,"frame")
        local(20,8)
        local(22)
        private=go("status")
        assert private["private"] and app.previous is None,(size,private.get("route"))
        assert "patch" not in go("frame")
        local(22)
        assert go("status")["state"]==3
        deny(go,"frame")
        go("view")
        local(23,31000)
        local(9)
        assert not go("status")["state"]&4
        go("dismiss")
        local(23,301000)
        assert go("status")["state"]==16
        local(11)
        assert go("status")["state"]==3
        local(23,1801000)
        deny(go,"status")
        token=issue(5)
        for k in range(8):
            go("upload",source="Internal/queued"+str(k),data="YWJj",version=status["version"])
        deny(go,"upload",source="Internal/full",data="YWJj",version=status["version"])
        assert len(app.jobs)==8
        local(20,4)
        deny(go,"status")
        token=issue(3)
        assert not go("status")["wifi"]
        local(20,3)
        deny(go,"status")
        assert not app.jobs and not app.token and not app.previous and not app.pending
        return dict(size=size,ram=ram,lvgl=lvgl,p50_ms=round(statistics.median(times),2),
                    p95_ms=round(sorted(times)[61],2),patch_base64_bytes=total,
                    baseline_ms=round(statistics.median(baseline),3),gesture_median_ms=round(statistics.median(gestures),3),
                    gesture_p95_ms=round(max(gestures),3),patches_per_second=round(fps,1),peak_jobs=peak,
                    broker_peak=peak_memory,broker_off_peak=off_peak,largest_fixture=status["largest"],
                    samples=status["samples"],lost=status["gaps"],drops=status["drops"])
    finally:
        app.close()


def transfers(exe):
    app=Panel(exe,41003,"240x320",8,test=True)
    try:
        token=app.pair(app.local(5)["code"])["token"]
        def go(op,**kwargs):
            return app.dispatch(token,dict(op=op,version=app.version,request=uuid.uuid4().hex,**kwargs))
        def finish():
            for _ in range(200):
                job=go("status")["jobs"][0]
                if job["state"]!="Running":
                    return job["state"]
            raise AssertionError("Transfer timeout")
        go("mkdir",source="Internal/Output")
        deny(go,"mkdir",source="Internal/output")
        src,dest="Internal/Output/test","SD/verified"
        block=base64.b64encode(bytes(range(256))*256).decode()
        go("upload",source=src,data=block)
        assert finish()=="Verified" and go("download",source=src)["data"]==block
        go("move",source=src,target=dest)
        app.jobs[0]["digest"]=bytes(32)
        assert finish()=="Conflict" and src in app.entries and dest not in app.entries
        go("move",source=src,target=dest)
        assert finish()=="Verified" and src not in app.entries
        assert go("download",source=dest)["data"]==block
        go("copy",source=dest,target="Internal/A")
        deny(go,"copy",source=dest,target="Internal/B")
        go("upload",source="Internal/B",data=block)
        deny(go,"upload",source="Internal/C",data=block)
        go("delete",paths=[dest])
        assert dest in app.entries
        app.local(9)
        go("status")
        assert dest not in app.entries
        assert all(j["state"]!="Running" for j in go("status")["jobs"])
        assert finish()=="Interrupted"
        assert not {"Internal/A","Internal/B"}.intersection(app.entries)
        deny(go,"upload",source=src,data=base64.b64encode(bytes(65537)).decode())
    finally:
        app.close()


def device_rpc(app, role, data):
    assert len(data)==64 and role in range(4)
    with app.lock:
        return bytes.fromhex(app.pipe("native",value=data.hex(),epoch=role)["bytes"])


def native_owner(exe):
    import hashlib
    from struct import pack
    app=Panel(exe,41004,"410x502",8,test=True)
    local=app.local
    seq=0
    def call(op,data=b"",role=1):
        nonlocal seq
        seq+=1
        request=bytes([op])+b"n"*16+pack("<I",seq)+data.ljust(43,b"\0")
        return device_rpc(app,role,request)
    def state():
        return call(0,role=0)
    try:
        local(40)
        deny(call,1)
        local(41)
        call(1)
        deny(call,8)
        assert state()[1]==1
        local(41)
        initial=state()
        assert initial[0]==3
        first=initial[8:12]
        tag=call(34,first)
        assert len(tag)==16
        call(8,first+bytes([55]))
        deny(call,8,first+bytes([50]))
        s=state()
        assert s[22]==55
        config=s[8:12]+initial[24:42]+initial[59:63]
        deny(call,30,config+bytes(16))
        call(30,config+tag)
        local(41)
        assert state()[2]==1
        call(3,role=0)
        local(41)
        s=state()
        assert s[0]==7 and call(6,s[12:16]+bytes(1),0)
        call(4)
        local(41)
        s=state()
        assert s[0]==15
        call(7,s[12:16]+bytes(1))
        deny(call,7,s[12:16]+bytes(1))
        local(43)
        assert state()[0]==7
        local(22)
        assert state()[3] and state()[8:]==bytes(56)
        deny(call,6,s[12:16]+bytes(1),0)
        local(22)
        assert state()[0]==3
        call(13,b"47.6,-122.3")
        local(41)
        assert state()[63]
        call(14)
        assert not state()[63]
        call(12)
        local(41)
        assert state()[45]==2
        name=bytes(1)+b"sample.txt".ljust(20,b"\0")
        deny(call,22,bytes(1)+b"../secret",3)
        deny(call,22,name+pack("<I",3),2)
        for digest in (bytes(32),hashlib.sha256(b"abc").digest()):
            call(22,name+pack("<I",3),3)
            call(23,bytes(5)+bytes([3])+b"abc",3)
            assert call(24,bytes(1)+digest,3)==bytes(1)
            if digest==bytes(32):
                deny(call,24,bytes(1)+digest,3)
            else:
                assert call(24,bytes(1)+digest,3)==bytes([1])
        entry=call(20,bytes(2),2)
        assert entry[13:]==b"sample.txt"
        assert call(20,bytes([0,1]),2)==bytes(1)
        key=name+entry[5:13]
        assert call(21,key,2)==b"abc"
        call(26,key,3)
        local(41)
        deny(call,21,key,2)
        local(23,301000)
        assert state()[0]==16
        local(41)
        assert state()[0]==3
        call(2,role=0)
        deny(state)
        local(41)
        call(1,role=0)
        local(41)
        assert state()[0]==1
        deny(call,12)
        local(20,3)
        deny(state)
        local(42)
    finally:
        app.close()


def restricted(exe):
    app=Panel(exe,41002,"128x64",0,test=True,headless=True)
    try:
        code=app.local(5)["code"]
        token=app.pair(code)["token"]
        deny(app.pair,code)
        s=app.dispatch(token,{"op":"status"})
        assert s["headless"] and not s["files"]
        for op in ("view","control","backup","download","gesture","update","layout","hint"):
            deny(app.dispatch,token,dict(op=op,request=uuid.uuid4().hex))
    finally:
        app.close()


def transport(server):
    import http.client
    import socket
    import ssl
    # Only the ephemeral fixture certificate is accepted.
    port=server.server_port
    der=ssl.PEM_cert_to_DER_cert(ssl.get_server_certificate(("127.0.0.1",port),timeout=5))
    import hashlib
    assert hashlib.sha256(der).hexdigest()==server.fingerprint
    context=ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.load_verify_locations(cadata=der)
    with socket.create_connection(("127.0.0.1",port),timeout=5) as stalled:
        def post(origin):
            c=http.client.HTTPSConnection("127.0.0.1",port,context=context,timeout=5)
            try:
                c.request("POST","/studio",b'{"op":"status"}',
                          {"Origin":origin,"Content-Type":"application/json"})
                r=c.getresponse()
                r.read()
                return r.status
            finally:
                c.close()
        assert post("https://outside.invalid")==403
        assert post("https://"+server.host)==401
    app=server.panel
    token=app.pair(app.local(5)["code"])["token"]
    app.dispatch(token,dict(op="upload",request="discard",source="Internal/never",version=1,data="YWJj"))
    app.local(10)
    for _ in range(40):
        if not app.token:
            break
        time.sleep(0.05)
    assert not app.token and not app.jobs and "Internal/never" not in app.entries


def browser_test(exe, browser_path, out):
    from playwright.sync_api import sync_playwright
    server=open_panel(exe,test=True)
    local=server.panel.local
    errors=[]
    try:
        transport(server)
        with sync_playwright() as pw:
            browser=pw.chromium.launch(executable_path=browser_path,headless=True,args=["--disable-background-networking"])
            page=browser.new_page(ignore_https_errors=True,viewport={"width":1440,"height":900})
            page.set_default_timeout(35000)
            page.on("pageerror",lambda error:errors.append(str(error)))
            page.goto("https://"+server.host)
            def shot(name):
                page.wait_for_timeout(300)
                assert page.evaluate("document.body.scrollWidth<=innerWidth"),name
                page.screenshot(path=out/(name+".png"),full_page=page.viewport_size["width"]>850)
            def do(action):
                page.locator('[data-do="'+action+'"]:visible').first.click()
            def connect(role):
                page.fill("#code",local(role)["code"])
                page.locator("#login button").click()
                page.wait_for_selector("#app")
            shot("pairing")
            connect(5)
            for size in ((360,800),(768,1024),(1440,900)):
                page.set_viewport_size(dict(zip(("width","height"),size)))
                for tab in ("Overview","Workspace","Diagnostics","Maintenance","Files","Display"):
                    if size[0]<=850 and tab in ("Maintenance","Diagnostics"):
                        do("go:More")
                    do("go:"+tab)
                    shot(tab+"-"+str(size[0]))
            page.set_viewport_size({"width":1440,"height":900})
            do("view")
            page.wait_for_selector("#banner")
            local(9)
            page.wait_for_selector("#image")
            page.wait_for_selector('#image[width]:not([width="300"])')
            shot("sharing")
            do("control")
            page.wait_for_selector("#banner")
            local(9)
            page.wait_for_selector('[data-do="swipe:l"]')
            do("swipe:l")
            local(1)
            page.wait_for_selector('[data-do="control"]')
            local(22)
            page.get_by_text("Private screen",exact=True).wait_for()
            assert page.locator("canvas").count()==0
            shot("privacy")
            local(22)
            page.wait_for_selector('[data-do="view"]')
            do("go:Workspace")
            do("down:0")
            do("apply")
            page.get_by_text("Layout applied",exact=True).wait_for()
            local(24)
            page.locator("#conflict").filter(has_text="changed").wait_for()
            do("go:Files")
            do("folder:Internal/Tracks")
            page.locator("[data-select]").first.check()
            page.once("dialog",lambda d:d.accept("SD/Copy.gpx"))
            do("copy")
            page.get_by_text("Running",exact=True).wait_for()
            page.get_by_role("button",name="Cancel",exact=True).click()
            page.get_by_text("Canceled",exact=True).wait_for()
            page.click("#leave")
            page.wait_for_selector("#signin")
            connect(3)
            do("go:Files")
            page.get_by_text("A management session",exact=False).wait_for()
            local(10)
            page.wait_for_selector("#signin")
            # Render the exact embedded asset with a synthetic binary API.
            # Reject unsupported scopes and never use a provisioned identity.
            server.html=PAGE.read_bytes().replace(b"\r\n",b"\n")
            seen=[]
            def binary(route):
                req=route.request
                assert req.headers["authorization"]=="Bearer "+"a"*64
                body=req.post_data_buffer
                opcode=body[1]
                if 30<=opcode<=33:
                    assert body[:4]==bytes([1,opcode,0,64])
                    try:
                        data=device_rpc(server.panel,opcode-30,body[4:])
                        code=0
                    except Denied:
                        data=b""
                        code=8
                    route.fulfill(status=200,content_type="application/octet-stream",
                                  body=bytes((1,code,opcode,0,0,0,0,0,len(data)))+data)
                    return
                assert body==bytes((1,opcode,0,0))
                seen.append(opcode)
                data={1:bytes(16),3:bytes(48),4:bytes(30),10:bytes((1,1,0,6)),
                      12:bytes(1),22:bytes((1,1,0,1))+bytes(28)}[opcode]
                route.fulfill(status=200,content_type="application/octet-stream",
                              body=bytes((1,0,opcode,0,0,0,0,0,len(data)))+data)
            page.route("**/api/v1",binary)
            page.reload()
            page.fill("#code","a"*64)
            page.locator("#login button").click()
            page.wait_for_selector("#app")
            assert seen[:6]==[1,3,4,10,12,22]
            assert not page.locator('[data-do="go:Display"]').count()
            do("go:Diagnostics")
            page.get_by_text("Read uptime",exact=True).wait_for()
            do("go:Maintenance")
            page.get_by_text("Valid",exact=True).wait_for()
            do("go:Overview")
            local(40)
            local(41)
            do("join:1")
            page.get_by_text("Confirm on device",exact=True).wait_for()
            local(41)
            page.wait_for_selector('[data-do="go:Display"]')
            do("go:Display")
            do("view")
            page.wait_for_selector("#banner")
            local(41)
            page.wait_for_selector("#image[data-revision]")
            shot("native-display")
            do("go:Workspace")
            do("down:0")
            do("apply")
            page.get_by_text("Layout applied",exact=True).wait_for()
            do("go:Files")
            do("permit")
            page.wait_for_selector("#banner")
            local(41)
            page.wait_for_selector('[data-do="volume:0"]')
            page.set_input_files("#deviceUpload",{"name":"proof.txt","mimeType":"text/plain","buffer":b"offline"})
            page.get_by_text("proof.txt (7 B)",exact=True).wait_for()
            shot("native-files")
            page.click("#leave")
            assert not errors,errors
            browser.close()
    finally:
        server.shutdown()
        server.server_close()
        server.panel.close()


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe")
    parser.add_argument("out",type=Path)
    parser.add_argument("--compare",action="store_true")
    parser.add_argument("--chrome")
    args=parser.parse_args()
    args.out.mkdir(exist_ok=True,parents=True)
    native_owner(args.exe)
    transfers(args.exe)
    restricted(args.exe)
    results=[]
    for i,size in enumerate(SIZES):
        for lvgl in ([False,True] if i and args.compare else [False]):
            results.append(owner(args.exe,size,[0,8,8,16,32][i],lvgl))
            print(results[-1],flush=True)
    (args.out/"panel.json").write_text(json.dumps(results,indent=2))
    if args.chrome:
        browser_test(args.exe,args.chrome,args.out)
        print("Browser workflows passed")
