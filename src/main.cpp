#include <Arduino.h>
#include <LovyanGFX.hpp>

// --- НАСТРОЙКА ЭКРАНА ATS MINI V4 (8-BIT PARALLEL 8080 ST7789 / GC9307) ---
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel_instance;
  lgfx::Bus_Parallel8 _bus_instance;
  lgfx::Light_PWM _light_instance;

public:
  LGFX(void) {
    {
      auto cfg = _bus_instance.config();
      cfg.freq_write = 20000000;
      cfg.pin_wr = 8;
      cfg.pin_rd = 9;
      cfg.pin_rs = 7; // DC
      cfg.pin_d0 = 39;
      cfg.pin_d1 = 40;
      cfg.pin_d2 = 41;
      cfg.pin_d3 = 42;
      cfg.pin_d4 = 45;
      cfg.pin_d5 = 46;
      cfg.pin_d6 = 47;
      cfg.pin_d7 = 48;
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }
    {
      auto cfg = _panel_instance.config();
      cfg.pin_cs = 6;
      cfg.pin_rst = 5;
      cfg.pin_busy = -1;
      cfg.memory_width = 170;
      cfg.memory_height = 320;
      cfg.panel_width = 170;
      cfg.panel_height = 320;
      cfg.offset_x = 35;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits = 1;
      cfg.readable = false;
      cfg.invert = true;
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      _panel_instance.config(cfg);
    }
    {
      auto cfg = _light_instance.config();
      cfg.pin_bl = 38;
      cfg.invert = false;
      cfg.freq = 44100;
      cfg.pwm_channel = 7;
      _light_instance.config(cfg);
      _panel_instance.setLight(&_light_instance);
    }
    setPanel(&_panel_instance);
  }
};

LGFX tft;

// --- ПИНЫ ВОЛКОДЕРА ATS MINI V4 (ПО ОФИЦИАЛЬНОЙ СХЕМЕ) ---
#define ENC_A   2
#define ENC_B   1
#define ENC_BTN 21

// --- ЦВЕТА И ТЕМЫ ---
#define C_BG      0x0841
#define C_PANEL   0x10A2
#define C_BORDER  0x3186
#define C_TEXT    0xEF7D
#define C_DIM     0x8410
#define C_GREEN   0x07E0
#define C_YELLOW  0xFFE0
#define C_RED     0xF800
#define C_PURPLE  0xC81F

struct Theme {
  const char* name;
  uint16_t accent;
  uint16_t secondary;
};

const Theme themes[] = {
  {"Arch Cyan",      0x067F, 0x04BF},
  {"Matrix Green",   0x07E0, 0x04A0},
  {"Dracula Purple", 0xC81F, 0x7817}
};
int themeIdx = 0;

// --- ПРИЛОЖЕНИЯ ---
enum AppMode {
  APP_FASTFETCH = 0,
  APP_DESKTOP   = 1,
  APP_HTOP      = 2,
  APP_CMATRIX   = 3,
  APP_AIRMON    = 4,
  APP_PACMAN    = 5,
  APP_COUNT     = 6
};

const char* appNames[APP_COUNT] = {
  "fastfetch", "hyprland", "htop", "cmatrix", "airmon-ng", "pacman"
};

int currentApp = APP_FASTFETCH;
int workspace = 1;
int htopSelected = 0;
int matrixDelay = 45;
int wifiChannel = 1;
int pacmanStep = 0;

unsigned long lastTick = 0;
unsigned long bootStartMs = 0;

int lastEncState = 0;
unsigned long btnDownMs = 0;
bool btnHandledLong = false;

struct FakeProc {
  const char* pid;
  const char* user;
  const char* cpu;
  const char* mem;
  const char* cmd;
};

const FakeProc procs[] = {
  {"1",    "root",  "0.0", "0.4", "/sbin/init systemd"},
  {"142",  "root",  "1.2", "1.8", "/usr/lib/systemd-journald"},
  {"289",  "artem", "8.4", "6.2", "Hyprland --config ~/.config"},
  {"315",  "artem", "2.1", "3.1", "waybar -c ~/.config/waybar"},
  {"404",  "artem", "4.7", "4.5", "kitty -e fastfetch"},
  {"512",  "root",  "12.3","5.0", "sdr-daemon --chip si4732"},
  {"618",  "artem", "3.0", "2.4", "btop --utf-force"},
  {"777",  "root",  "0.5", "1.1", "wpa_supplicant -i wlan0"}
};
const int PROC_COUNT = 8;

#define MATRIX_COLS 40
int matrixY[MATRIX_COLS];

void runBootSequence() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextFont(1);
  tft.setTextSize(1);

  const char* bootLogs[] = {
    "Starting systemd 256.7-arch1-1...",
    "Mounting /proc, /sys, /dev/pts...",
    "Initializing OPI PSRAM (8192 KiB)...",
    "Loading module xtensa_esp32s3_i80...",
    "Starting udev Kernel Device Manager...",
    "Mounting /boot (16MB QIO Flash)...",
    "Starting NetworkManager.service...",
    "Starting Bluetooth & Wi-Fi 802.11ax...",
    "Initializing Si4732 DSP Radio Bus...",
    "Reached target Graphical Interface."
  };

  Serial.println("\n:: Booting Arch Linux (ttyS0)...");
  int y = 6;
  for (int i = 0; i < 10; i++) {
    tft.setCursor(4, y);
    tft.setTextColor(C_TEXT, TFT_BLACK);
    tft.print("[ ");
    tft.setTextColor(C_GREEN, TFT_BLACK);
    tft.print(" OK ");
    tft.setTextColor(C_TEXT, TFT_BLACK);
    tft.print(" ] ");
    tft.print(bootLogs[i]);

    Serial.print("[  OK  ] ");
    Serial.println(bootLogs[i]);

    y += 16;
    delay(140);
  }
  delay(350);
  bootStartMs = millis();
}

void drawTopBar(const char* extraInfo = "") {
  uint16_t acc = themes[themeIdx].accent;
  tft.fillRect(0, 0, 320, 16, C_PANEL);
  tft.drawFastHLine(0, 16, 320, C_BORDER);

  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setCursor(4, 4);
  tft.setTextColor(acc, C_PANEL);
  tft.printf("[%d/%d] %s", currentApp + 1, APP_COUNT, appNames[currentApp]);

  if (strlen(extraInfo) > 0) {
    tft.setCursor(135, 4);
    tft.setTextColor(C_YELLOW, C_PANEL);
    tft.print(extraInfo);
  }

  unsigned long upSec = (millis() - bootStartMs) / 1000;
  tft.setCursor(252, 4);
  tft.setTextColor(C_DIM, C_PANEL);
  tft.printf("up %02lu:%02lu", upSec / 60, upSec % 60);
}

void drawFastfetch() {
  uint16_t acc = themes[themeIdx].accent;
  uint16_t sec = themes[themeIdx].secondary;
  tft.fillScreen(C_BG);
  drawTopBar(themes[themeIdx].name);

  const char* logo[] = {
    "       /\\       ",
    "      /  \\      ",
    "     /\\   \\     ",
    "    /      \\    ",
    "   /   ,,   \\   ",
    "  /   |  |  -\\  ",
    " /_-''    ''-_\\ "
  };

  tft.setTextFont(1);
  for (int i = 0; i < 7; i++) {
    tft.setCursor(6, 32 + i * 13);
    tft.setTextColor(i < 4 ? acc : sec, C_BG);
    tft.print(logo[i]);
  }

  int x = 114;
  tft.setCursor(x, 24);
  tft.setTextColor(acc, C_BG);
  tft.print("artem");
  tft.setTextColor(C_TEXT, C_BG);
  tft.print("@");
  tft.setTextColor(acc, C_BG);
  tft.print("ats-mini-v4");

  tft.drawFastHLine(x, 35, 195, C_BORDER);

  size_t totalPsram = ESP.getPsramSize() / 1024;
  size_t freePsram  = ESP.getFreePsram() / 1024;
  size_t usedPsram  = (totalPsram > freePsram) ? (totalPsram - freePsram) : 0;

  const char* keys[] = {"OS:", "Host:", "Kernel:", "DE:", "CPU:", "Memory:", "Theme:"};
  char vals[7][32];
  snprintf(vals[0], 32, "Arch Linux xtensa");
  snprintf(vals[1], 32, "ATS-Mini V4 N16R8");
  snprintf(vals[2], 32, "6.12.4-arch1-esp32s3");
  snprintf(vals[3], 32, "Hyprland (Wayland)");
  snprintf(vals[4], 32, "Xtensa LX7 (2) @ 240MHz");
  snprintf(vals[5], 32, "%u / %u KiB (OPI)", (unsigned)usedPsram, (unsigned)totalPsram);
  snprintf(vals[6], 32, "%s (Turn knob)", themes[themeIdx].name);

  for (int i = 0; i < 7; i++) {
    int y = 42 + i * 15;
    tft.setCursor(x, y);
    tft.setTextColor(acc, C_BG);
    tft.print(keys[i]);
    tft.setCursor(x + 48, y);
    tft.setTextColor(C_TEXT, C_BG);
    tft.print(vals[i]);
  }

  for (int c = 0; c < 8; c++) {
    uint16_t pal[] = {TFT_BLACK, C_RED, C_GREEN, C_YELLOW, acc, C_PURPLE, sec, C_TEXT};
    tft.fillRect(x + c * 16, 152, 14, 10, pal[c]);
  }
}

void drawDesktop() {
  uint16_t acc = themes[themeIdx].accent;
  tft.fillScreen(C_BG);

  char wsLabel[16];
  snprintf(wsLabel, 16, "WS [%d/3]", workspace);
  drawTopBar(wsLabel);

  if (workspace == 1) {
    tft.drawRoundRect(6, 22, 182, 142, 4, acc);
    tft.fillRect(7, 23, 180, 13, C_PANEL);
    tft.setCursor(12, 26);
    tft.setTextColor(acc, C_PANEL);
    tft.print("kitty ~ zsh");

    tft.setCursor(12, 42);
    tft.setTextColor(C_GREEN, C_BG);
    tft.print("[artem@ats ~]$ ");
    tft.setTextColor(C_TEXT, C_BG);
    tft.print("uname -rm");
    tft.setCursor(12, 54);
    tft.setTextColor(C_DIM, C_BG);
    tft.print("6.12.4-arch1-1 xtensa");

    tft.setCursor(12, 72);
    tft.setTextColor(C_GREEN, C_BG);
    tft.print("[artem@ats ~]$ ");
    tft.setTextColor(C_TEXT, C_BG);
    tft.print("sdr --status");
    tft.setCursor(12, 84);
    tft.setTextColor(acc, C_BG);
    tft.print("Si4732 DSP: READY (I2C)");
    tft.setCursor(12, 96);
    tft.setTextColor(C_DIM, C_BG);
    tft.print("Freq: 7.074 MHz USB");

    tft.setCursor(12, 116);
    tft.setTextColor(C_GREEN, C_BG);
    tft.print("[artem@ats ~]$ ");
    tft.fillRect(102, 116, 6, 9, acc);

    tft.drawRoundRect(194, 22, 120, 76, 4, C_BORDER);
    tft.setCursor(200, 26);
    tft.setTextColor(C_PURPLE, C_BG);
    tft.print("btop++");
    tft.setCursor(200, 42);
    tft.setTextColor(C_TEXT, C_BG);
    tft.print("CPU0: 14%");
    tft.fillRect(260, 43, 46, 6, C_PANEL);
    tft.fillRect(260, 43, 12, 6, C_GREEN);

    tft.setCursor(200, 56);
    tft.print("CPU1: 08%");
    tft.fillRect(260, 57, 46, 6, C_PANEL);
    tft.fillRect(260, 57, 8, 6, acc);

    tft.setCursor(200, 72);
    tft.setTextColor(C_DIM, C_BG);
    tft.printf("Flash: 16MB QIO");

    tft.drawRoundRect(194, 102, 120, 62, 4, C_BORDER);
    tft.setCursor(200, 107);
    tft.setTextColor(C_YELLOW, C_BG);
    tft.print("cava / dsp");
    for (int b = 0; b < 14; b++) {
      int h = random(4, 34);
      tft.fillRect(200 + b * 8, 158 - h, 5, h, (b % 2 == 0) ? acc : C_PURPLE);
    }
  } else if (workspace == 2) {
    tft.drawRoundRect(6, 22, 308, 142, 4, acc);
    tft.fillRect(7, 23, 306, 13, C_PANEL);
    tft.setCursor(12, 26);
    tft.setTextColor(C_GREEN, C_PANEL);
    tft.print("NVIM v0.10.2 - arch_esp32_drv.c [+]");

    const char* codeLines[] = {
      " 1  #include <linux/module.h>",
      " 2  #include <linux/kernel.h>",
      " 3  static int __init ats_init(void) {",
      " 4      pr_info(\"Arch on ATS-Mini!\\n\");",
      " 5      return 0;",
      " 6  }",
      " 7  module_init(ats_init);"
    };
    for (int i = 0; i < 7; i++) {
      tft.setCursor(12, 42 + i * 14);
      tft.setTextColor(i == 3 ? acc : C_TEXT, C_BG);
      tft.print(codeLines[i]);
    }
    tft.fillRect(7, 150, 306, 13, acc);
    tft.setCursor(12, 153);
    tft.setTextColor(TFT_BLACK, acc);
    tft.print(" NORMAL | arch_esp32_drv.c | utf-8 | 100%");
  } else {
    tft.drawRoundRect(10, 24, 300, 138, 6, acc);
    tft.setTextFont(2);
    tft.setCursor(74, 58);
    tft.setTextColor(acc, C_BG);
    tft.print("I use Arch btw.");
    tft.setTextFont(1);
    tft.setCursor(62, 92);
    tft.setTextColor(C_DIM, C_BG);
    tft.print("ESP32-S3-N16R8 | 240MHz | 8MB PSRAM");
    tft.setCursor(78, 112);
    tft.setTextColor(C_GREEN, C_BG);
    tft.print("Turn encoder to switch WS");
  }
}

void drawHtop() {
  uint16_t acc = themes[themeIdx].accent;
  tft.fillScreen(C_BG);
  drawTopBar("Tasks: 8, 1 thr");

  tft.setCursor(6, 22);
  tft.setTextColor(acc, C_BG);
  tft.print("CPU0[|||||     22.4%]  Mem[||||      1.8M/8.0M]");
  tft.setCursor(6, 33);
  tft.print("CPU1[|||       11.0%]  Swp[          0K/0K   ]");

  tft.fillRect(0, 46, 320, 13, C_GREEN);
  tft.setCursor(4, 49);
  tft.setTextColor(TFT_BLACK, C_GREEN);
  tft.print("  PID USER     CPU% MEM% Command");

  for (int i = 0; i < PROC_COUNT; i++) {
    int y = 61 + i * 13;
    bool sel = (i == htopSelected);
    if (sel) {
      tft.fillRect(0, y - 1, 320, 12, acc);
      tft.setTextColor(TFT_BLACK, acc);
    } else {
      tft.setTextColor(C_TEXT, C_BG);
    }
    tft.setCursor(4, y);
    tft.printf("%5s %-6s %5s %4s %s", procs[i].pid, procs[i].user, procs[i].cpu, procs[i].mem, procs[i].cmd);
  }
}

void initMatrix() {
  tft.fillScreen(TFT_BLACK);
  for (int i = 0; i < MATRIX_COLS; i++) {
    matrixY[i] = random(-20, 20);
  }
}

void stepMatrix() {
  tft.setTextFont(1);
  for (int i = 0; i < MATRIX_COLS; i++) {
    int x = i * 8;
    int y = matrixY[i] * 8;
    if (y >= 0 && y < 170) {
      tft.setCursor(x, y);
      tft.setTextColor(C_GREEN, TFT_BLACK);
      tft.write((char)random(33, 126));
    }
    int prevY = (matrixY[i] - 1) * 8;
    if (prevY >= 0 && prevY < 170) {
      tft.setCursor(x, prevY);
      tft.setTextColor(0x03A0, TFT_BLACK);
      tft.write((char)random(33, 126));
    }
    int tailY = (matrixY[i] - 10) * 8;
    if (tailY >= 0 && tailY < 170) {
      tft.fillRect(x, tailY, 8, 8, TFT_BLACK);
    }
    matrixY[i]++;
    if (matrixY[i] * 8 > 250) {
      matrixY[i] = random(-15, 0);
    }
  }
}

void drawAirmon() {
  uint16_t acc = themes[themeIdx].accent;
  tft.fillScreen(C_BG);
  char chStr[16];
  snprintf(chStr, 16, "CH %02d [MON]", wifiChannel);
  drawTopBar(chStr);

  tft.setCursor(6, 22);
  tft.setTextColor(C_DIM, C_BG);
  tft.print("BSSID              PWR  CH  ENC   ESSID");

  const char* nets[] = {
    "A4:2B:8C:11:90:E1  -42  01  WPA2  Arch_Home_5G",
    "18:D6:C7:44:2A:09  -58  06  WPA3  Flipper_Trap",
    "9C:9D:7E:88:12:FF  -64  11  WPA2  ESP32_Mesh_Node",
    "00:1A:2B:3C:4D:5E  -79  03  OPEN  Free_Airport_WiFi"
  };

  for (int i = 0; i < 4; i++) {
    tft.setCursor(6, 36 + i * 14);
    tft.setTextColor(i == 0 ? C_GREEN : C_TEXT, C_BG);
    tft.print(nets[i]);
  }

  tft.drawRect(6, 98, 308, 66, C_BORDER);
  tft.setCursor(12, 102);
  tft.setTextColor(acc, C_BG);
  tft.print("2.4GHz Spectrum Analyzer:");
  for (int x = 0; x < 36; x++) {
    int barH = random(4, 42);
    if (abs(x - wifiChannel * 2) < 4) barH = random(30, 46);
    tft.fillRect(14 + x * 8, 160 - barH, 5, barH, (barH > 32) ? C_RED : acc);
  }
}

void drawPacman() {
  uint16_t acc = themes[themeIdx].accent;
  tft.fillScreen(C_BG);
  drawTopBar("pacman -Syu");

  tft.setCursor(6, 24);
  tft.setTextColor(acc, C_BG);
  tft.print(":: Synchronizing package databases...");
  tft.setCursor(6, 38);
  tft.setTextColor(C_TEXT, C_BG);
  tft.print(" core is up to date");
  tft.setCursor(6, 50);
  tft.print(" extra is up to date");

  tft.setCursor(6, 66);
  tft.setTextColor(acc, C_BG);
  tft.print(":: Starting full system upgrade...");

  const char* pkgs[] = {
    "linux-esp32s3-6.12.4-1",
    "si4732-dsp-firmware-2.1",
    "hyprland-0.45.2-1",
    "neovim-0.10.2-1"
  };

  for (int i = 0; i < 4; i++) {
    tft.setCursor(10, 82 + i * 13);
    if (i <= pacmanStep / 25) {
      tft.setTextColor(C_GREEN, C_BG);
      tft.printf("[installed] %s", pkgs[i]);
    } else {
      tft.setTextColor(C_DIM, C_BG);
      tft.printf("[waiting]   %s", pkgs[i]);
    }
  }

  int pct = min(100, pacmanStep);
  tft.drawRect(6, 142, 308, 18, C_BORDER);
  tft.fillRect(8, 144, (304 * pct) / 100, 14, acc);
  tft.setCursor(142, 147);
  tft.setTextColor(pct > 50 ? TFT_BLACK : C_TEXT, pct > 50 ? acc : C_BG);
  tft.printf("%d%%", pct);
}

void renderCurrentApp() {
  switch (currentApp) {
    case APP_FASTFETCH: drawFastfetch(); break;
    case APP_DESKTOP:   drawDesktop();   break;
    case APP_HTOP:      drawHtop();      break;
    case APP_CMATRIX:   initMatrix();    break;
    case APP_AIRMON:    drawAirmon();    break;
    case APP_PACMAN:    drawPacman();    break;
  }
}

void handleEncoder() {
  int a = digitalRead(ENC_A);
  int b = digitalRead(ENC_B);
  int state = (a << 1) | b;

  static const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  static int encAccum = 0;
  encAccum += encTable[(lastEncState << 2) | state];
  lastEncState = state;

  if (encAccum >= 2 || encAccum <= -2) {
    int dir = (encAccum > 0) ? 1 : -1;
    encAccum = 0;

    if (currentApp == APP_FASTFETCH) {
      themeIdx = (themeIdx + dir + 3) % 3;
      drawFastfetch();
    } else if (currentApp == APP_DESKTOP) {
      workspace += dir;
      if (workspace > 3) workspace = 1;
      if (workspace < 1) workspace = 3;
      drawDesktop();
    } else if (currentApp == APP_HTOP) {
      htopSelected = (htopSelected + dir + PROC_COUNT) % PROC_COUNT;
      drawHtop();
    } else if (currentApp == APP_CMATRIX) {
      matrixDelay = constrain(matrixDelay - dir * 10, 15, 120);
    } else if (currentApp == APP_AIRMON) {
      wifiChannel += dir;
      if (wifiChannel > 13) wifiChannel = 1;
      if (wifiChannel < 1) wifiChannel = 13;
      drawAirmon();
    } else if (currentApp == APP_PACMAN) {
      pacmanStep = 0;
      drawPacman();
    }
  }

  bool pressed = (digitalRead(ENC_BTN) == LOW);
  if (pressed && btnDownMs == 0) {
    btnDownMs = millis();
    btnHandledLong = false;
  } else if (pressed && !btnHandledLong && (millis() - btnDownMs > 1200)) {
    btnHandledLong = true;
    runBootSequence();
    renderCurrentApp();
  } else if (!pressed && btnDownMs > 0) {
    if (!btnHandledLong && (millis() - btnDownMs > 40)) {
      currentApp = (currentApp + 1) % APP_COUNT;
      if (currentApp == APP_PACMAN) pacmanStep = 0;
      renderCurrentApp();
    }
    btnDownMs = 0;
  }
}

void handleSerialTerminal() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.length() == 0) return;

  Serial.print("[artem@ats-mini ~]$ ");
  Serial.println(cmd);

  if (cmd == "help") {
    Serial.println("Commands: help, fastfetch, uname -a, ls, free -h, pacman -Syu, reboot");
  } else if (cmd == "uname -a") {
    Serial.println("Linux ats-mini-v4 6.12.4-arch1-1 #1 SMP PREEMPT xtensa ESP32-S3 GNU/Linux");
  } else if (cmd == "ls") {
    Serial.println("arch_esp32_drv.c  si4732_dsp.ko  hyprland.conf  notes.txt");
  } else if (cmd == "free -h") {
    Serial.printf("Mem: %uKi total, %uKi free (OPI PSRAM)\n",
                  (unsigned)(ESP.getPsramSize() / 1024),
                  (unsigned)(ESP.getFreePsram() / 1024));
  } else if (cmd == "pacman -Syu") {
    currentApp = APP_PACMAN;
    pacmanStep = 0;
    renderCurrentApp();
    Serial.println(":: Starting upgrade on TFT screen...");
  } else if (cmd == "fastfetch") {
    currentApp = APP_FASTFETCH;
    renderCurrentApp();
  } else if (cmd == "reboot") {
    runBootSequence();
    renderCurrentApp();
  } else {
    Serial.print("zsh: command not found: ");
    Serial.println(cmd);
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  pinMode(ENC_BTN, INPUT_PULLUP);
  lastEncState = (digitalRead(ENC_A) << 1) | digitalRead(ENC_B);

  tft.init();
  tft.setRotation(1);
  tft.setBrightness(255);

  runBootSequence();
  renderCurrentApp();
}

void loop() {
  handleEncoder();
  handleSerialTerminal();

  unsigned long now = millis();
  if (currentApp == APP_CMATRIX && (now - lastTick >= (unsigned long)matrixDelay)) {
    lastTick = now;
    stepMatrix();
  } else if (currentApp == APP_AIRMON && (now - lastTick >= 350)) {
    lastTick = now;
    drawAirmon();
  } else if (currentApp == APP_PACMAN && pacmanStep < 100 && (now - lastTick >= 180)) {
    lastTick = now;
    pacmanStep += 5;
    drawPacman();
  }
}
