// ESP32-C3 网页虚拟墨水屏
// 没有物理屏，也能在电脑/手机浏览器里看到"屏幕"画面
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

// 屏幕内容：一个"时钟"风格的状态页
void render() {
  epd.fillScreen(0);
  epd.setTextColor(1);

  // 顶部标题
  epd.setTextSize(2);
  epd.setCursor(8, 8);
  epd.print("SOFT EPD 296x152");

  // 中间大数字（uptime 秒数，模拟时间）
  unsigned long sec = millis() / 1000;
  char big[16];
  sprintf(big, "%02lu:%02lu", (sec / 60) % 100, sec % 60);
  epd.setTextSize(7);
  epd.setCursor(20, 40);
  epd.print(big);

  // 右侧小信息
  epd.setTextSize(1);
  epd.setCursor(200, 44);
  epd.print("uptime");
  epd.setCursor(200, 60);
  epd.print("sec");

  // 进度条
  epd.drawRect(10, 118, W - 20, 16, 1);
  int pct = (sec * 3) % 100;
  epd.fillRect(12, 120, (W - 24) * pct / 100, 12, 1);

  // 底部信息
  epd.setCursor(12, 138);
  epd.print("IP: ");
  epd.print(WiFi.softAPIP());
}

void handleRoot() {
  String html = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1">
<title>虚拟墨水屏</title>
<style>
body{background:#111;color:#ddd;font-family:system-ui;margin:0;padding:16px;display:flex;flex-direction:column;align-items:center;gap:12px}
#wrap{border:6px solid #333;border-radius:6px;box-shadow:0 0 24px #000;background:#fff}
canvas{display:block;image-rendering:pixelated;width:min(92vw,592px);height:auto}
button{background:#1f6feb;border:0;color:#fff;padding:8px 16px;border-radius:6px;font-size:14px}
small{color:#888}
</style></head><body>
<div id=wrap><canvas id=c width="296" height="152"></canvas></div>
<button onclick="location.reload()">刷新</button>
<small id=st>连接中...</small>
<script>
const W=296,H=152;
const cv=document.getElementById('c'),ctx=cv.getContext('2d');
const img=ctx.createImageData(W,H);
const st=document.getElementById('st');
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
  server.send(200, "text/html; charset=utf-8", html);
}

void handlePix() {
  server.send_P(200, "application/octet-stream", (const char *)fb, sizeof(fb));
}

void setup() {
  Serial.begin(115200);
  delay(200);
  WiFi.mode(WIFI_AP);
  bool ok = WiFi.softAP("EPAPER-C3", "12345678");
  Serial.print("AP: ");
  Serial.println(ok ? "EPAPER-C3 / 12345678" : "failed");
  Serial.print("IP: ");
  Serial.println(WiFi.softAPIP());

  memset(fb, 0, sizeof(fb));
  render();

  server.on("/", handleRoot);
  server.on("/pix", handlePix);
  server.begin();
  Serial.println("HTTP: http://192.168.4.1/");
}

void loop() {
  server.handleClient();
  static unsigned long last = 0;
  if (millis() - last > 1000) {
    last = millis();
    render();
  }
}
