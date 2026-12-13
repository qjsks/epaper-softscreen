# ESP32-C3 网页虚拟墨水屏

给没有物理屏幕的 ESP32-C3 板子做一个「浏览器里的屏幕」。

## 什么效果

- 板子开一个 WiFi 热点：`EPAPER-C3`，密码 `12345678`
- 手机/电脑连上后打开 `http://192.168.4.1/`
- 浏览器里实时显示一块 296×152 的 1-bit 画面（正好对应 2.66 寸墨水屏的规格）
- 画面内容是：标题 + 大字计时 + 进度条 + IP

## 烧录

产物在 Actions artifact `softscreen-bin` 里，烧 `out/softscreen.ino.merged.bin` 到 `0x0`：

```
python -m esptool --port COM42 --baud 460800 write-flash 0x0 softscreen.ino.merged.bin
```

原厂固件完整备份在 `D:\deepseek工作区域\corogoo-2.66\backup_4M.bin`，随时可刷回。

## 原理

`SoftEPD` 继承 `Adafruit_GFX`，把每个像素写进 1-bit 帧缓冲，WebServer 用 `/pix` 返回原始位图，前端 canvas 逐位渲染。

以后想换成真的墨水屏驱动，只要把 `drawPixel` 改成往真屏的 SPI 写，上层绘图代码完全不用改。
