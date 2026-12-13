// ESP32-C3 网页虚拟墨水屏 —— 蜂鸣器引脚扫描版
// 轮流把每个 GPIO 拉低/拉高，网页上显示当前正在测哪个，
// 听声音在哪一个编号时变化，就能定位蜂鸣器引脚。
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

const uint8_t scanPins[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 18, 19};
const int SCAN_N = sizeof(scanPins) / sizeof(scanPins[0]);
int scanIdx = 0;
int scanState = 0;          // 0 = 拉低, 1 = 拉高
unsigned long lastScan = 0;

void render() {
  epd.fillScreen(0);
  epd.setTextColor(1);

  epd.setTextSize(2);
  epd.setCursor(8, 6);
  epd.print("BUZZER PIN SCAN");

  epd.setTextSize(6);
  epd.setCursor(30, 34);
  epd.print("GPIO");
  epd.print(scanPins[scanIdx]);

  epd.setTextSize(3);
  epd.setCursor(30, 92);
  epd.print(scanState == 0 ? "LOW " : "HIGH");

  epd.setTextSize(1);
  epd.setCursor(12, 138);
  epd.print("听声音变化 -> 记下 GPIOnum + 电平");

  // 进度条
  epd.drawRect(200, 34, 80, 8, 1);
  epd.fillRect(202, 36, 76 * scanIdx / (SCAN_N - 1), 4, 1);
}

void scanStep() {
  for (int i = 0; i < SCAN_N; i++) pinMode(scanPins[i], INPUT);  // 全部先放高阻
  int p = scanPins[scanIdx];
  pinMode(p, OUTPUT);
  digitalWrite(p, scanState == 0 ? LOW : HIGH);
  lastScan = millis();
  render();
}

void handleRoot() {
  String html = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1">
<title>引脚扫描</title>
<style>
body{background:#111;color:#ddd;font-family:system-ui;margin:0;padding:12px;display:flex;flex-direction:column;align-items:center;gap:8px}
canvas{display:block;image-rendering:pixelated;width:min(94vw,592px);height:auto;border:6px solid #333;border-radius:6px;background:#fff}
small{color:#888}
</style></head><body>
<canvas id=c width="296" height="152"></canvas>
<small id=st>轮询中...</small>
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
    setTimeout(tick,300);
  }catch(e){ st.textContent='断线重连...'; setTimeout(tick,1200); }
}
tick();
</script></body></html>)HTML";
  server.send(200, "text/html; charset=utf-8", html);
}

void handlePix() {
  server.send_P(200, "application/octet-stream", (const char *)fb, sizeof(fb));
}

void setup() {
  Serial.begin(115200);
  delay(200);

  WiFi.mode(WIFI_AP);
  WiFi.softAP("EPAPER-C3", "12345678");
  memset(fb, 0, sizeof(fb));

  server.on("/", handleRoot);
  server.on("/pix", handlePix);
  server.begin();

  scanStep();   // 立即开始扫描
}

void loop() {
  server.handleClient();
  if (millis() - lastScan > 1800) {
    scanState ^= 1;
    if (scanState == 0) scanIdx = (scanIdx + 1) % SCAN_N;
    scanStep();
  }
}
