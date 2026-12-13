// ESP32-C3 网页虚拟墨水屏（STA + AP 双模）
// - 板子连一个 WiFi 上网（校时），同时开自己的热点给手机看屏幕
// - 没网也能用：降级为纯 AP + 内部计时
#include <WiFi.h>
#include <WebServer.h>
#include <Adafruit_GFX.h>
#include <Preferences.h>
#include <time.h>

static const int W = 296;
static const int H = 152;
static const int STRIDE = W / 8;

uint8_t fb[STRIDE * H];

class SoftEPD : public Adafruit_GFX {
public:
  SoftEPD() : Adafruit_GFX(W, H) {}
  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    int idx = y * STRIDE + (x >> 3);
    uint8_t mask = 0x80 >> (x & 7);
    if (color) fb[idx] |= mask;
    else       fb[idx] &= ~mask;
  }
};

SoftEPD epd;
WebServer server(80);
Preferences prefs;
String staSsid, staPass;
bool staOk = false;

// 把没用到的 GPIO 全部下拉：防止浮空引脚拾取 WiFi 噪声，让三极管驱动的蜂鸣器一直微响
static void quiescePins() {
  const uint8_t pins[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  for (uint8_t p : pins) pinMode(p, INPUT_PULLDOWN);
  // 18/19 是 USB，20/21 是 UART，保持不动
}

void render() {
  epd.fillScreen(0);
  epd.setTextColor(1);

  epd.setTextSize(2);
  epd.setCursor(8, 8);
  epd.print("SOFT EPD 296x152");

  struct tm ti;
  bool hasTime = getLocalTime(&ti, 10);

  char big[16];
  if (hasTime) {
    sprintf(big, "%02d:%02d", ti.tm_hour, ti.tm_min);
  } else {
    unsigned long sec = millis() / 1000;
    sprintf(big, "%02lu:%02lu", (sec / 60) % 100, sec % 60);
  }
  epd.setTextSize(7);
  epd.setCursor(18, 38);
  epd.print(big);

  epd.setTextSize(1);
  epd.setCursor(210, 44);
  epd.print(hasTime ? "NTP" : "uptime");
  epd.setCursor(210, 58);
  epd.print(hasTime ? "synced" : "no net");

  // 进度条用秒
  int sec = hasTime ? ti.tm_sec : (millis() / 1000) % 60;
  epd.drawRect(10, 116, W - 20, 14, 1);
  epd.fillRect(12, 118, (W - 24) * sec / 60, 10, 1);

  epd.setCursor(12, 136);
  if (staOk) { epd.print("STA "); epd.print(WiFi.localIP()); }
  else       { epd.print("AP  "); epd.print(WiFi.softAPIP()); epd.print("  (无外网)"); }
}

void handleRoot() {
  String html = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1">
<title>虚拟墨水屏</title>
<style>
body{background:#111;color:#ddd;font-family:system-ui;margin:0;padding:16px;display:flex;flex-direction:column;align-items:center;gap:14px}
canvas{display:block;image-rendering:pixelated;width:min(92vw,592px);height:auto;border:6px solid #333;border-radius:6px;background:#fff}
form{display:flex;gap:6px;flex-wrap:wrap;justify-content:center}
input{background:#222;border:1px solid #444;color:#eee;padding:8px;border-radius:6px;width:130px}
button{background:#1f6feb;border:0;color:#fff;padding:8px 14px;border-radius:6px}
small{color:#888}
</style></head><body>
<canvas id=c width="296" height="152"></canvas>
<form method=POST action=/save>
<input name=s placeholder="WiFi 名称" value="__SSID__">
<input name=p placeholder="WiFi 密码">
<button>保存并重启</button>
</form>
<small id=st>连接中...</small>
<script>
const W=296,H=152;
const cv=document.getElementById('c'),ctx=cv.getContext('2d');
const img=ctx.createImageData(W,H), st=document.getElementById('st');
async function tick(){
  try{
    const r=await fetch('/pix'); const b=new Uint8Array(await r.arrayBuffer());
    for(let y=0;y<H;y++)for(let x=0;x<W;x++){
      const bit=(b[y*(W>>3)+(x>>3)]>>(7-(x&7)))&1;
      const i=(y*W+x)*4, v=bit?0:255;
      img.data[i]=v;img.data[i+1]=v;img.data[i+2]=v;img.data[i+3]=255;
    }
    ctx.putImageData(img,0,0);
    st.textContent='已连接 · '+new Date().toLocaleTimeString();
    setTimeout(tick,500);
  }catch(e){ st.textContent='断线重连中...'; setTimeout(tick,1500); }
}
tick();
</script></body></html>)HTML";
  html.replace("__SSID__", staSsid);
  server.send(200, "text/html; charset=utf-8", html);
}

void handlePix() {
  server.send_P(200, "application/octet-stream", (const char *)fb, sizeof(fb));
}

void handleSave() {
  String s = server.arg("s");
  String p = server.arg("p");
  prefs.putString("ssid", s);
  prefs.putString("pass", p);
  server.send(200, "text/html; charset=utf-8",
    "<meta http-equiv=refresh content='3;URL=/'><body style='background:#111;color:#ddd;font-family:system-ui'><h3>已保存，3 秒后重启…</h3></body>");
  delay(1200);
  ESP.restart();
}

void setup() {
  quiescePins();
  Serial.begin(115200);
  delay(200);
  prefs.begin("wifi", false);
  staSsid = prefs.getString("ssid", "");
  staPass = prefs.getString("pass", "");

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("EPAPER-C3", "12345678");
  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());

  if (staSsid.length()) {
    Serial.printf("连接 STA: %s\n", staSsid.c_str());
    WiFi.begin(staSsid.c_str(), staPass.c_str());
  }

  configTime(8 * 3600, 0, "ntp.aliyun.com", "ntp1.aliyun.com", "pool.ntp.org");

  memset(fb, 0, sizeof(fb));
  render();

  server.on("/", handleRoot);
  server.on("/pix", handlePix);
  server.on("/save", HTTP_POST, handleSave);
  server.begin();
  Serial.println("HTTP: http://192.168.4.1/");
}

void loop() {
  static unsigned long last = 0;
  if (millis() - last > 3000) {
    last = millis();
    bool wasOk = staOk;
    staOk = (WiFi.status() == WL_CONNECTED);
    if (staOk && !wasOk) {
      Serial.print("STA 已连接: ");
      Serial.println(WiFi.localIP());
    }
    render();
  }
  server.handleClient();
}
