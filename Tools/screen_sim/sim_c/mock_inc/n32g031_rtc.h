#ifndef __N32G031_RTC_H__
#define __N32G031_RTC_H__

#include <stdint.h>

#define RTC_FORMAT_BIN      0U
#define RTC_24HOUR_FORMAT   0U
#define RTC_AM_H12          0U

typedef struct {
    uint32_t RTC_AsynchPrediv;
    uint32_t RTC_SynchPrediv;
    uint32_t RTC_HourFormat;
} RTC_InitType;

typedef struct {
    uint8_t WeekDay;
    uint8_t Month;
    uint8_t Date;
    uint8_t Year;
} RTC_DateType;

typedef struct {
    uint8_t Hours;
    uint8_t Minutes;
    uint8_t Seconds;
    uint8_t H12;
} RTC_TimeType;

void        RTC_EnableWriteProtection(FunctionalState cmd);
void        RTC_EnableBypassShadow(FunctionalState cmd);
ErrorStatus RTC_ConfigCalendar(uint32_t fmt, RTC_InitType* init, RTC_DateType* date, RTC_TimeType* time, FunctionalState delay_cmd);
void        RTC_GetTime(uint32_t fmt, RTC_TimeType* time);
void        RTC_GetDate(uint32_t fmt, RTC_DateType* date);

#endif
