// ESP32-C3 蜂鸣器引脚扫描 + 日志版
// 扫描 GPIO 0~10, 18~21，网页实时显示当前引脚/电平 + 滚动日志
#include <WiFi.h>
#include <WebServer.h>
#include <Adafruit_GFX.h>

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

const uint8_t scanPins[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 18, 19, 20, 21};
const int SCAN_N = sizeof(scanPins) / sizeof(scanPins[0]);
int scanIdx = 0;
int scanState = 0;
unsigned long lastScan = 0;
String logBuf = "";
int cycle = 0;

void addLog(const String &s) {
  Serial.println(s);
  logBuf += s + "\n";
  if (logBuf.length() > 1500) logBuf = logBuf.substring(logBuf.length() - 1500);
}

void render() {
  epd.fillScreen(0);
  epd.setTextColor(1);
  epd.setTextSize(2);
  epd.setCursor(8, 6);
  epd.print("BUZZER PIN SCAN");

  epd.setTextSize(6);
  epd.setCursor(24, 34);
  epd.print("GPIO");
  epd.print(scanPins[scanIdx]);

  epd.setTextSize(3);
  epd.setCursor(30, 92);
  epd.print(scanState == 0 ? "LOW " : "HIGH");

  epd.setTextSize(1);
  epd.setCursor(12, 138);
  epd.print("第");
  epd.print(cycle);
  epd.print("轮  听声音变化 -> 记 GPIO+电平");

  epd.drawRect(200, 34, 80, 8, 1);
  epd.fillRect(202, 36, 76 * scanIdx / (SCAN_N - 1), 4, 1);
}

void scanStep() {
  for (int i = 0; i < SCAN_N; i++) pinMode(scanPins[i], INPUT);
  int p = scanPins[scanIdx];
  pinMode(p, OUTPUT);
  digitalWrite(p, scanState == 0 ? LOW : HIGH);
  addLog("SCAN GPIO" + String(p) + (scanState == 0 ? " LOW" : " HIGH"));
  lastScan = millis();
  render();
}

void handleRoot() {
  String html = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1">
<title>引脚扫描</title>
<style>
body{background:#111;color:#ddd;font-family:system-ui;margin:0;padding:12px;display:flex;flex-direction:column;align-items:center;gap:10px}
canvas{display:block;image-rendering:pixelated;width:min(94vw,592px);height:auto;border:6px solid #333;border-radius:6px;background:#fff}
#log{width:min(94vw,592px);height:150px;overflow:auto;background:#000;color:#0f0;font:12px/1.4 monospace;padding:8px;border-radius:6px;white-space:pre-wrap}
</style></head><body>
<canvas id=c width="296" height="152"></canvas>
<div id=log>加载中...</div>
<script>
const W=296,H=152;
const cv=document.getElementById('c'),ctx=cv.getContext('2d');
const img=ctx.createImageData(W,H), lg=document.getElementById('log');
async function pix(){
  try{
    const r=await fetch('/pix'); const b=new Uint8Array(await r.arrayBuffer());
    for(let y=0;y<H;y++)for(let x=0;x<W;x++){
      const bit=(b[y*(W>>3)+(x>>3)]>>(7-(x&7)))&1;
      const i=(y*W+x)*4, v=bit?0:255;
      img.data[i]=v;img.data[i+1]=v;img.data[i+2]=v;img.data[i+3]=255;
    }
    ctx.putImageData(img,0,0);
  }catch(e){}
  setTimeout(pix,300);
}
async function tail(){
  try{ const r=await fetch('/log'); lg.textContent=await r.text(); lg.scrollTop=lg.scrollHeight; }catch(e){}
  setTimeout(tail,1000);
}
pix(); tail();
</script></body></html>)HTML";
  server.send(200, "text/html; charset=utf-8", html);
}

void handlePix() { server.send_P(200, "application/octet-stream", (const char *)fb, sizeof(fb)); }
void handleLog() { server.send(200, "text/plain; charset=utf-8", logBuf); }

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n\n=== BUZZER SCAN BOOT ===");

  WiFi.mode(WIFI_AP);
  WiFi.softAP("EPAPER-C3", "12345678");
  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());

  memset(fb, 0, sizeof(fb));
  addLog("AP ready 192.168.4.1");
  addLog("scan pins: 0-10,18-21");

  server.on("/", handleRoot);
  server.on("/pix", handlePix);
  server.on("/log", handleLog);
  server.begin();

  scanStep();
}

void loop() {
  server.handleClient();
  if (millis() - lastScan > 1800) {
    scanState ^= 1;
    if (scanState == 0) {
      scanIdx = (scanIdx + 1) % SCAN_N;
      if (scanIdx == 0) cycle++;
    }
    scanStep();
  }
}
