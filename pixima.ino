

#include <SD.h>
#include <sd_defines.h>
#include <sd_diskio.h>

#include <ST7567_FB.h>
#include <SPI.h>
#include "FS.h"
#include "tiny3x7_font.h"


// SPI pin declarations
#define SPI_CLK 36
#define SPI_COPI 35
#define SPI_CIPO 37
#define SD_CS 33
#define ST7567_CS 21

// Additional LCD control pins
#define ST7567_DC 10     // Command enable pin
#define ST7567_RESET 11  // Hardware reset pin
#define ST7567_BLK 17    // Backlight anode

// Fixed resolution and frame size
#define ST7567_W 128
#define ST7567_H 64
#define FRAME_SIZE 1024  // Frame size in bytes

// Animation related constants
#define DEFAULT_TTF 33  // Default time to render a frame in ms, achieves 30 fps
#define LOGS false      // Enable overlay with live data about the rendering process

// Volatile definitions
uint16_t frame_number = 0;
byte current_frame[1024];
uint16_t line = 0;  // Control variable for printing text
uint8_t fps = 30;   // target framerate
SPIClass *fspi = NULL;
ST7567_FB *display = NULL;
File root;

// This method prints lines of text, each from a new row
void printOnScreen(const char *s, bool no_delay = false) {
  if (line > 5) {
    if (!no_delay) delay(1000);
    line = 0;
    display->clearDisplay();
  }
  display->printStr(ALIGN_LEFT, line * 10, (const_cast<char *>(s)));
  line++;
  display->display();
}
// Starts the SD card reader
void startSD() {

  if (!SD.begin(SD_CS, *fspi)) {
    printOnScreen("Card Mount Failed");
    return;
  }
  root = SD.open("/");
  if (!root) {
    printOnScreen("Failed to open root directory");
    return;
  }

  // root.close();

  // frame_number = file.size() / FRAME_SIZE;
  // file.close();
  // char buffer[36];
  // sprintf(buffer, "counted %d frames", frame_number);
  // printOnScreen(buffer);
  delay(500);
}
// Starts the LCD
void startScreen() {
  display = new ST7567_FB(ST7567_DC, ST7567_RESET, ST7567_CS, fspi);
  display->init();
  display->clearDisplay();
  display->setFont(Tiny3x7PL);

  analogWrite(ST7567_BLK, 100);
  printOnScreen("screen booted");
}

// Source - https://stackoverflow.com/a/744822
// Posted by plinth, modified by community. See post 'Timeline' for change history
// Retrieved 2026-12-20, License - CC BY-SA 2.5

bool endsWith(const char *str, const char *suffix) {
  if (!str || !suffix)
    return 0;
  size_t lenstr = strlen(str);
  size_t lensuffix = strlen(suffix);
  if (lensuffix > lenstr)
    return 0;
  return strncmp(str + lenstr - lensuffix, suffix, lensuffix) == 0;
}

char *prepend_char(char c, const char *s) {
  size_t len = strlen(s);
  char *out = (char *)malloc(len + 2);  // +1 for c, +1 for '\0'
  if (!out) return NULL;

  out[0] = c;
  memcpy(out + 1, s, len + 1);  // copies the terminator too
  return out;                   // caller must free()
}

uint16_t getAverage(uint16_t *array, uint16_t size) {
  uint16_t sum = 0;
  for (uint8_t i = 0; i < size; i++) {
    sum += array[i];
  }
  return sum / size;
}

// Reads animation file frame by frame and loads each frame to a buffer
void _playAnimation(char *file_name, uint8_t reps, uint8_t target_fps) {
  unsigned long start, finish = 0;
  uint16_t last_ttf, next_ttf = DEFAULT_TTF;
  uint16_t target_ttf = ((1.0 / target_fps) * 1000);
  uint8_t averaging_distance = 16;
  uint16_t moving_average[averaging_distance];
  for (uint8_t i = 0; i < averaging_distance; i++) moving_average[i] = 0;
  uint8_t m_a_pointer = 0;
  uint16_t frames, avg = 0;

  File animation = SD.open(file_name);
  if (!animation) {
    printOnScreen("Failed to open animation file");
    return;
  }
  animation.seek(1024);  //advances the file pointer to skip header

  // Only allows read if there are still bytes to read
  while (animation.available()) {
    start = millis();
    animation.read(current_frame, 1024);  // Loads the entire frame in a single burst and advances the file pointer
    displayFrame(next_ttf);               // Decode and display the frame
    frames++;
    #if LOGS
    if (frames % 2 == 0) {
      char buffer[64];
      uint16_t fps = 1000 / last_ttf;
      sprintf(buffer, "a: %d", avg);
      display->printStr(ALIGN_LEFT, 0, buffer);
      sprintf(buffer, "f: %d", fps);
      display->printStr(ALIGN_LEFT, 10, buffer);
      sprintf(buffer, "r: %d", reps);
      display->printStr(ALIGN_LEFT, 20, buffer);
      display->display();
    }
    #endif

    finish = millis();

    // Check if target fps is being achieved and compensate
    last_ttf = finish - start;
    if (m_a_pointer == 16) m_a_pointer = 0;
    moving_average[m_a_pointer] = last_ttf;
    m_a_pointer++;
    avg = getAverage(moving_average, averaging_distance);
    if (avg == target_ttf) continue;
    if (avg > target_ttf) {
      if (next_ttf != 0) next_ttf--;
      continue;
    }
    if (avg < target_ttf) next_ttf++;
  }
  animation.close();
  if (reps != 0) {
    _playAnimation(file_name, reps - 1, target_fps);
  }
}

void playAnimation(char *file_name) {
  byte file_header[1024];
  File animation = SD.open(file_name);
  if (!animation) {
    printOnScreen("Failed to open animation file");
    return;
  }
  animation.read(file_header, 1024);
  uint8_t target_fps = (uint8_t)file_header[0];
  uint8_t reps = (uint8_t)file_header[1] - 1;

  _playAnimation(file_name, reps, target_fps);
}


void setup() {
  fspi = new SPIClass(FSPI);
  fspi->begin(SPI_CLK, SPI_CIPO, SPI_COPI, -1);

  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);
  pinMode(ST7567_CS, OUTPUT);
  digitalWrite(ST7567_CS, HIGH);

  startScreen();
  startSD();
  delay(1000);
}

void loop() {
  display->clearDisplay();
  // Fetch .pix files
  File entry = root.openNextFile();
  while (entry) {
    if (!entry.isDirectory()) {
      //char * name = strdup(entry.name());
      char *name = prepend_char('/', entry.name());
      if (endsWith(name, ".pix")) {
        delay(500);
        playAnimation(name);
        free(name);
      }
    }
    entry.close();
    entry = root.openNextFile();
  }
  root.rewindDirectory();
}

// Decodes the byte code of a frame and sets appropriate pixels in the LCD buffer
void displayFrame(uint8_t ms) {

  uint8_t x = 0;
  uint8_t y = 0;
  for (uint16_t i = 0; i < 1024; i++) {
    for (uint8_t j = 0; j < 8; j++) {
      display->drawPixel(x, y, (current_frame[i] >> (7 - j)) & 0x1);  // Walks bit by bit
      if (x == ST7567_W) {
        x = 0;
        y++;
      }
      x++;
    }
  }
  display->display();
  delay(ms);
}