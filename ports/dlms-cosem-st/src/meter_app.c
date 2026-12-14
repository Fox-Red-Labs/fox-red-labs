/* DLMS/COSEM server: object model, ST-HAL port layer and stack callbacks.
 * Stack: Gurux GuruxDLMS.c (GPL-2.0, fetched by fetch.sh, never copied here). */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "meter_port.h"
#include "meter_app.h"
#include "meter_store.h"
#include "gxmem.h"
#include "dlmssettings.h"
#include "variant.h"
#include "cosem.h"
#include "server.h"
#include "date.h"

#define HDLC_BUFFER_SIZE 128
#define HDLC_HEADER_SIZE 17
#define PDU_BUFFER_SIZE  256
#define SERIAL_NUMBER    123456u

#ifndef METER_DEFAULT_CAPTURE_S
#define METER_DEFAULT_CAPTURE_S 900u
#endif

UART_HandleTypeDef *meter_uart;
RTC_HandleTypeDef  *meter_rtc;

/* ---------- time through ST's RTC calls ---------- */
static int64_t days_from_civil(int y, unsigned m, unsigned d) {
  y -= m <= 2; int era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + (int64_t)doe - 719468;
}
static void civil_from_days(int64_t z, int *y, unsigned *m, unsigned *d) {
  z += 719468; int64_t era = (z >= 0 ? z : z - 146096) / 146097; unsigned doe = (unsigned)(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; int64_t yy = (int64_t)yoe + era * 400;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100); unsigned mp = (5 * doy + 2) / 153;
  *d = doy - (153 * mp + 2) / 5 + 1; *m = mp + (mp < 10 ? 3 : -9); *y = (int)(yy + (*m <= 2));
}
uint32_t meter_epoch(void) {
  RTC_TimeTypeDef t; RTC_DateTypeDef d;
  HAL_RTC_GetTime(meter_rtc, &t, RTC_FORMAT_BIN);
  HAL_RTC_GetDate(meter_rtc, &d, RTC_FORMAT_BIN);       /* ST rule: read the date after the time */
  return (uint32_t)(days_from_civil(2000 + d.Year, d.Month, d.Date) * 86400 + t.Hours * 3600 + t.Minutes * 60 + t.Seconds);
}
void meter_set_epoch(uint32_t e) {
  RTC_TimeTypeDef t; RTC_DateTypeDef d; int y; unsigned m, dd;
  civil_from_days(e / 86400, &y, &m, &dd);
  memset(&t, 0, sizeof t); memset(&d, 0, sizeof d);
  t.Hours = (e % 86400) / 3600; t.Minutes = (e % 3600) / 60; t.Seconds = e % 60;
  d.Year = (uint8_t)(y - 2000); d.Month = (uint8_t)m; d.Date = (uint8_t)dd;
  d.WeekDay = (uint8_t)((days_from_civil(y, m, dd) + 3) % 7 + 1);
  HAL_RTC_SetTime(meter_rtc, &t, RTC_FORMAT_BIN);
  HAL_RTC_SetDate(meter_rtc, &d, RTC_FORMAT_BIN);
}
/* the two functions the stack calls for time */
uint32_t time_current(void) { return meter_epoch(); }
uint32_t time_elapsed(void) { return HAL_GetTick(); }

/* ---------- objects ---------- */
static dlmsServerSettings settings;
static unsigned char frameBuff[HDLC_BUFFER_SIZE + HDLC_HEADER_SIZE];
static unsigned char pduBuff[PDU_BUFFER_SIZE];
static unsigned char replyFrame[HDLC_BUFFER_SIZE + HDLC_HEADER_SIZE];
static unsigned char C2S[64], S2C[64];
static unsigned char SERVER_SYSTEM_TITLE[8] = { 'M', 'T', 'R', 0, 0, 0, 0, 0 };
static unsigned char CLIENT_SYSTEM_TITLE[8] = { 0 };
/* Secrets. Normal build: loaded from the provisioned flash record at meter_init; blank record = LOW and HIGH associations off.
 * -DMETER_DEMO_KEYS build: the well-known public DLMS test values (block key 000102..0F, authentication key D0D1..DF, secret "Gurux"),
 * for the host test and demo images only. */
static unsigned char BLOCK_KEY[16];
static unsigned char AUTH_KEY[16];
static unsigned char LLS_SECRET[16]; static unsigned LLS_LEN;
static int keys_ok;                       /* 1 when LOW and HIGH may be used */
static uint16_t crc16k(const uint8_t *p, unsigned n) {
  uint16_t c = 0xFFFFu; while (n--) { c ^= (uint16_t)(*p++) << 8; for (int i = 0; i < 8; i++) c = (c & 0x8000u) ? (uint16_t)((c << 1) ^ 0x1021u) : (uint16_t)(c << 1); }
  return c;
}
static void load_keys(void) {
#ifdef METER_DEMO_KEYS
  for (int i = 0; i < 16; i++) { BLOCK_KEY[i] = (unsigned char)i; AUTH_KEY[i] = (unsigned char)(0xD0 + i); }
  memcpy(LLS_SECRET, "Gurux", 5); LLS_LEN = 5; keys_ok = 1;
#else
  uint8_t rec[64]; for (int i = 0; i < 8; i++) { uint64_t d = METER_FLASH_RD64(METER_KEYS_BASE + 8u * i); memcpy(rec + 8 * i, &d, 8); }
  uint32_t ver, len, crc; memcpy(&ver, rec + 4, 4); memcpy(&len, rec + 40, 4); memcpy(&crc, rec + 60, 4);
  keys_ok = memcmp(rec, "MKEY", 4) == 0 && ver == 1 && len >= 1 && len <= 16 && crc == crc16k(rec, 60);
  if (keys_ok) { memcpy(BLOCK_KEY, rec + 8, 16); memcpy(AUTH_KEY, rec + 24, 16); memcpy(LLS_SECRET, rec + 44, 16); LLS_LEN = len; }
  else { memset(BLOCK_KEY, 0, 16); memset(AUTH_KEY, 0, 16); LLS_LEN = 0; }
  memset(rec, 0, sizeof rec);
#endif
}
int meter_keys_provisioned(void) { return keys_ok; }
static gxByteBuffer reply;
static uint32_t executeTime;

static gxClock clock1;
static gxIecHdlcSetup hdlc;
static gxData ldn;
static gxAssociationLogicalName associationNone, associationLow, associationHighGMac;
static gxSecuritySetup securitySetupHighGMac;
static gxRegister energyReg;
static gxProfileGeneric loadProfile;
static uint32_t energyWh;
static uint64_t energyAcc_mJ;            /* W * ms, folded into Wh */
static uint32_t simPowerW = 1200, capturePeriod = METER_DEFAULT_CAPTURE_S, nextCapture, lastTick;
static meter_stats_t st;
static uint32_t storeBase;

static gxObject *PUBLIC_OBJECTS[] = { BASE(associationNone), BASE(ldn), BASE(clock1) };   /* all the public association shows or allows */
static gxObject *ALL_OBJECTS[] = { BASE(associationNone), BASE(associationLow), BASE(associationHighGMac), BASE(securitySetupHighGMac),
                                   BASE(ldn), BASE(clock1), BASE(energyReg), BASE(loadProfile), BASE(hdlc) };

static int addLdn(void) {
  const unsigned char ln[6] = { 0, 0, 42, 0, 0, 255 }; int ret;
  if ((ret = INIT_OBJECT(ldn, DLMS_OBJECT_TYPE_DATA, ln)) == 0) { char tmp[17]; snprintf(tmp, sizeof tmp, "MTR%.13lu", (unsigned long)SERIAL_NUMBER); var_addBytes(&ldn.value, (unsigned char *)tmp, 16); }
  return ret;
}
static int addClock(void) {
  const unsigned char ln[6] = { 0, 0, 1, 0, 0, 255 }; int ret;
  if ((ret = INIT_OBJECT(clock1, DLMS_OBJECT_TYPE_CLOCK, ln)) == 0) { clock1.timeZone = 0; clock1.deviation = 0; clock1.clockBase = DLMS_CLOCK_BASE_FREQUENCY_50; }
  return ret;
}
static int addEnergy(void) {
  const unsigned char ln[6] = { 1, 0, 1, 8, 0, 255 }; int ret;     /* active energy import, total */
  if ((ret = INIT_OBJECT(energyReg, DLMS_OBJECT_TYPE_REGISTER, ln)) == 0) { GX_UINT32_BYREF(energyReg.value, energyWh); energyReg.scaler = 0; energyReg.unit = 30; /* Wh */ }
  return ret;
}
static int addLoadProfile(void) {
  const unsigned char ln[6] = { 1, 0, 99, 1, 0, 255 }; int ret; gxTarget *c;
  if ((ret = INIT_OBJECT(loadProfile, DLMS_OBJECT_TYPE_PROFILE_GENERIC, ln)) == 0) {
    loadProfile.sortMethod = DLMS_SORT_METHOD_FIFO;
    c = (gxTarget *)gxmalloc(sizeof(gxTarget)); c->attributeIndex = 2; c->dataIndex = 0; arr_push(&loadProfile.captureObjects, key_init(&clock1, c));
    c = (gxTarget *)gxmalloc(sizeof(gxTarget)); c->attributeIndex = 2; c->dataIndex = 0; arr_push(&loadProfile.captureObjects, key_init(&energyReg, c));
    loadProfile.sortObject = BASE(clock1); loadProfile.sortObjectAttributeIndex = 2;
    loadProfile.profileEntries = METER_STORE_PAGES * (FLASH_PAGE_SIZE / 16u) / 2u;   /* a lower bound: state records share the ring */
    loadProfile.capturePeriod = capturePeriod;
  }
  return ret;
}
static int addHdlc(void) {
  unsigned char ln[6] = { 0, 0, 22, 0, 0, 255 }; int ret;
  if ((ret = INIT_OBJECT(hdlc, DLMS_OBJECT_TYPE_IEC_HDLC_SETUP, ln)) == 0) {
    hdlc.communicationSpeed = DLMS_BAUD_RATE_9600; hdlc.windowSizeReceive = hdlc.windowSizeTransmit = 1;
    hdlc.maximumInfoLengthTransmit = hdlc.maximumInfoLengthReceive = HDLC_BUFFER_SIZE; hdlc.inactivityTimeout = 120; hdlc.deviceAddress = 0x10;
  }
  settings.hdlc = &hdlc;
  return ret;
}
#define CONF_RW (DLMS_CONFORMANCE)(DLMS_CONFORMANCE_BLOCK_TRANSFER_WITH_ACTION | DLMS_CONFORMANCE_BLOCK_TRANSFER_WITH_SET_OR_WRITE | \
  DLMS_CONFORMANCE_BLOCK_TRANSFER_WITH_GET_OR_READ | DLMS_CONFORMANCE_SET | DLMS_CONFORMANCE_SELECTIVE_ACCESS | DLMS_CONFORMANCE_ACTION | \
  DLMS_CONFORMANCE_MULTIPLE_REFERENCES | DLMS_CONFORMANCE_GET)
static int addAssociations(void) {
  int ret; const unsigned char l1[6] = { 0, 0, 40, 0, 1, 255 }, l2[6] = { 0, 0, 40, 0, 2, 255 }, l4[6] = { 0, 0, 40, 0, 4, 255 };
  const unsigned char s2[6] = { 0, 0, 43, 0, 2, 255 };
  if ((ret = INIT_OBJECT(associationNone, DLMS_OBJECT_TYPE_ASSOCIATION_LOGICAL_NAME, l1)) != 0) return ret;
  OA_ATTACH(associationNone.objectList, PUBLIC_OBJECTS);
  associationNone.authenticationMechanismName.mechanismId = DLMS_AUTHENTICATION_NONE; associationNone.clientSAP = 0x10;
  associationNone.xDLMSContextInfo.maxSendPduSize = associationNone.xDLMSContextInfo.maxReceivePduSize = PDU_BUFFER_SIZE / 2;
  associationNone.xDLMSContextInfo.conformance = DLMS_CONFORMANCE_GET;
  if ((ret = INIT_OBJECT(associationLow, DLMS_OBJECT_TYPE_ASSOCIATION_LOGICAL_NAME, l2)) != 0) return ret;
  OA_ATTACH(associationLow.objectList, ALL_OBJECTS);
  associationLow.authenticationMechanismName.mechanismId = DLMS_AUTHENTICATION_LOW; associationLow.clientSAP = 0x11;
  associationLow.xDLMSContextInfo.maxSendPduSize = associationLow.xDLMSContextInfo.maxReceivePduSize = PDU_BUFFER_SIZE;
  associationLow.xDLMSContextInfo.conformance = CONF_RW; if (keys_ok) bb_set(&associationLow.secret, LLS_SECRET, LLS_LEN); associationLow.securitySetup = NULL;
  if ((ret = INIT_OBJECT(securitySetupHighGMac, DLMS_OBJECT_TYPE_SECURITY_SETUP, s2)) != 0) return ret;
  BB_ATTACH(securitySetupHighGMac.serverSystemTitle, SERVER_SYSTEM_TITLE, 8);
  BB_ATTACH(securitySetupHighGMac.clientSystemTitle, CLIENT_SYSTEM_TITLE, 8);
  securitySetupHighGMac.securityPolicy = DLMS_SECURITY_POLICY_AUTHENTICATED_ENCRYPTED;   /* only authenticated and encrypted traffic */
  securitySetupHighGMac.securitySuite = DLMS_SECURITY_SUITE_V0; securitySetupHighGMac.minimumInvocationCounter = 1;
  if ((ret = INIT_OBJECT(associationHighGMac, DLMS_OBJECT_TYPE_ASSOCIATION_LOGICAL_NAME, l4)) != 0) return ret;
  associationHighGMac.authenticationMechanismName.mechanismId = DLMS_AUTHENTICATION_HIGH_GMAC;
  OA_ATTACH(associationHighGMac.objectList, ALL_OBJECTS);
  associationHighGMac.clientSAP = 0x1;
  associationHighGMac.xDLMSContextInfo.maxSendPduSize = associationHighGMac.xDLMSContextInfo.maxReceivePduSize = PDU_BUFFER_SIZE;
  associationHighGMac.xDLMSContextInfo.conformance = CONF_RW;
#ifndef DLMS_IGNORE_OBJECT_POINTERS
  associationHighGMac.securitySetup = &securitySetupHighGMac;
#else
  memcpy(associationHighGMac.securitySetupReference, securitySetupHighGMac.base.logicalName, 6);
#endif
  return 0;
}

/* ---------- persistence ---------- */
static void save_state(void) {
  if (store_append(REC_STATE, settings.base.cipher.invocationCounter, energyWh)) st.store_errors++;
  st.ic_saves++;
}
static void load_state(void) {
  meter_rec_t s, l; int hs = store_last(REC_STATE, &s) == 0, hl = store_last(REC_LOAD, &l) == 0;
  uint32_t ic = 0; energyWh = 0;
  if (hs) { ic = s.a; energyWh = s.b; }
  if (hl && (!hs || l.seq > s.seq)) energyWh = l.b;
  /* the counter must never repeat: jump past anything used since the last save */
  settings.base.cipher.invocationCounter = ic ? ic + 64u : 0;
}

/* ---------- the "metrology": a constant load stands in for the front end ---------- */
static void measure(void) {
  uint32_t now = HAL_GetTick(), dt = now - lastTick; lastTick = now;
  energyAcc_mJ += (uint64_t)simPowerW * dt;
  while (energyAcc_mJ >= 3600000ull) { energyAcc_mJ -= 3600000ull; energyWh++; }
}
static void capture(uint32_t epoch) {
  if (store_append(REC_LOAD, epoch, energyWh)) st.store_errors++;
  st.captures++;
}

/* ---------- stack callbacks ---------- */
static void time_now_gx(gxtime *value, unsigned char meterTime) {
  time_initUnix(value, time_current());
  if (meterTime) clock_utcToMeterTime(&clock1, value);
}
int svr_findObject(dlmsSettings *s, DLMS_OBJECT_TYPE objectType, int sn, unsigned char *ln, gxValueEventArg *e) {
  (void)sn; (void)ln;
  if (objectType == DLMS_OBJECT_TYPE_ASSOCIATION_LOGICAL_NAME) {
    uint16_t pos; objectArray objects; gxObject *tmp[6];
    oa_attach(&objects, tmp, sizeof(tmp) / sizeof(tmp[0])); objects.size = 0;
    if (oa_getObjects(&s->objects, DLMS_OBJECT_TYPE_ASSOCIATION_LOGICAL_NAME, &objects) == 0) {
      gxAssociationLogicalName *a;
      for (pos = 0; pos != objects.size; ++pos)
        if (oa_getByIndex(&objects, pos, (gxObject **)&a) == 0 && a->clientSAP == s->clientAddress && a->authenticationMechanismName.mechanismId == s->authentication) { e->target = (gxObject *)a; break; }
    }
  }
  return 0;
}
unsigned char svr_isTarget(dlmsSettings *s, uint32_t serverAddress, uint32_t clientAddress) {
  objectArray objects; gxObject *tmp[6]; unsigned char ret = 0; uint16_t pos;
  oa_init(&objects); oa_attach(&objects, tmp, sizeof(tmp) / sizeof(tmp[0])); objects.size = 0;
  if (oa_getObjects(&s->objects, DLMS_OBJECT_TYPE_ASSOCIATION_LOGICAL_NAME, &objects) == 0) {
    gxAssociationLogicalName *a;
    for (pos = 0; pos != objects.size; ++pos)
      if (oa_getByIndex(&objects, pos, (gxObject **)&a) == 0 && a->clientSAP == clientAddress) {
        if (!keys_ok && a->authenticationMechanismName.mechanismId != DLMS_AUTHENTICATION_NONE) break;   /* not provisioned: LOW and HIGH are off, the meter stays silent */
        ret = 1;
        s->proposedConformance = a->xDLMSContextInfo.conformance; s->expectedClientSystemTitle = NULL; s->expectedInvocationCounter = NULL;
        s->expectedSecuritySuite = 0; s->expectedSecurityPolicy = 0xFF;
        if (a->securitySetup != NULL) {
          if (a->securitySetup->clientSystemTitle.size == 8) s->expectedClientSystemTitle = a->securitySetup->clientSystemTitle.data;
          if (a->securitySetup == &securitySetupHighGMac) s->expectedInvocationCounter = &securitySetupHighGMac.minimumInvocationCounter;
          s->expectedSecuritySuite = a->securitySetup->securitySuite;
          if (a->securitySetup->securityPolicy != 0) s->expectedSecurityPolicy = a->securitySetup->securityPolicy;
        }
        break;
      }
  }
  if (ret) {   /* address: broadcast (all ones) or the one derived from the serial number */
    unsigned char broadcast = (serverAddress & 0x3FFF) == 0x3FFF || (serverAddress & 0x7F) == 0x7F;
    if (!(broadcast || (serverAddress & 0x3FFF) == SERIAL_NUMBER % 10000 + 1000)) ret = 0;
    if (broadcast) s->serverAddress = SERIAL_NUMBER % 10000 + 1000;
  }
  return ret;
}
DLMS_SOURCE_DIAGNOSTIC svr_validateAuthentication(dlmsServerSettings *s, DLMS_AUTHENTICATION authentication, gxByteBuffer *password) {
  (void)s;
  if (authentication != DLMS_AUTHENTICATION_NONE && !keys_ok) return DLMS_SOURCE_DIAGNOSTIC_AUTHENTICATION_FAILURE;
  if (authentication == DLMS_AUTHENTICATION_LOW && bb_compare(password, associationLow.secret.data, associationLow.secret.size) == 0)
    return DLMS_SOURCE_DIAGNOSTIC_AUTHENTICATION_FAILURE;
  return DLMS_SOURCE_DIAGNOSTIC_NONE;   /* high levels are checked in the second phase of the handshake */
}
DLMS_ACCESS_MODE svr_getAttributeAccess(dlmsSettings *s, gxObject *obj, unsigned char index) {
  /* attribute 7 of an Association LN is its secret: never readable, at any level, and never writable over the link */
  if (obj->objectType == DLMS_OBJECT_TYPE_ASSOCIATION_LOGICAL_NAME && index == 7) return DLMS_ACCESS_MODE_NONE;
  if (index == 1) return DLMS_ACCESS_MODE_READ;
  if (s->authentication == DLMS_AUTHENTICATION_NONE) {      /* public: identity, time and its own association only */
    if (obj == BASE(ldn) || obj == BASE(clock1) || obj == BASE(associationNone)) return DLMS_ACCESS_MODE_READ;
    return DLMS_ACCESS_MODE_NONE;                          /* register, profile, other associations, security setup, HDLC */
  }
  if (obj->objectType == DLMS_OBJECT_TYPE_CLOCK && index == 2) return DLMS_ACCESS_MODE_READ_WRITE;   /* time can be set when authenticated */
  return DLMS_ACCESS_MODE_READ;                             /* LOW and HIGH read the register and the profile */
}
DLMS_METHOD_ACCESS_MODE svr_getMethodAccess(dlmsSettings *s, gxObject *obj, unsigned char index) {
  (void)obj; (void)index;
  return s->authentication == DLMS_AUTHENTICATION_NONE ? DLMS_METHOD_ACCESS_MODE_NONE : DLMS_METHOD_ACCESS_MODE_ACCESS;
}

/* Profile rows come from the flash log: [clock as octet string][energy as double-long-unsigned]. */
static int readProfile(dlmsSettings *s, gxProfileGeneric *pg, gxValueEventArg *e) {
  /* The stack's block-transfer convention: transactionStartIndex is the next row (0 based) and the transfer is
   * finished when it equals transactionEndIndex, which is one past the last row. */
  int ret = 0; unsigned char first = e->transactionEndIndex == 0 && e->transactionStartIndex == 0; uint32_t n = store_count(REC_LOAD);
  pg->entriesInUse = n;
  e->byteArray = 1; e->handled = 1;
  if (e->value.byteArr == NULL) { e->value.byteArr = (gxByteBuffer *)gxmalloc(sizeof(gxByteBuffer)); bb_init(e->value.byteArr); }
  e->value.vt = DLMS_DATA_TYPE_OCTET_STRING;
  if (first) {
    if (e->selector == 0) { e->transactionStartIndex = 0; e->transactionEndIndex = n; }
    else if (e->selector == 2) {                 /* by entry: from_entry and to_entry, 1 based, 0 means the last */
      dlmsVARIANT *it; uint32_t from = 1, to = 0;
      if ((ret = va_getByIndex(e->parameters.Arr, 0, &it)) == 0) { from = var_toInteger(it);
        if ((ret = va_getByIndex(e->parameters.Arr, 1, &it)) == 0) to = var_toInteger(it); }
      if (ret != 0) { from = 1; to = 0; n = 0; ret = 0; }
      if (from == 0) from = 1;
      if (to == 0 || to > n) to = n;
      if (from > to) { from = 1; to = 0; }
      e->transactionStartIndex = from - 1; e->transactionEndIndex = to;
    } else { e->transactionStartIndex = e->transactionEndIndex = 0; }   /* selector 1 (by range): not supported, returns no rows */
  }
  bb_clear(e->value.byteArr);
  if (first) ret = cosem_setArray(e->value.byteArr, (uint16_t)(e->transactionEndIndex - e->transactionStartIndex));
  if (ret == 0) {
    while (e->transactionStartIndex != e->transactionEndIndex) {
      uint16_t pduSize = (uint16_t)e->value.byteArr->size; meter_rec_t r; gxtime tm;
      /* the value buffer grows without a limit here: stop at the PDU size the client allows, less room for headers and the GCM tag */
      if (pduSize + 21u > (uint32_t)(s->maxPduSize > 64 ? s->maxPduSize - 48u : 16u)) break;
      if (store_get(REC_LOAD, e->transactionStartIndex, &r) != 0) { e->transactionEndIndex = e->transactionStartIndex; break; }
      if ((ret = cosem_setStructure(e->value.byteArr, 2)) == 0) {
        time_initUnix(&tm, r.a); clock_utcToMeterTime(&clock1, &tm);
        if ((ret = cosem_setDateTimeAsOctetString(e->value.byteArr, &tm)) == 0) ret = cosem_setUInt32(e->value.byteArr, r.b);
      }
      if (ret != 0) { if (ret == DLMS_ERROR_CODE_OUTOFMEMORY) { e->value.byteArr->size = pduSize; ret = 0; } break; }
      ++e->transactionStartIndex;
    }
  }
  return ret;
}
void svr_preRead(dlmsSettings *s, gxValueEventCollection *args) {
  gxValueEventArg *e; int pos;
  for (pos = 0; pos != args->size; ++pos) {
    if (vec_getByIndex(args, pos, &e) != 0) return;
    if (e->index == 1) continue;
    if (e->target->objectType == DLMS_OBJECT_TYPE_ASSOCIATION_LOGICAL_NAME) continue;
    if (e->target == BASE(clock1) && e->index == 2) {
      gxtime dt; time_now_gx(&dt, 1);
      if (e->value.byteArr == NULL) { e->value.byteArr = (gxByteBuffer *)gxmalloc(sizeof(gxByteBuffer)); bb_init(e->value.byteArr); }
      e->error = cosem_setDateTimeAsOctetString(e->value.byteArr, &dt);
      e->value.vt = DLMS_DATA_TYPE_OCTET_STRING; e->handled = 1;
    } else if (e->target == BASE(loadProfile) && e->index == 2) {
      e->error = (DLMS_ERROR_CODE)readProfile(s, &loadProfile, e);
#ifdef METER_DEBUG
      fprintf(stderr, "readProfile error %d start %u end %u n %u\n", (int)e->error, (unsigned)e->transactionStartIndex, (unsigned)e->transactionEndIndex, (unsigned)loadProfile.entriesInUse);
#endif
    } else if (e->target == BASE(loadProfile) && e->index == 7) {
      loadProfile.entriesInUse = store_count(REC_LOAD);
    }
  }
  (void)s;
}
void svr_preWrite(dlmsSettings *s, gxValueEventCollection *args) { (void)s; (void)args; }
void svr_preAction(dlmsSettings *s, gxValueEventCollection *args) { (void)s; (void)args; }
void svr_postRead(dlmsSettings *s, gxValueEventCollection *args) { (void)s; (void)args; }
void svr_postAction(dlmsSettings *s, gxValueEventCollection *args) { (void)s; (void)args; }
void svr_postWrite(dlmsSettings *s, gxValueEventCollection *args) {
  gxValueEventArg *e; int pos; (void)s;
  for (pos = 0; pos != args->size; ++pos) {
    if (vec_getByIndex(args, pos, &e) != 0) return;
    if (e->target == BASE(clock1) && e->index == 2 && e->error == 0) {   /* the client set the time: hand it to the RTC */
      #ifdef METER_DEBUG
      fprintf(stderr, "clock write: dev %d extra %d epoch(raw) %u\n", (int)clock1.time.deviation, (int)clock1.time.extraInfo, (unsigned)time_toUnixTime2(&clock1.time));
#endif
      { gxtime tm = clock1.time; time_toUTC(&tm); meter_set_epoch(time_toUnixTime2(&tm)); }   /* the client may send local time with its deviation */
      nextCapture = 0;
    }
  }
}
void svr_preGet(dlmsSettings *s, gxValueEventCollection *args) { (void)s; (void)args; }
void svr_postGet(dlmsSettings *s, gxValueEventCollection *args) { (void)s; (void)args; }
int svr_connected(dlmsServerSettings *s) { (void)s; return 0; }
int svr_invalidConnection(dlmsServerSettings *s) { (void)s; return 0; }
int svr_disconnected(dlmsServerSettings *s) {
  if (s->base.cipher.security != 0 && (s->base.connected & DLMS_CONNECTION_STATE_DLMS) != 0) save_state();   /* keep the counter across a restart */
  return 0;
}
void svr_trace(const char *str, const char *data) {
#ifdef METER_DEBUG
  fprintf(stderr, "trace: %s %s\n", str, data ? data : "");
#else
  (void)str; (void)data;
#endif
}

/* ---------- start and loop ---------- */
int meter_init(UART_HandleTypeDef *uart, RTC_HandleTypeDef *rtc, uint32_t flash_base) {
  int ret;
  meter_uart = uart; meter_rtc = rtc; storeBase = flash_base;
  store_init(flash_base);
  load_keys();
  if (!keys_ok) {
    static const char msg[] = "METER keys blank: LOW and HIGH associations are off, only the public one answers\r\n";
    HAL_UART_Transmit(uart, (const uint8_t *)msg, (uint16_t)(sizeof msg - 1), 1000);
  }
  svr_init(&settings, 1, DLMS_INTERFACE_TYPE_HDLC, HDLC_BUFFER_SIZE, PDU_BUFFER_SIZE, frameBuff, HDLC_HEADER_SIZE + HDLC_BUFFER_SIZE, pduBuff, PDU_BUFFER_SIZE);
  BB_ATTACH(settings.base.ctoSChallenge, C2S, 0); BB_ATTACH(settings.base.stoCChallenge, S2C, 0);
  bb_attach(&reply, replyFrame, 0, sizeof(replyFrame));
  memcpy(SERVER_SYSTEM_TITLE + 4, &(uint32_t){ SERIAL_NUMBER }, 4);
  bb_clear(&settings.base.cipher.systemTitle); bb_set(&settings.base.cipher.systemTitle, SERVER_SYSTEM_TITLE, 8);
  bb_clear(&settings.base.cipher.blockCipherKey); bb_set(&settings.base.cipher.blockCipherKey, BLOCK_KEY, 16);
  bb_clear(&settings.base.cipher.authenticationKey); bb_set(&settings.base.cipher.authenticationKey, AUTH_KEY, 16);
  OA_ATTACH(settings.base.objects, ALL_OBJECTS);
  if ((ret = addLdn()) || (ret = addClock()) || (ret = addEnergy()) || (ret = addLoadProfile()) || (ret = addAssociations()) || (ret = addHdlc())
      || (ret = oa_verify(&settings.base.objects)) || (ret = svr_initialize(&settings))) return ret;
  settings.defaultClock = &clock1;
  load_state();
  lastTick = HAL_GetTick();
  nextCapture = 0;
  return 0;
}
void meter_set_sim_power_w(uint32_t w) { simPowerW = w; }
void meter_set_capture_period_s(uint32_t s) { capturePeriod = s; loadProfile.capturePeriod = s; }
const meter_stats_t *meter_stats(void) { st.energy_wh = energyWh; st.last_ic = settings.base.cipher.invocationCounter; return &st; }

void meter_poll(void) {
  uint8_t b; int budget = 256;
  measure();
  uint32_t now = time_current();
  if (nextCapture == 0) nextCapture = now + capturePeriod;
  else if (now >= nextCapture) { capture(now); nextCapture = now + capturePeriod; }
  while (budget-- > 0 && HAL_UART_Receive(meter_uart, &b, 1, 0) == HAL_OK) {
    st.rx_bytes++;
    if (svr_handleRequest3(&settings, b, &reply) != 0) { svr_reset(&settings); continue; }
    if (reply.size != 0) {
      HAL_UART_Transmit(meter_uart, reply.data, (uint16_t)reply.size, 1000); st.tx_bytes += reply.size; st.frames_out++;
    }
  }
  if (executeTime <= now) { uint32_t next = 0; svr_run(&settings, now, &next); executeTime = next; }
}
