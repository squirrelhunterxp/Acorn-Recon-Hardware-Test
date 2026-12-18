// ============================================================================
//  NetTest.h  -  Wi-Fi test: scan, set up from a phone, internet time
//  No Wi-Fi name or password is in the code. The phone page saves them on the
//  watch only, and "Forget Wi-Fi" deletes them. Passwords are never printed.
// ============================================================================
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <sys/time.h>
#include "Hw.h"

#define SETUP_AP "AcornRecon-Test"

static String netSsid, netPass;
static int netTzMin = 0;            // minutes from UTC, told to us by the phone
static int netSeen = -1, netBest = 0;
static WebServer web(80);
static DNSServer dns;
static bool portalOn = false;
static volatile bool portalSaved = false;
static String netOptions;

static void netLoad() {
  Preferences p;
  if (!p.begin("acornnet", false)) return;
  netSsid = p.getString("ssid", "");
  netPass = p.getString("pass", "");
  netTzMin = p.getInt("tz", 0);
  p.end();
}
static bool netSave() {
  Preferences p;
  if (!p.begin("acornnet", false)) return false;
  p.putString("ssid", netSsid);
  p.putString("pass", netPass);
  p.putInt("tz", netTzMin);
  bool ok = p.getString("ssid", "") == netSsid;      // read it back
  p.end();
  return ok;
}
static void netForget() {
  Preferences p;
  if (p.begin("acornnet", false)) { p.clear(); p.end(); }
  netSsid = ""; netPass = ""; netTzMin = 0;
}
static void netOff() { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); }

static String htmlSafe(const String &s) {
  String o;
  for (unsigned i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '&') o += "&amp;";
    else if (c == '"') o += "&quot;"; else if (c == '\'') o += "&#39;"; else o += c;
  }
  return o;
}

// Counts the networks in range. keepList = also build the phone page's list.
static int netScan(bool keepList) {
  int n = WiFi.scanNetworks();
  netSeen = n < 0 ? 0 : n;
  netBest = -127;
  if (keepList) netOptions = "";
  for (int i = 0; i < n; i++) {
    if (WiFi.RSSI(i) > netBest) netBest = WiFi.RSSI(i);
    if (keepList && i < 25 && WiFi.SSID(i).length()) {
      String row = "<button type=button class=n>" + htmlSafe(WiFi.SSID(i)) + "</button>";
      if (netOptions.indexOf(row) < 0) netOptions += row;       // each name once
    }
  }
  WiFi.scanDelete();
  return netSeen;
}

static void portalPage() {
  String h = "<!doctype html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>Acorn Recon Test</title><style>body{font:18px sans-serif;background:#1b2114;color:#f0e6c8;margin:24px;max-width:420px}"
    "input,button{font:18px sans-serif;width:100%;box-sizing:border-box;padding:12px;margin:6px 0 18px;border-radius:8px;border:1px solid #777}"
    "button{background:#63992a;color:#fff;border:0}small{color:#bbb}"
    ".n{background:#39452a;text-align:left;margin:0 0 8px;overflow-wrap:anywhere}.n.on{background:#ef9f27;color:#000}</style>"
    "<h2>Acorn Recon Test</h2><form method=post action=/save>"
    "<p>1. Tap your Wi-Fi</p>" + (netOptions.length() ? netOptions : String("<small>None found. Type the name below.</small>")) +
    "<p><label>Not in the list? Type its name<input name=s id=s required maxlength=32 autocapitalize=none autocorrect=off></label></p>"
    "<label>2. Password<input name=p type=password maxlength=63 autocapitalize=none autocorrect=off placeholder='Leave empty if there is none'></label>"
    "<input type=hidden name=z id=z><button>Save and test</button></form>"
    "<small>Saved on the watch only. The watch uses 2.4 GHz Wi-Fi.</small>"
    "<script>document.getElementById('z').value=-new Date().getTimezoneOffset();"
    "var b=document.querySelectorAll('.n'),s=document.getElementById('s');"
    "for(var i=0;i<b.length;i++)b[i].onclick=function(){s.value=this.textContent;for(var k=0;k<b.length;k++)b[k].className='n';this.className='n on'}</script>";
  web.send(200, "text/html", h);
}
static void portalSave() {
  netSsid = web.arg("s");
  netPass = web.arg("p");
  netTzMin = constrain((int)web.arg("z").toInt(), -720, 840);
  if (!netSsid.length()) { portalPage(); return; }
  bool ok = netSave();
  web.send(200, "text/html", ok ? "<meta name=viewport content='width=device-width'><body style='font:20px sans-serif;margin:24px'><h2>Saved</h2>Look at the watch now. You can close this page."
                                : "<h2>The watch could not save it</h2>Go back and try again.");
  if (ok) portalSaved = true;
}
static bool portalStart() {
  WiFi.mode(WIFI_AP_STA);
  netScan(true);
  if (!WiFi.softAP(SETUP_AP)) return false;
  dns.start(53, "*", WiFi.softAPIP());               // every address leads to our page = pops up by itself
  static bool routes = false;
  if (!routes) {
    web.on("/save", HTTP_POST, portalSave);
    web.onNotFound(portalPage);
    routes = true;
  }
  web.begin();
  portalSaved = false;
  portalOn = true;
  return true;
}
static void portalPoll() { if (portalOn) { dns.processNextRequest(); web.handleClient(); } }
static void portalStop() {
  if (!portalOn) return;
  web.stop(); dns.stop();
  WiFi.softAPdisconnect(true);
  netOff();
  portalOn = false;
}

static bool netConnect(uint32_t timeoutMs = 15000) {
  WiFi.mode(WIFI_STA);
  if (netPass.length()) WiFi.begin(netSsid.c_str(), netPass.c_str());
  else WiFi.begin(netSsid.c_str());
  uint32_t t = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t < timeoutMs) delay(200);
  return WiFi.status() == WL_CONNECTED;
}

// Real time from the internet, then into the clock chip as local time
static bool netTime(bool &rtcSet) {
  rtcSet = false;
  struct timeval zero = { 0, 0 };
  settimeofday(&zero, nullptr);                      // so only real internet time counts
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
  uint32_t t = millis();
  while (time(nullptr) < 1700000000 && millis() - t < 12000) delay(200);
  time_t now = time(nullptr);
  if (now < 1700000000) return false;
  now += netTzMin * 60;
  struct tm lt;
  gmtime_r(&now, &lt);
  rtcSet = rtcWrite(lt);
  return true;
}
