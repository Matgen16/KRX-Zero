// ============================================================================
// file_browser.cpp — SD card file browser via RP2040 coprocessor
// ============================================================================
// Protocol (8-byte UART packets, same framing as button/tone):
//   CMD_SD_LIST  0x50  BW16→RP2040  list current directory
//   CMD_SD_ENTER 0x53  BW16→RP2040  enter subdir at index pkt[2]
//   CMD_SD_UP    0x58  BW16→RP2040  go up one level
//   CMD_SD_READ  0x54  BW16→RP2040  read file at index pkt[2]
//   CMD_SD_ENTRY 0x51  RP2040→BW16  entry: is_dir=pkt[2], name[0..3]=pkt[3..6]
//   CMD_SD_NAME  0x52  RP2040→BW16  more name chars pkt[2..6] (0x00 = end)
//   CMD_SD_DATA  0x55  RP2040→BW16  5 bytes of file text pkt[2..6]
//   CMD_SD_END   0x5F  RP2040→BW16  end of listing or file
// ============================================================================
#include "app.h"
#include "file_browser.h"
#include "display.h"
#include "sound.h"
#include "buttons.h"
#include "ui_design.h"
#include "toast.h"
#ifdef rand
#undef rand
#endif
#include <algorithm>
using std::min;
using std::max;

#define CMD_SD_LIST   0x50
#define CMD_SD_ENTER  0x53
#define CMD_SD_UP     0x58
#define CMD_SD_READ   0x54
#define CMD_SD_ENTRY  0x51
#define CMD_SD_NAME   0x52
#define CMD_SD_DATA   0x55
#define CMD_SD_END    0x5F

#define MAX_ENTRIES   48
#define MAX_NAME_LEN  20
#define PKT_TIMEOUT   300   // ms per packet while receiving


struct SDEntry {
  char name[MAX_NAME_LEN + 1];
  bool isDir;
};

static SDEntry  _entries[MAX_ENTRIES];
static uint8_t  _entryCount = 0;
static uint8_t  _sel        = 0;
static uint8_t  _scrollTop  = 0;
static bool     _inFileView = false;

// Text file view state
#define FILE_BUF_SIZE 1024
static char    _fileBuf[FILE_BUF_SIZE + 1];
static uint16_t _fileBufLen  = 0;
static uint16_t _fileScroll  = 0;   // line offset

// ── UART helpers ──────────────────────────────────────────────────────────────

static bool _recvPkt(uint8_t* out) {
  return coprocRecvPkt(out, PKT_TIMEOUT);
}

// ── Directory listing ─────────────────────────────────────────────────────────

static void _fetchDir(uint8_t cmd, uint8_t arg = 0) {
  _entryCount = 0;
  coprocSendPkt(cmd, arg);

  uint8_t pkt[8];
  while (_recvPkt(pkt)) {
    if (pkt[1] == CMD_SD_END) break;
    if (pkt[1] != CMD_SD_ENTRY) continue;
    if (_entryCount >= MAX_ENTRIES) continue;

    SDEntry& e = _entries[_entryCount];
    e.isDir    = pkt[2];

    // Collect name: first 4 chars from ENTRY packet, then NAME continuation packets
    uint8_t pos = 0;
    for (uint8_t i = 3; i < 7 && pos < MAX_NAME_LEN; i++) {
      if (!pkt[i]) goto name_done;
      e.name[pos++] = (char)pkt[i];
    }
    // Keep reading NAME packets until null byte or end
    while (pos < MAX_NAME_LEN) {
      uint8_t np[8];
      if (!_recvPkt(np)) break;
      if (np[1] == CMD_SD_END)   { _entryCount++; return; }
      if (np[1] == CMD_SD_ENTRY) { /* start of next entry — re-process below */
        e.name[pos] = 0;
        _entryCount++;
        // Process this ENTRY packet as the next entry
        if (_entryCount < MAX_ENTRIES) {
          SDEntry& e2 = _entries[_entryCount];
          e2.isDir    = np[2];
          uint8_t p2  = 0;
          for (uint8_t i = 3; i < 7 && p2 < MAX_NAME_LEN; i++) {
            if (!np[i]) break;
            e2.name[p2++] = (char)np[i];
          }
          e2.name[p2] = 0;
          // Continue outer loop to read NAME for e2
          _entryCount--; // will be incremented at bottom
          pos = p2;
          // Swap active entry
          SDEntry tmp = e; _entries[_entryCount] = e2; e2 = tmp;
        }
        goto name_done;
      }
      if (np[1] != CMD_SD_NAME) continue;
      for (uint8_t i = 2; i < 7 && pos < MAX_NAME_LEN; i++) {
        if (!np[i]) goto name_done;
        e.name[pos++] = (char)np[i];
      }
    }
    name_done:
    e.name[pos] = 0;
    _entryCount++;
  }
}

// ── Text file reader ──────────────────────────────────────────────────────────

static void _fetchFile(uint8_t idx) {
  _fileBufLen = 0;
  coprocSendPkt(CMD_SD_READ, idx);
  uint8_t pkt[8];
  while (_recvPkt(pkt)) {
    if (pkt[1] == CMD_SD_END) break;
    if (pkt[1] != CMD_SD_DATA) continue;
    for (uint8_t i = 2; i < 7 && _fileBufLen < FILE_BUF_SIZE; i++) {
      if (!pkt[i]) goto file_done;
      _fileBuf[_fileBufLen++] = (char)pkt[i];
    }
  }
  file_done:
  _fileBuf[_fileBufLen] = 0;
}

// ── Screen drawing ────────────────────────────────────────────────────────────

#define ROWS_VISIBLE 6

static void _drawRow(uint8_t idx, bool sel) {
  uint8_t  vis = idx - _scrollTop;
  if (vis >= ROWS_VISIBLE) return;
  uint16_t y  = CONTENT_Y + vis * ROW_H;
  uint16_t iy = y + (ROW_H - ICON_SIZE) / 2;

  drawRowBg(y, sel);

  // Icon: folder vs file
  uint16_t iconBg = _entries[idx].isDir ? RGB565(10,30,10) : RGB565(10,10,30);
  uint16_t iconFg = _entries[idx].isDir ? RGB565(100,200,100) : RGB565(100,150,255);
  display.fillRoundRect(ICON_PAD, iy, ICON_SIZE, ICON_SIZE, 5, iconBg);
  if (_entries[idx].isDir) {
    // Folder shape
    tftFillRect(ICON_PAD+3, iy+8,  18, 11, iconFg);
    tftFillRect(ICON_PAD+3, iy+6,  8,  4,  iconFg);
  } else {
    // File/page shape
    tftFillRect(ICON_PAD+5, iy+4,  12, 16, iconFg);
    tftFillRect(ICON_PAD+11, iy+4, 6,  6,  iconBg); // Corner fold bg
    display.drawLine(ICON_PAD+11, iy+4, ICON_PAD+17, iy+10, iconFg);
    // Text lines on file
    tftFillRect(ICON_PAD+7,  iy+11, 8, 1, iconBg);
    tftFillRect(ICON_PAD+7,  iy+14, 8, 1, iconBg);
    tftFillRect(ICON_PAD+7,  iy+17, 6, 1, iconBg);
  }

  // Name
  display.setTextSize(1);
  display.setTextColor(sel ? gAccentColor : TEXT_PRIMARY);
  display.setCursor(LABEL_X, y + 11);
  // Truncate to fit
  char buf[22]; strncpy(buf, _entries[idx].name, 21); buf[21] = 0;
  display.print(buf);

  // Type tag on right
  display.setTextColor(TEXT_SECONDARY);
  display.setCursor(VALUE_X + 30, y + 11);
  display.print(_entries[idx].isDir ? "DIR" : "   ");
  drawChevron(CHEVRON_X, y + (ROW_H-8)/2);
}

static void _drawDir() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
  drawAppHeader("SD BROWSER");

  if (_entryCount == 0) {
    display.setTextColor(TEXT_SECONDARY); display.setTextSize(1);
    display.setCursor(20, CONTENT_Y + 20);
    display.print(_entryCount == 0 ? "Empty or no SD card" : "");
    if (_entryCount == 0) toastShow("No SD card found", TOAST_ERROR);
  } else {
    for (uint8_t i = _scrollTop; i < _entryCount && (i - _scrollTop) < ROWS_VISIBLE; i++)
      _drawRow(i, i == _sel);
  }

  // Scrollbar
  if (_entryCount > ROWS_VISIBLE) {
    uint16_t trackH = ROWS_VISIBLE * ROW_H;
    uint16_t thumbH = max((uint16_t)8, (uint16_t)(trackH * ROWS_VISIBLE / _entryCount));  // FIXED: Type matching
    uint16_t thumbY = CONTENT_Y + trackH * _scrollTop / _entryCount;
    tftFillRect(SCREEN_WIDTH - 3, CONTENT_Y, 3, trackH, BG_SEPARATOR);
    tftFillRect(SCREEN_WIDTH - 3, thumbY, 3, thumbH, gAccentColor);
  }

  // Hint
  uint16_t hy = CONTENT_Y + ROWS_VISIBLE * ROW_H + 4;
  if (hy + 8 < SCREEN_HEIGHT) {
    display.setTextSize(1); display.setTextColor(TEXT_MUTED);
    display.setCursor(4, hy);
    display.print("MID=open  DN=back  ROT=scroll");
  }
  drawStatusBar();
}

// ── Text file viewer ──────────────────────────────────────────────────────────

#define FILE_LINE_W  36    // chars per line at textSize=1 (6px * 36 = 216px)
#define FILE_LINES_V 18    // visible lines in content area

static void _drawFileView(const char* fname) {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
  // Shortened filename in header
  char hdr[22]; snprintf(hdr, sizeof(hdr), "%.20s", fname);
  drawAppHeader(hdr);

  display.setTextSize(1);
  display.setTextColor(TEXT_PRIMARY);

  // Word-wrap render from _fileScroll lines offset
  uint16_t lineNum  = 0;
  uint16_t visLine  = 0;
  const char* p     = _fileBuf;
  char lineBuf[FILE_LINE_W + 1];
  uint8_t linePos   = 0;

  while (*p && visLine < FILE_LINES_V) {
    if (*p == '\n' || linePos == FILE_LINE_W) {
      if (lineNum >= _fileScroll) {
        lineBuf[linePos] = 0;
        display.setCursor(2, CONTENT_Y + visLine * 9);
        display.print(lineBuf);
        visLine++;
      }
      lineNum++;
      linePos = 0;
      if (*p == '\n') p++;
    } else {
      lineBuf[linePos++] = *p++;
    }
  }
  // Flush last line
  if (linePos && lineNum >= _fileScroll && visLine < FILE_LINES_V) {
    lineBuf[linePos] = 0;
    display.setCursor(2, CONTENT_Y + visLine * 9);
    display.print(lineBuf);
  }

  // Scroll hint
  display.setTextColor(TEXT_MUTED); display.setCursor(4, SCREEN_HEIGHT - 10);
  display.print("ROT=scroll  DN=back  MID=top");

  drawStatusBar();
}

// ── App lifecycle ─────────────────────────────────────────────────────────────

static void _loadAndShowDir(uint8_t cmd, uint8_t arg = 0) {
  // Loading indicator
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
  drawAppHeader("SD BROWSER");
  display.setTextColor(TEXT_SECONDARY); display.setTextSize(1);
  display.setCursor(20, CONTENT_Y + 20); display.print("Reading SD card...");
  drawStatusBar();

  _sel = 0; _scrollTop = 0;
  _fetchDir(cmd, arg);
  _drawDir();
}

static void fbEnter() {
  _inFileView = false;
  _loadAndShowDir(CMD_SD_LIST);
}

static void fbUpdate(BtnEvent e) {
  if (e == BTN_NONE) return;

  // ── File text viewer ───────────────────────────────────────────────────
  if (_inFileView) {
    if (e == BTN_ENC_CW) {
      _fileScroll++;
      _drawFileView(_entries[_sel].name);
    } else if (e == BTN_ENC_CCW) {
      if (_fileScroll > 0) _fileScroll--;
      _drawFileView(_entries[_sel].name);
    } else if (e == BTN_MID_TAP) {
      _fileScroll = 0;
      _drawFileView(_entries[_sel].name);
    } else if (e == BTN_DN_TAP) {
      _inFileView = false;
      _drawDir();
      soundBack();
    }
    return;
  }

  // ── Directory browser ──────────────────────────────────────────────────
  if (e == BTN_ENC_CW) {
    if (_sel + 1 < _entryCount) {
      uint8_t old = _sel++;
      if (_sel >= _scrollTop + ROWS_VISIBLE) _scrollTop++;
      _drawRow(old, false); _drawRow(_sel, true);
      // Redraw scrollbar
      if (_entryCount > ROWS_VISIBLE) {
        uint16_t trackH = ROWS_VISIBLE * ROW_H;
        uint16_t thumbH = max((uint16_t)8, (uint16_t)(trackH * ROWS_VISIBLE / _entryCount));  // FIXED: Type matching
        uint16_t thumbY = CONTENT_Y + trackH * _scrollTop / _entryCount;
        tftFillRect(SCREEN_WIDTH-3, CONTENT_Y, 3, trackH, BG_SEPARATOR);
        tftFillRect(SCREEN_WIDTH-3, thumbY, 3, thumbH, gAccentColor);
      }
    }
  } else if (e == BTN_ENC_CCW) {
    if (_sel > 0) {
      uint8_t old = _sel--;
      if (_sel < _scrollTop) _scrollTop--;
      _drawRow(old, false); _drawRow(_sel, true);
      if (_entryCount > ROWS_VISIBLE) {
        uint16_t trackH = ROWS_VISIBLE * ROW_H;
        uint16_t thumbH = max((uint16_t)8, (uint16_t)(trackH * ROWS_VISIBLE / _entryCount));  // FIXED: Type matching
        uint16_t thumbY = CONTENT_Y + trackH * _scrollTop / _entryCount;
        tftFillRect(SCREEN_WIDTH-3, CONTENT_Y, 3, trackH, BG_SEPARATOR);
        tftFillRect(SCREEN_WIDTH-3, thumbY, 3, thumbH, gAccentColor);
      }
    }
  } else if (e == BTN_MID_TAP) {
    if (_entryCount == 0) return;
    soundClick();
    if (_entries[_sel].isDir) {
      _loadAndShowDir(CMD_SD_ENTER, _sel);
    } else {
      // Open file
      tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT-STATUS_BAR_H, COLOR_BLACK);
      drawAppHeader(_entries[_sel].name);
      display.setTextColor(TEXT_SECONDARY); display.setTextSize(1);
      display.setCursor(20, CONTENT_Y + 20); display.print("Loading file...");
      drawStatusBar();
      _fetchFile(_sel);
      _fileScroll = 0;
      _inFileView = true;
      _drawFileView(_entries[_sel].name);
    }
  } else if (e == BTN_DN_TAP) {
    soundBack();
    _loadAndShowDir(CMD_SD_UP);
    // If we got back to root and it's empty, exit app
    if (_entryCount == 0) { appExit(); return; }
  }
}

static void fbExit() {}

const App appFileBrowser = { "SD Browser", fbEnter, fbUpdate, fbExit };
