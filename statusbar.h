#pragma once
#include <Arduino.h>

void    statusBarInit();
void    statusBarUpdate();
void    statusBarSetEpoch(uint32_t epoch);
void    statusBarPushTime(uint8_t h, uint8_t m);   // set + sync to Feather RTC
void    statusBarGetTime(char* buf, uint8_t len);  // "12:00a"
void    statusBarGetHHMM(uint8_t* h, uint8_t* m); // raw 24h values
uint8_t statusBarGetWifi();     // 0=off 1=weak 2=mid 3=strong
uint8_t statusBarGetBattery();  // 0-100, 0xFF=unknown
