//
// FILE            iotaulMeasuresTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The measures as records: what the record is, its time, where it goes, and what is refused
//
#include <stdio.h>                                    // snprintf, sscanf
#include <string.h>                                   // strcmp, strlen, strstr, memset
#include <time.h>                                     // time

#include "iotaTest.h"                                 // driver, driverStartAll, testBroker*, mqttMessage, memoryFailsAt




COR_TEST(theEndpointsOfDataChannels)
{
  COR_CHECK_INT(driverStart("{}"), BRIDGE_OK);

  COR_CHECK_INT(driver.channelAdd("key",       BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("key",       BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("key/dev",   BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("",          BridgeChannelTopic, BridgeDirectionIn), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.channelAdd("/dev",      BridgeChannelTopic, BridgeDirectionIn), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.channelAdd("key/",      BridgeChannelTopic, BridgeDirectionIn), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.channelAdd("key/dev/t", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_BAD_INPUT);

  COR_CHECK_INT(driver.channelDel("other"),   BRIDGE_NOT_FOUND);
  COR_CHECK_INT(driver.channelDel("key"),     BRIDGE_OK);
  COR_CHECK_INT(driver.channelDel("key"),     BRIDGE_NOT_FOUND);
  COR_CHECK_INT(driver.channelDel("key/dev"), BRIDGE_OK);

  memoryFailsAt(0);
  COR_CHECK_INT(driver.channelAdd("a", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_ERR);
  memoryFailsAt(1);
  COR_CHECK_INT(driver.channelAdd("a", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_ERR);
  memoryBack();
  COR_CHECK_INT(driver.channelDel("a"), BRIDGE_NOT_FOUND);
  COR_CHECK_INT(driver.channelAdd("a", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);
  COR_CHECK_INT(driver.channelDel("a"), BRIDGE_OK);

  driver.close();
}



//
// post - a payload over HTTP, at a time
//
static int post(const char* payload)
{
  testBrokerForget();
  return testBrokerHttp("POST", "/iot/d", "k=th&i=d", NULL, payload);
}

#define D ",\"@deviceId\":\"d\",\"@apikey\":\"th\"}"
#define T "2026-10-20T21:00:00Z|"

COR_TEST(ultraLightGroups)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("th", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);

  //
  // key|value|...: a value JSON when it is JSON, else a string
  //
  COR_CHECK_INT(post(T "t|21.5"), 200);
  COR_CHECK_STR(testBrokerSaid(), "sampleIn iotaul th {\"t\":21.5" D " 1792530000000000000\n");
  COR_CHECK_INT(post(T "t|21|on|true|no|null|s|warm|l|[1,\"a\"]|o|{\"a\":1}|q|\"21\"|v|1 2|z|007|d|2026-10-20"), 200);
  COR_CHECK_STR(testBrokerSaid(), "sampleIn iotaul th {\"t\":21,\"on\":true,\"no\":null,\"s\":\"warm\",\"l\":[1,\"a\"],\"o\":{\"a\":1},\"q\":\"21\",\"v\":\"1 2\","
                                  "\"z\":\"007\",\"d\":\"2026-10-20\"" D " 1792530000000000000\n");

  //
  // A bar before it all; id and type renamed; a timestamp that is no time stays in the record, an empty one is none
  //
  COR_CHECK_INT(post("|" T "id|x|type|y"), 200);
  COR_CHECK_STR(testBrokerSaid(), "sampleIn iotaul th {\"measure_id\":\"x\",\"measure_type\":\"y\"" D " 1792530000000000000\n");
  COR_CHECK_INT(post("noon|t|1"), 200);
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul th {\"t\":1,\"TimeInstant\":\"noon\"" D " ") != NULL);
  COR_CHECK_INT(post("||t|1"), 200);
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul th {\"t\":1" D " ") != NULL);

  //
  // A '@' in a value makes no command of it
  //
  COR_CHECK_INT(post("mail|joe@example.org"), 200);
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul th {\"mail\":\"joe@example.org\"" D " ") != NULL);
  COR_CHECK_INT(post("t|1#mail|joe@example.org"), 200);
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul th {\"mail\":\"joe@example.org\"" D " ") != NULL);

  driver.close();
}



COR_TEST(aMultiMeasure)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("th", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);

  COR_CHECK_INT(post("2026-10-20T21:00:02Z|n|1#" T "n|2#|" T "n|3#2026-10-20T20:59:59Z|n|4"), 200);
  COR_CHECK_STR(testBrokerSaid(), "sampleIn iotaul th {\"n\":4" D " 1792529999000000000\n"
                                  "sampleIn iotaul th {\"n\":2" D " 1792530000000000000\n"
                                  "sampleIn iotaul th {\"n\":3" D " 1792530000000000000\n"
                                  "sampleIn iotaul th {\"n\":1" D " 1792530002000000000\n");

  //
  // 't' is the time of every group, over its own - also one that is no time
  //
  testBrokerForget();
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/d", "k=th&i=d&t=2026-10-20T21:00:00Z", NULL, "2026-10-20T21:00:02Z|n|1#n|2#noon|n|3"), 200);
  COR_CHECK_STR(testBrokerSaid(), "sampleIn iotaul th {\"n\":1" D " 1792530000000000000\n"
                                  "sampleIn iotaul th {\"n\":2" D " 1792530000000000000\n"
                                  "sampleIn iotaul th {\"n\":3" D " 1792530000000000000\n");
  driver.close();
}



COR_TEST(whatIsNoMeasure)
{
  static const char* payloadV[][2] =
  {
    { "t",            "t" },          { "t|",           "t|" },         { "|",            "" },
    { "|t",           "t" },          { "t|1||2",       "t|1||2" },      { "t|1|h|",       "t|1|h|" },
    { "t||h|1",       "t||h|1" },     { "x||1",         "x||1" },       { "#",            "" },
    { "t|1#",         "" },           { "t|1#h",        "h" },          { "t|1#|h#x|2",   "h" },
    { "a \"b\"",      "a \\\"b\\\"" }
  };

  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("th",      BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("dev/one", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);

  for (int ix = 0; ix < (int) (sizeof(payloadV) / sizeof(payloadV[0])); ix++)
  {
    char expected[256];

    snprintf(expected, sizeof(expected), "{\"name\":\"PARSE_ERROR\",\"message\":\"There was a syntax error in the Ultralight request: Parsing group:%s\"}",
             payloadV[ix][1]);
    COR_CHECK_INT(post(payloadV[ix][0]), 400);
    COR_CHECK_STR(testBrokerHttpBody, expected);
    COR_CHECK_STR(testBrokerSaid(), "");              // the payload is refused whole
  }

  COR_CHECK_INT(testBrokerHttp("POST", "/iot/d", "k=de&i=one", NULL, "t|1"), 404);
  COR_CHECK_STR(testBrokerHttpBody, "{\"name\":\"DEVICE_GROUP_NOT_FOUND\",\"message\":\"Couldn't find device group for apikey de\"}");
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/d", "k=dev&i=two", NULL, "t|1"), 404);
  COR_CHECK_STR(testBrokerHttpBody, "{\"name\":\"DEVICE_NOT_FOUND\",\"message\":\"No device was found with id:two and apikey dev\"}");
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/d", "k=dev&i=one", NULL, "t|1"), 200);
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul dev/one {\"t\":1,") != NULL);

  //
  // Over MQTT: logged and dropped - also an empty message, and one with a NUL in it
  //
  testBrokerForget();
  mqttMessage("/th/d/attrs", "t");
  mqttMessageBytes("/th/d/attrs", NULL, 0);
  mqttMessageBytes("/th/d/attrs", "t|1\0#h|2#x|3", 13);
  COR_CHECK_STR(testBrokerSaid(), "");

  driver.close();
}



COR_TEST(oneAttribute)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("th", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);

  mqttMessage("/th/d/attrs/a", "21.5");
  mqttMessage("/th/d/attrs/a", "t|1#2 joe@x");        // no UltraLight: the value as it is
  mqttMessageBytes("/th/d/attrs/a", NULL, 0);
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul th {\"a\":21.5" D " ") != NULL);
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul th {\"a\":\"t|1#2 joe@x\"" D " ") != NULL);
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul th {\"a\":\"\"" D " ") != NULL);

  driver.close();
}



// -----------------------------------------------------------------------------
//
// timeOf - the time the record of a measure with this 't' has; 0: the arrival time - 't' was not taken
//
static long long timeOf(const char* t)
{
  char      params[128];
  long long recordTime = -1;
  long long now        = (long long) time(NULL) * 1000000000LL;

  testBrokerForget();
  snprintf(params, sizeof(params), "k=th&i=dev&d=v|1&t=%s", t);
  COR_CHECK_INT(testBrokerHttp("GET", "/iot/d", params, NULL, NULL), 200);
  COR_CHECK_INT(sscanf(testBrokerSaid(), "sampleIn %*s %*s %*s %lld", &recordTime), 1);

  return ((recordTime >= now) && (recordTime < now + 60 * 1000000000LL)) ? 0 : recordTime;
}

COR_TEST(theTimeOfAMeasure)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("th", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);

  //
  // ISO 8601, by hand: date -u -d <time> +%s
  //
  COR_CHECK_INT(timeOf("2026-10-20T21:00:00Z"),               1792530000000000000LL);
  COR_CHECK_INT(timeOf("2026-10-20T21:00:00.5Z"),             1792530000500000000LL);
  COR_CHECK_INT(timeOf("2026-10-20T21:00:00.1234567899Z"),    1792530000123456789LL);
  COR_CHECK_INT(timeOf("2026-10-20T23:00:00+02:00"),          1792530000000000000LL);
  COR_CHECK_INT(timeOf("2026-10-20T15:30:00.25-05:30"),       1792530000250000000LL);
  COR_CHECK_INT(timeOf("2024-02-29T00:00:00Z"),               1709164800000000000LL);
  COR_CHECK_INT(timeOf("2000-02-29T12:00:00Z"),                951825600000000000LL);
  COR_CHECK_INT(timeOf("2016-12-31T23:59:60Z"),               1483228800000000000LL);   // a leap second
  COR_CHECK_INT(timeOf("1969-12-31T23:59:59Z"),                       -1000000000LL);

  //
  // Not a time
  //
  COR_CHECK_INT(timeOf(""),                          0);
  COR_CHECK_INT(timeOf("yesterday"),                 0);
  COR_CHECK_INT(timeOf("2026-10-20"),                0);
  COR_CHECK_INT(timeOf("2026-10-20T21:00:00"),       0);
  COR_CHECK_INT(timeOf("2026-10-20T21:00:00.Z"),     0);
  COR_CHECK_INT(timeOf("2026-10-20T21:00:00Zulu"),   0);
  COR_CHECK_INT(timeOf("2026-10-20T21:00:00+2"),     0);
  COR_CHECK_INT(timeOf("2026-10-20T21:00:00+02:00x"), 0);
  COR_CHECK_INT(timeOf("2026-10-20T21:00:00+24:00"), 0);
  COR_CHECK_INT(timeOf("2026-10-20T21:00:00+02:60"), 0);
  COR_CHECK_INT(timeOf("2026-10-20T21:00:00+-2:00"), 0);
  COR_CHECK_INT(timeOf("2026-10-20T-1:00:00Z"),      0);
  COR_CHECK_INT(timeOf("2026-10-20T 1:00:00Z"),      0);
  COR_CHECK_INT(timeOf("-026-10-20T21:00:00Z"),      0);
  COR_CHECK_INT(timeOf("2026-00-20T21:00:00Z"),      0);
  COR_CHECK_INT(timeOf("2026-13-20T21:00:00Z"),      0);
  COR_CHECK_INT(timeOf("2026-10-00T21:00:00Z"),      0);
  COR_CHECK_INT(timeOf("2026-11-31T21:00:00Z"),      0);
  COR_CHECK_INT(timeOf("2026-02-29T21:00:00Z"),      0);
  COR_CHECK_INT(timeOf("2100-02-29T21:00:00Z"),      0);
  COR_CHECK_INT(timeOf("2026-10-20T24:00:00Z"),      0);
  COR_CHECK_INT(timeOf("2026-10-20T21:60:00Z"),      0);
  COR_CHECK_INT(timeOf("2026-10-20T21:00:61Z"),      0);

  //
  // A time that 64 bits of nanoseconds cannot say
  //
  COR_CHECK_INT(timeOf("2262-04-11T23:47:15Z"),      9223372035000000000LL);
  COR_CHECK_INT(timeOf("9999-12-31T23:59:59Z"),      0);
  COR_CHECK_INT(timeOf("0001-01-01T00:00:00Z"),      0);

  driver.close();
}



COR_TEST(aMeasureThatIsNotStoredIsNotAnswered200)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("th", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);

  testBrokerAnswer = BRIDGE_ERR;                      // the broker wrote nothing
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/d", "k=th&i=d", NULL, "t|1"), 500);
  COR_CHECK_STR(testBrokerHttpBody, "{\"name\":\"INTERNAL_ERROR\",\"message\":\"the measure could not be stored\"}");
  testBrokerAnswer = BRIDGE_NOT_FOUND;                // nobody asked for it: no error
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/d", "k=th&i=d", NULL, "t|1"), 200);
  testBrokerAnswer = BRIDGE_OK;

  driver.close();
}



//
// noMemory - each allocation of a request fails, one after the other: the device is told
//
static void noMemory(const char* payload, const char* record)
{
  int n = 0;

  for (;; n++)
  {
    memoryFailsAt(n);

    int  status = post(payload);
    bool failed = memoryBack();

    if (failed == false)
    {
      COR_CHECK_INT(status, 200);
      COR_CHECK(strstr(testBrokerSaid(), record) != NULL);
      break;
    }

    COR_CHECK_INT(status, 500);

    if ((status != 500) || (n > 100))
      break;
  }

  COR_CHECK(n > 2);
}

COR_TEST(aMeasureAndNoMemory)
{
  static char big[60 * 1024];                         // more than the buffer on the stack: the trees are malloc'd

  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("th", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);

  int len = snprintf(big, sizeof(big), "t|[0");
  while (len < (int) sizeof(big) - 100)
    len += snprintf(&big[len], sizeof(big) - len, ",1");
  snprintf(&big[len], sizeof(big) - len, "]#end|1");
  noMemory(big, "{\"end\":1,");
  noMemory("t|1", "{\"t\":1,");

  len = snprintf(big, sizeof(big), "noon");           // the last allocations of a group: its timestamp's
  for (int ix = 0; ix < 60; ix++)
    len += snprintf(&big[len], sizeof(big) - len, "|k%d|1", ix);
  memset(&big[len], 0, 1);
  noMemory(big, "\"k59\":1,\"TimeInstant\":\"noon\"");

  int n = 0;                                          // one attribute, over MQTT: nothing is handed over of what was lost

  for (; n < 100; n++)
  {
    testBrokerForget();
    memoryFailsAt(n);
    mqttMessage("/th/d/attrs/a", "1");
    if (memoryBack() == false)
      break;
    COR_CHECK_STR(testBrokerSaid(), "");
  }

  COR_CHECK(strstr(testBrokerSaid(), "{\"a\":1,") != NULL);
  driver.close();
}



//
// noChunk - the allocator that a tree is built in gets no more than the buffer on the stack; anything else is there
//
static void* noChunk(size_t size)
{
  return (size == 16 * 1024) ? NULL : __real_malloc(size);
}

COR_TEST(noMemoryWhereverTheBufferOnTheStackEnds)
{
  static char body[2048];
  int         stored = 0;
  int         lost   = 0;

  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("th", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);

  //
  // One value more each time: the first allocation that does not fit is another one each time, from the last of the
  // record to the first of the tree
  //
  for (int values = 1; values < 200; values++)
  {
    int len = snprintf(body, sizeof(body), "noon|t|[0");

    for (int ix = 1; ix < values; ix++)
      len += snprintf(&body[len], sizeof(body) - len, ",1");
    snprintf(&body[len], sizeof(body) - len, "]");

    testBrokerForget();
    mallocMock = noChunk;
    int status = post(body);
    mallocMock = NULL;

    if (strcmp(testBrokerSaid(), "") != 0)
      stored++;
    else
    {
      COR_CHECK_INT(status, 500);
      lost++;
    }
  }

  COR_CHECK(stored > 0);
  COR_CHECK(lost > 0);
  driver.close();
}
