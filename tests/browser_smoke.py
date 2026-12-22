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
    page.locator("[data-action=ble-scan]").click()
    page.wait_for_function("document.querySelector('#networkCount').textContent === '2'",timeout=5000)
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
    ctx=browser.new_context(viewport={"width":1200,"height":900})
    page=ctx.new_page();errors=[];page.on("pageerror",lambda exc:errors.append(str(exc)))
    state={"speed_kmh":18.5,"gps":True,"has_fix":True,"lat":12.97,"lon":77.59,"accuracy":4,"trip_km":1.25,"max_kmh":22,"avg_kmh":16,"trip_ms":280000,"sd":True,"ap":True,"ble":True,"timer_ms":0,"timer_running":False,"timer_duration":300000,"countdown":False,"laps":0}
    commands=[]
    def handler(r):
        url=r.request.url
        if url.endswith("/index.html"):r.fulfill(status=200,content_type="text/html",body=(root/"data/index.html").read_text())
        elif url.endswith("/api/status"):r.fulfill(json=state)
        elif url.endswith("/api/route"):r.fulfill(json={"points":[[12.97,77.59],[12.971,77.591]]})
        elif "/api/scan" in url:
            if r.request.method=="POST":commands.append("scan")
            r.fulfill(json={"scanning":False,"kind":"wifi","message":"1 access point","networks":[{"name":"Test AP","address":"00:11:22:33:44:55","rssi":-47}]})
        elif url.endswith("/api/control"):
            commands.append(json.loads(r.request.post_data or "{}"))
            r.fulfill(json={"ok":True})
        else:r.fulfill(status=404,body="")
    page.route("http://spidey.test/**",handler)
    page.goto("http://spidey.test/index.html");page.locator("#skipBoot").click();page.wait_for_timeout(750)
    assert page.locator("[data-bind=connection]").first.inner_text()=="Device online"
    assert page.locator("[data-bind=speed]").first.inner_text()=="18.5"
    assert page.locator("[data-bind=distance]").first.inner_text()=="1.25 km"
    page.locator("[data-view=scanner]").click();page.locator("[data-action=wifi-scan]").click();page.wait_for_timeout(1400)
    assert "Test AP" in page.locator("#networks").inner_text()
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
    page.locator("#view-overview [data-action=gps]").click()
    assert page.locator("#view-overview [data-action=gps]").inner_text().strip()=="Start GPS"
    assert not errors,errors
    print("Browser demo, mocked device API, and mocked phone GPS tests passed.")
    browser.close()
