"""Run from the repo root with Python Playwright and Chromium. No hardware needed."""
import gzip
import os
import re
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

from playwright.sync_api import sync_playwright

html = Path("web/index.html").read_bytes()
payload = Path("ESP32_Meteo_C3_IP_Version9/deskdeck_ui.h").read_text().split("{", 1)[1]
assert gzip.decompress(bytes(map(int, re.findall(r"\d+", payload)))) == html

weather = dict(citta="Roma", temp=24, weathercode=0, windspeed_kmh=12, humidity=48,
               visibility_km=20, time="2026-07-12T18:15", vista_display="METEO")
keys = dict(az0="display_toggle", az1="media_play", az2="media_next", az3="media_prev")
offline = False
errors = []


def mock(route):
    url = urlsplit(route.request.url)
    args = parse_qs(url.query, keep_blank_values=True)
    if url.path in ("/", "/tasti"):
        return route.fulfill(body=html, content_type="text/html")
    if offline:
        return route.abort()
    if url.path == "/api/meteo":
        return route.fulfill(json=weather)
    if url.path == "/api/view":
        return route.fulfill(json={"vista_display": weather["vista_display"]})
    if url.path == "/api/tasti":
        return route.fulfill(json=keys)
    if url.path == "/setbutton":
        idx = args["idx"][0]
        keys["az" + idx] = args["az"][0]
        keys["url" + idx] = args["url"][0]
        return route.fulfill(body="OK")
    if url.path == "/set":
        weather["citta"] = args["city"][0]
        return route.fulfill(body="OK")
    errors.append(route.request.url)
    route.abort()


with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=os.getenv("CHROMIUM"))
    page = browser.new_page(reduced_motion="reduce", timezone_id="UTC")
    page.clock.set_fixed_time("2026-07-12T18:21:30Z")
    page.set_default_timeout(8000)
    page.route("**/*", mock)
    page.on("pageerror", lambda exc: errors.append(str(exc)))
    for width in [1360, 1060, 768, 390, 320]:
        page.set_viewport_size(dict(width=width, height=800))
        for path, name in [("/", "dashboard"), ("/tasti", "tasti")]:
            page.goto("http://esp-deskdeck.local" + path)
            page.wait_for_selector(".key")
            page.wait_for_timeout(120)
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), width
            if os.getenv("SCREENSHOTS") and width in [1360, 390]:
                page.screenshot(path=f"docs/{name}-{width}.png", full_page=True)
    page.click(".key:nth-child(3)")
    page.select_option("#cat", "3")
    page.fill("#url", "invalid")
    page.click("#save")
    assert page.inner_text("#error") and keys["az2"] == "media_next"
    target = "https://example.org/?q=a+b&lang=it"
    page.fill("#url", target)
    offline = True
    page.evaluate("refresh()")
    assert page.is_disabled("#save")
    offline = False
    page.evaluate("refresh()")
    assert page.input_value("#url") == target
    page.click("#save")
    page.wait_for_selector("#save:disabled")
    assert keys["az2"] == "open_site" and keys["url2"] == target
    page.click("nav button:first-child")
    page.click(".city")
    assert "v3" in page.title() and "v3" in page.inner_text("dialog h2")
    page.fill("#city", "La Spezia")
    page.click("#submitCity")
    page.wait_for_selector(".city:has-text('La Spezia')")
    weather["vista_display"] = "ORA"
    page.evaluate("refresh()")
    assert ":" in page.inner_text("#oled b")
    for code, label in [(2, "Nuvoloso"), (61, "Pioggia"), (71, "Neve"),
                        (45, "Nebbia"), (95, "Temporale"), (-1, "Meteo non disponibile")]:
        weather["weathercode"] = code
        page.evaluate("nextWeather=0;refresh()")
        page.wait_for_timeout(100)
        assert label in page.inner_text(".condition")
    weather["weathercode"] = 0
    page.evaluate("lastReadingChange -= 31*60000; nextWeather=0;refresh()")
    assert "Dati non aggiornati" in page.inner_text(".stamp")
    page.click("nav button:last-child")
    actions = page.evaluate("acts.map(([,,category,id])=>[category,id])")
    assert len(actions) == 13
    for i, (category, action) in enumerate(actions):
        page.select_option("#cat", str(category))
        page.select_option("#action", str(i))
        if action == "open_site":
            page.fill("#url", target)
        if page.is_enabled("#save"):
            page.click("#save")
            page.wait_for_selector("#save:disabled")
            page.wait_for_function("!busy")
        assert keys["az2"] == action
    assert not errors, errors
    print("UI checks passed")
