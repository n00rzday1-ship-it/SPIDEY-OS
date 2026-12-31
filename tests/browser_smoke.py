"""Run with python -m pip install playwright && python -m playwright install chromium.
Set CHROMIUM to a local browser executable if needed."""
import json, os
from pathlib import Path
from playwright.sync_api import sync_playwright
root=Path(__file__).resolve().parents[1]
with sync_playwright() as p:
    browser=p.chromium.launch(executable_path=os.environ.get("CHROMIUM") or None,args=["--no-sandbox"])
    ctx=browser.new_context(viewport={"width":1440,"height":1000},accept_downloads=True)
    page=ctx.new_page()
    errors=[];page.on("pageerror",lambda exc: errors.append(str(exc)))
    page.goto((root/"data/index.html").as_uri())
    page.locator("#skipBoot").click()
    page.wait_for_timeout(650)
    assert page.locator("#view-overview").is_visible()
    assert page.locator("[data-bind=connection]").first.inner_text()=="Demo preview"
    assert page.locator("[data-bind=speed]").first.inner_text()!="—"
    if os.environ.get("SCREENSHOT_DIR"): page.screenshot(path=str(Path(os.environ["SCREENSHOT_DIR"])/"desktop.png"),full_page=True)
    assert page.locator("[data-view=lab]").count()==0
    page.locator("[data-view=sky]").click()
    assert page.locator("#skyState").inner_text()=="DEMO · NO SIGNAL"
    assert page.locator("#skyDots button").count()==0
    assert page.locator("[data-action=sky-export]").is_disabled()
    page.locator("[data-view=timer]").click()
    page.locator("#view-timer [data-action=timer-reset]").click()
    page.locator("#view-timer [data-action=timer-toggle]").click()
    page.wait_for_function("document.querySelector('#view-timer [data-bind=timer]').textContent !== '00:00:00'", timeout=5000)
    page.locator("#lapButton").click()
    assert page.locator("[data-bind=lapCount]").inner_text()=="1 lap"
    page.locator("#view-timer [data-action=timer-toggle]").click()
    page.locator("#countdownMode").click()
    page.locator("#minutes").fill("2")
    page.locator("[data-action=timer-set]").click()
    assert page.locator("#view-timer [data-bind=timer]").inner_text()=="00:02:00"
    page.locator("[data-view=scanner]").click()
    page.locator("[data-action=wifi-scan]").click()
    page.wait_for_function("document.querySelector('#networkCount').textContent === '3'",timeout=5000)
    assert "simulated" in page.locator("#scanMsg").inner_text().lower()
    page.locator("#networks button").first.click()
    assert page.locator("#radioDetail").is_visible()
    assert "WPA2" in page.locator("#radioFields").inner_text()
    page.locator("#radioClose").click()
    page.locator("#radioFilter").fill("WPA3")
    assert page.locator("#networks button").count()==1
    page.locator("#radioFilter").fill("")
    page.locator("[data-action=ble-scan]").click()
    page.wait_for_function("document.querySelector('#networkCount').textContent === '2'",timeout=5000)
    page.locator("[data-action=wifi-view]").click()
    assert "Demo router" in page.locator("#networks").inner_text()
    page.locator("[data-action=ble-view]").click()
    assert "Demo cadence sensor" in page.locator("#networks").inner_text()
    page.locator("[data-view=route]").click()
    with page.expect_download() as download:
        page.locator("[data-action=export]").click()
    assert download.value.suggested_filename.endswith(".gpx")
    page.locator("[data-view=settings]").click()
    page.locator("[data-theme=glacier].theme-option").click()
    assert page.locator("html").get_attribute("data-theme")=="glacier"
    page.locator("#unitSelect").select_option("mi")
    page.locator("[data-view=overview]").click()
    assert page.locator("[data-bind=speedUnit]").first.inner_text()=="MPH"
    page.locator("#view-overview [data-action=reset-trip]").click()
    page.locator("#confirmOK").click()
    assert float(page.locator("[data-bind=distNum]").first.inner_text())<.1
    page.set_viewport_size({"width":390,"height":844})
    page.wait_for_timeout(300)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    if os.environ.get("SCREENSHOT_DIR"): page.screenshot(path=str(Path(os.environ["SCREENSHOT_DIR"])/"mobile.png"),full_page=True)
    assert not errors,errors
    ctx.close()
    # Verify actual device API path uses the server responses, not demo telemetry.
    ctx=browser.new_context(viewport={"width":1200,"height":900},accept_downloads=True)
    page=ctx.new_page();errors=[];page.on("pageerror",lambda exc:errors.append(str(exc)))
    state={"speed_kmh":18.5,"gps":True,"has_fix":True,"lat":12.97,"lon":77.59,"accuracy":4,"trip_km":1.25,"max_kmh":22,"avg_kmh":16,"trip_ms":280000,"sd":True,"ap":True,"ble":True,"timer_ms":0,"timer_running":False,"timer_duration":300000,"countdown":False,"laps":0,"gps_state":"live","phone_connected":True,"phone_online":True,"internet_known":True,"phone_internet":False,"clients":1,"survey_active":False,"survey_count":0,"manual_active":False,"speed_valid":True,"speed_source":"gnss","speed_accuracy":0.5,"gps_age_ms":500}
    state.update(gnss_available=True,satellites=7)
    sky={"source":"phone_gnss","live":True,"age_ms":200,"total":2,"used":1,"rows":[[1,12,90,50,39.5,True,1575.42],[6,4,270,25,23.2,False,0]]}
    commands=[]
    def handler(r):
        url=r.request.url
        if url.endswith("/index.html"):r.fulfill(status=200,content_type="text/html",body=(root/"data/index.html").read_text())
        elif url.endswith("/api/status"):
            if state.get("simulate_disconnect"):r.fulfill(status=503,body="Offline")
            else:r.fulfill(json=state)
        elif url.endswith("/api/gnss"):r.fulfill(json=sky)
        elif url.endswith("/api/route"):r.fulfill(json={"points":[[12.97,77.59],[12.971,77.591]]})
        elif "/api/scan" in url:
            if r.request.method=="POST":commands.append("scan");state.update(manual_active=True)
            r.fulfill(json={"scanning":False,"kind":"wifi","message":"1 access point","manual_active":state["manual_active"],"wifi":[{"name":"Test AP","channel":6,"security":"WPA2","kind":"wifi","rssi":-47}],"ble":[{"name":"Test BLE","kind":"ble","connectable":True,"service_count":2,"rssi":-60}],"channels":[0,0,0,0,0,1,0,0,0,0,0,0,0,0]})
        elif url.endswith("/api/phone"):r.fulfill(json={"ok":True})
        elif url.endswith("/api/survey"):r.fulfill(json={"schema":"spidey.radio-survey.v2","count":1,"active":False,"samples":[{"kind":"wifi","observations":3,"average_dbm":-60}],"observed_devices":[{"name":"Test AP","channel":6,"security":"WPA2","rssi":-47,"sample":0}]})
        elif url.endswith("/api/control"):
            cmd=json.loads(r.request.post_data or "{}")
            commands.append(cmd)
            if cmd["action"]=="survey_start":state.update(survey_active=True,survey_count=1,survey_detail_count=1)
            if cmd["action"]=="survey_stop":state.update(survey_active=False)
            if cmd["action"]=="scan_stop":state.update(manual_active=False,survey_active=False)
            r.fulfill(json={"ok":True})
        else:r.fulfill(status=404,body="")
    page.route("http://spidey.test/**",handler)
    page.goto("http://spidey.test/index.html");page.locator("#skipBoot").click();page.wait_for_timeout(750)
    assert page.locator("[data-bind=connection]").first.inner_text()=="Device online"
    assert page.locator("[data-bind=speed]").first.inner_text()=="18.5"
    assert page.locator("[data-bind=distance]").first.inner_text()=="1.25 km"
    page.locator("[data-view=sky]").click()
    page.wait_for_function("document.querySelector('#skyState').textContent === 'LIVE GNSS'")
    assert page.locator("#satTotal").inner_text()=="2"
    assert page.locator("#skyDots button").count()==2
    page.locator("#skyRows button").first.click()
    assert "GPS" in page.locator("#satTitle").inner_text() and "39.5 dB-Hz" in page.locator("#satFields").inner_text()
    page.locator("#satClose").click()
    with page.expect_download() as saved:page.locator("[data-action=sky-export]").click()
    report=json.loads(Path(saved.value.path()).read_text());assert report["satellites"][0]["svid"]==12
    sky["live"]=False;state["gnss_available"]=False
    page.wait_for_function("document.querySelector('#skyState').textContent === 'NO LIVE GNSS'")
    assert page.locator("#skyDots button").count()==0
    assert page.locator("[data-action=sky-export]").is_disabled()
    page.locator("[data-view=scanner]").click();page.locator("[data-action=wifi-scan]").click();page.wait_for_function("document.querySelector('#networks').textContent.includes('Test AP')")
    assert "Test AP" in page.locator("#networks").inner_text()
    page.locator("#networks button").first.click()
    assert "WPA2" in page.locator("#radioFields").inner_text()
    page.locator("#radioClose").click()
    page.locator("[data-action=scan-stop]").click()
    page.wait_for_function("!document.querySelector('[data-action=wifi-scan]').disabled")
    assert "Test AP" in page.locator("#networks").inner_text()
    page.locator("[data-action=ble-view]").click()
    assert "Test BLE" in page.locator("#networks").inner_text()
    page.locator("[data-action=survey-start]").click()
    page.locator("#confirmOK").click()
    page.wait_for_function("document.querySelector('[data-bind=surveyState]').textContent === 'Recording'")
    page.locator("[data-action=survey-stop]").click()
    page.wait_for_function("document.querySelector('[data-bind=surveyState]').textContent === 'Stopped'")
    with page.expect_download() as saved:page.locator("[data-action=survey-export]").click()
    assert saved.value.suggested_filename=="spidey-survey.json"
    exported=json.loads(Path(saved.value.path()).read_text());assert exported["samples"][0]["observations"]==3
    assert exported["observed_devices"][0]["security"]=="WPA2"
    state.update(gps_age_ms=5900)
    page.wait_for_function("document.querySelector('[data-bind=speed]').textContent === '—'")
    assert page.locator("[data-bind=speedAccuracy]").first.text_content()=="—"
    state.update(gps_age_ms=300)
    page.wait_for_function("document.querySelector('[data-bind=speed]').textContent === '18.5'")
    assert page.locator("[data-bind=satellites]").first.text_content()=="7"
    state["simulate_disconnect"]=True
    page.wait_for_function("document.querySelector('[data-bind=connection]').textContent === 'Device offline'")
    for field in ["speed","speedAccuracy","fixAge","satellites"]:
        assert page.locator(f"[data-bind={field}]").first.text_content()=="—",field
    state.update(simulate_disconnect=False,speed_valid=False)
    page.wait_for_function("document.querySelector('[data-bind=connection]').textContent === 'Device online'")
    page.wait_for_function("document.querySelector('[data-bind=speed]').textContent === '—'")
    state.update(gps=False,gps_state="low_accuracy",accuracy=50)
    page.wait_for_function("document.querySelector('[data-bind=gpsStatus]').textContent === 'Low GPS accuracy'")
    page.locator("[data-view=settings]").click()
    assert page.locator("[data-bind=phoneLink]").first.inner_text()=="Online"
    assert page.locator("[data-bind=phoneInternet]").first.inner_text()=="Offline"
    state.update(gps=True,gps_state="live",accuracy=4,speed_valid=True)

    page.locator("[data-view=timer]").click();page.locator("#view-timer [data-action=timer-toggle]").click();page.wait_for_timeout(500)
    assert {"action":"timer_toggle"} in commands
    assert "scan" in commands
    assert not errors,errors
    ctx.close()
    # A mocked secure browser GPS permission flow — no physical location collected.
    ctx=browser.new_context(geolocation={"latitude":10.592,"longitude":72.636,"accuracy":4},permissions=["geolocation"])
    page=ctx.new_page();errors=[];page.on("pageerror",lambda exc:errors.append(str(exc)))
    page.route("https://spidey.test/**",handler)
    page.goto("https://spidey.test/index.html")
    page.locator("#skipBoot").click()
    page.locator("[data-view=settings]").click()
    page.locator("#sourceSelect").select_option("browser")
    page.locator("[data-view=overview]").click()
    page.locator("#view-overview [data-action=gps]").click()
    page.wait_for_function("document.querySelector('[data-bind=latitude]').textContent === '10.59200'",timeout=8000)
    assert page.locator("[data-bind=connection]").first.inner_text()=="Phone GPS only"
    # Feed deterministic phone-only readings with no reported speed.
    page.evaluate("""() => {
        resetLocalRide()
        const fix = {lat:10,lon:72,accuracy:3,speed:-1,timestamp:Date.now()-2200}
        applyFix(fix)
        render()
    }""")
    assert page.locator("[data-bind=speed]").first.text_content()=="—"
    assert page.evaluate("""() => {
        const t=prev.t
        const duplicate=applyFix({lat:10.0002,lon:72,accuracy:3,speed:5,timestamp:t})
        const accepted=applyFix({lat:10.0001,lon:72,accuracy:3,speed:-1,timestamp:t+2000})
        return !duplicate && accepted && browserSpeedValid && speed>19 && speed<21
    }""")
    page.locator("#view-overview [data-action=gps]").click()
    assert page.locator("#view-overview [data-action=gps]").inner_text().strip()=="Start GPS"
    assert not errors,errors
    ctx.close()
    # Mock the native JavaScript interface to verify the bundled UI's protocol and export.
    ctx=browser.new_context(viewport={"width":390,"height":844})
    page=ctx.new_page();errors=[];page.on("pageerror",lambda exc:errors.append(str(exc)))
    page.add_init_script("""
    window.nativeCalls=[];let enabled=false;
    const status={speed_kmh:0,gps:false,gps_state:'gps_off',has_fix:false,trip_km:0,max_kmh:0,avg_kmh:0,phone_online:true,phone_connected:true,internet_known:true,phone_internet:false,survey_count:1,survey_active:false};
    window.SpideyAndroid={
      request(id,path,method,body){window.nativeCalls.push([path,method,body]);let data=path==='/api/status'?status:path==='/api/route'?{points:[]}:path==='/api/survey'?{count:1,samples:[{kind:'ble',observations:2}]}:{networks:[],scanning:false};setTimeout(()=>window.__nativeReply(id,JSON.stringify({status:200,body:JSON.stringify(data)})),15)},
      gpsEnabled(){return enabled},startGps(){enabled=true;status.gps_state='waiting'},stopGps(){enabled=false},saveFile(name,mime,data){window.savedNative={name,mime,data}},openExternal(){}
    };
    """)
    page.goto((root/"data/index.html").as_uri())
    page.locator("#skipBoot").click()
    page.wait_for_function("document.querySelector('[data-bind=connection]').textContent === 'Device online'")
    page.locator("#view-overview [data-action=gps]").click()
    assert "Stop GPS" in page.locator("#view-overview [data-action=gps]").inner_text()
    page.locator("[data-view=scanner]").click()
    page.locator("[data-action=survey-export]").click()
    page.wait_for_function("window.savedNative?.name === 'spidey-survey.json'")
    assert page.evaluate("JSON.parse(window.savedNative.data).samples[0].observations")==2
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    assert not errors, errors
    print("Browser demo, device API, survey export, phone GPS and mocked Android bridge tests passed.")
    browser.close()
