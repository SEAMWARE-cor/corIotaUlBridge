//
// FILE            iotaulExecutorTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The commands: what a device is sent over each transport, and which execution its answer completes
//
#include <stdio.h>                                    // snprintf
#include <string.h>                                   // memset, strlen, strstr

#include "iotaTest.h"                                 // driver, driverStartAll, mqtt*, http*, testBroker*, memoryFailsAt

#include <corRest/corRestClient.h>                    // CORR_ERR_CONNECT



COR_TEST(whatIsSubscribedTo)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);

  mqttOnConnect(NULL, NULL, 5);                       // refused: nothing to subscribe to
  COR_CHECK_STR(mqttSaid(), "");
  mqttOnConnect(NULL, NULL, 0);
  COR_CHECK_STR(mqttSaid(), "subscribe /+/+/cmdexe 1\n"
                            "subscribe /ul/+/+/cmdexe 1\n"
                            "subscribe ul/+/+/cmdexe 1\n"
                            "subscribe /+/+/attrs 1\n"
                            "subscribe /+/+/attrs/+ 1\n"
                            "subscribe /ul/+/+/attrs 1\n"
                            "subscribe /ul/+/+/attrs/+ 1\n"
                            "subscribe ul/+/+/attrs 1\n"
                            "subscribe ul/+/+/attrs/+ 1\n");
  mqttOnDisconnect(NULL, NULL, 7);
  mqttOnDisconnect(NULL, NULL, 0);

  driver.close();
}



COR_TEST(aCommandOverMqtt)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);

  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on", "e1", "{\"value\":\"x\"}"), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on?qos=2&retain=true", "e2", "{\"value\":2}"), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/off?a=b&retain=yes&qos=1", "e3", "{\"value\":3}"), BRIDGE_OK);
  COR_CHECK_STR(mqttSaid(), "publish /key/dev/cmd dev@on|x 0 false\n"
                            "publish /key/dev/cmd dev@on|2 2 true\n"
                            "publish /key/dev/cmd dev@off|3 1 false\n");
  COR_CHECK_STR(testBrokerSaid(), "");                // not a word before the device answers

  //
  // The answer is the oldest execution's, of that command on that device - on any of the three topics
  //
  mqttMessage("/key/dev/cmdexe", "dev@on|done");
  COR_CHECK_STR(testBrokerSaid(), "serviceUpdateIn iotaul e1 completed - \"done\" -\n");
  testBrokerForget();
  mqttMessage("/ul/key/dev/cmdexe", "dev@off|4");
  mqttMessage("UL/key/dev/cmdexe", "dev@on|{\"a\":[1,true]}");
  COR_CHECK_STR(testBrokerSaid(), "serviceUpdateIn iotaul e3 completed - 4 -\n"
                                  "serviceUpdateIn iotaul e2 completed - {\"a\":[1,true]} -\n");

  testBrokerForget();
  mqttMessage("/key/dev/cmdexe", "dev@on|done");        // nobody waits any more
  COR_CHECK_STR(testBrokerSaid(), "");

  //
  // Another device, another apikey, another command: not its answer. A command handed over cannot be cancelled
  //
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on", "e4", NULL), BRIDGE_OK);
  mqttMessage("/key/dev2/cmdexe", "dev@on|done");
  mqttMessage("/key2/dev/cmdexe", "dev@on|done");
  mqttMessage("/key/dev/cmdexe",  "dev@off|4");
  COR_CHECK_STR(testBrokerSaid(), "");
  COR_CHECK_INT(driver.serviceCancel("iota-ul+mqtt://key/dev/on", "e4"), BRIDGE_UNSUPPORTED);
  COR_CHECK_INT(driver.serviceCancel("iota-ul+mqtt://key/dev/on", "e9"), BRIDGE_NOT_FOUND);

  testBrokerAnswer = BRIDGE_ERR;                      // the broker does not take it: a warning, no more
  mqttMessage("/key/dev/cmdexe", "dev@on|done");
  testBrokerAnswer = BRIDGE_OK;
  COR_CHECK_STR(testBrokerSaid(), "serviceUpdateIn iotaul e4 completed - \"done\" -\n");

  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on", "e5", "{}"), BRIDGE_OK);
  driver.close();                                     // with an execution that waits
}



//
// endedUpdate - the broker's serviceUpdateIn: e1 and e2 have ended, at their executionTimeout
//
static char updated[256];

static int endedUpdate(const char* bridgeName, const char* executionId, const char* status, const char* progress, const char* output, const char* error)
{
  (void) bridgeName;
  (void) status;
  (void) progress;
  (void) output;
  (void) error;
  snprintf(&updated[strlen(updated)], sizeof(updated) - strlen(updated), "%s ", executionId);
  return ((strcmp(executionId, "e1") == 0) || (strcmp(executionId, "e2") == 0)) ? BRIDGE_NOT_FOUND : BRIDGE_OK;
}

COR_TEST(anAnswerIsNotForAnExecutionThatHasEnded)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  testBroker.serviceUpdateIn = endedUpdate;

  for (int ix = 1; ix <= 4; ix++)
  {
    char id[8];

    snprintf(id, sizeof(id), "e%d", ix);
    COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on", id, "{\"value\":1}"), BRIDGE_OK);
  }

  mqttMessage("/key/dev/cmdexe", "dev@on|done");        // the device never answered the first two: this is e3's
  COR_CHECK_STR(updated, "e1 e2 e3 ");
  mqttMessage("/key/dev/cmdexe", "dev@on|done");
  COR_CHECK_STR(updated, "e1 e2 e3 e4 ");
  driver.close();
}



COR_TEST(aBrokerThatExecutesNoServicesIsToldNothing)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on", "e1", "{}"), BRIDGE_OK);
  testBroker.abiVersion = 10;
  mqttMessage("/key/dev/cmdexe", "dev@on|done");
  COR_CHECK_STR(testBrokerSaid(), "");
  driver.close();
}



COR_TEST(topicsThatAreNoDevices)
{
  char topic[600];

  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("key", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("ul", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on", "e1", "{}"), BRIDGE_OK);

  mqttMessage("/key//attrs",             "t|1");
  mqttMessage("//dev/attrs",             "t|1");
  mqttMessage("/key/dev",                "t|1");
  mqttMessage("/key/dev/other",          "t|1");
  mqttMessage("/key/dev/cmdexe/x",       "dev@on|done");
  mqttMessage("/x/key/dev/attrs/t",      "t|1");
  mqttMessage("/ul/key/dev/attrs/t/u",  "t|1");
  mqttMessage("",                        "t|1");

  //
  // A name too long to be one: cut, it would be another device's
  //
  snprintf(topic, sizeof(topic), "/key/%0300d/attrs", 0);
  mqttMessage(topic, "t|1");
  COR_CHECK_STR(testBrokerSaid(), "");

  //
  // 'ul' is a level before the apikey only when an apikey and a device follow it
  //
  mqttMessage("/ul/dev/attrs", "t|1");
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul ul {\"t\":1,\"@deviceId\":\"dev\",\"@apikey\":\"ul\"} ") != NULL);
  testBrokerForget();
  mqttMessage("/ul/dev/attrs/t", "1");
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul ul {\"t\":1,\"@deviceId\":\"dev\",\"@apikey\":\"ul\"} ") != NULL);
  testBrokerForget();
  mqttMessage("ul/key/dev/attrs", "t|1");
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul key {\"t\":1,\"@deviceId\":\"dev\",\"@apikey\":\"key\"} ") != NULL);
  testBrokerForget();
  mqttMessage("ul/key/dev/attrs/t", "1");
  COR_CHECK(strstr(testBrokerSaid(), "sampleIn iotaul key {\"t\":1,\"@deviceId\":\"dev\",\"@apikey\":\"key\"} ") != NULL);

  driver.close();
}



COR_TEST(endpointsAndInputsThatAreNoCommands)
{
  char url[700];

  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);

  COR_CHECK_INT(driver.serviceExecute("coap://key/dev/on",               "e1", "{}"), BRIDGE_NOT_FOUND);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://",                     "e1", "{}"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key",                  "e1", "{}"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev",              "e1", "{}"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key//on",              "e1", "{}"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on/off",       "e1", "{}"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+poll://key/dev",              "e1", "{}"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/path",            "e1", "{}"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/path?device=dev&cmd=", "e1", "{}"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/path?device=dev&c=on", "e1", "{}"), BRIDGE_BAD_INPUT);

  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on",           "e1", "[1]"),  BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on",           "e1", "{"),    BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+poll://key/dev/on",           "e1", "{"),    BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/p?device=dev&cmd=on",  "e1", "{"),    BRIDGE_BAD_INPUT);

  //
  // A name too long for any device: refused, not cut - cut, the command would go to another one
  //
  snprintf(url, sizeof(url), "iota-ul+mqtt://%0200d/dev/on", 0);
  COR_CHECK_INT(driver.serviceExecute(url, "e1", "{}"), BRIDGE_BAD_INPUT);
  snprintf(url, sizeof(url), "iota-ul+mqtt://key/%0300d/on", 0);
  COR_CHECK_INT(driver.serviceExecute(url, "e1", "{}"), BRIDGE_BAD_INPUT);
  snprintf(url, sizeof(url), "iota-ul+poll://key/dev/%0200d", 0);
  COR_CHECK_INT(driver.serviceExecute(url, "e1", "{}"), BRIDGE_BAD_INPUT);
  snprintf(url, sizeof(url), "iota-ul+http://host/p?device=dev&cmd=%0200d", 0);
  COR_CHECK_INT(driver.serviceExecute(url, "e1", "{}"), BRIDGE_BAD_INPUT);

  mqttAnswer = MOSQ_ERR_NO_CONN;                      // the publish fails: no execution is left waiting
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/first", "e0", "{}"), BRIDGE_ERR);
  mqttAnswer = MOSQ_ERR_SUCCESS;
  COR_CHECK_INT(driver.serviceCancel("", "e0"), BRIDGE_NOT_FOUND);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/first", "e1", "{}"), BRIDGE_OK);
  mqttAnswer = MOSQ_ERR_NO_CONN;
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/second", "e2", "{}"), BRIDGE_ERR);
  COR_CHECK_INT(driver.serviceCancel("", "e1"), BRIDGE_UNSUPPORTED);
  COR_CHECK_INT(driver.serviceCancel("", "e2"), BRIDGE_NOT_FOUND);
  COR_CHECK_STR(testBrokerSaid(), "");

  driver.close();
}



COR_TEST(aCommandOverHttp)
{
  COR_CHECK_INT(driverStart("{}"), BRIDGE_OK);        // neither MQTT nor a port is needed for it

  httpBody = "dev@on|done";
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host:81/a/b?device=dev&cmd=on", "e1", "{\"value\":\"x\"}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("serviceUpdateIn iotaul e1 completed - \"done\" -\n", 5000));
  httpBody = "dev@on|{\"a\":[1,true]}";
  COR_CHECK_INT(driver.serviceExecute("iota-ul+https://host/a?x=1&cmd=on&y=2&device=dev", "e2", "{\"value\":2}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("serviceUpdateIn iotaul e2 completed - {\"a\":[1,true]} -\n", 5000));
  httpBody = NULL;                                    // done, and nothing to say about it
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host?device=dev&cmd=on", "e3", "{\"value\":3}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("serviceUpdateIn iotaul e3 completed - - -\n", 5000));
  httpBody = "it is \"on\"";                          // not the form: the output as it is
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host?device=dev&cmd=on", "e4", "{\"value\":4}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("serviceUpdateIn iotaul e4 completed - \"it is \\\"on\\\"\" -\n", 5000));

  COR_CHECK_STR(httpSaid(), "POST http://host:81/a/b text/plain dev@on|x\n"
                            "POST https://host/a?x=1&y=2 text/plain dev@on|2\n"
                            "POST http://host text/plain dev@on|3\n"
                            "POST http://host text/plain dev@on|4\n");
  driver.close();
}



COR_TEST(anHttpDeviceThatFails)
{
  #define PROBLEM(detail) "failed - - {\"type\":\"https://uri.etsi.org/ngsi-ld/errors/InternalError\",\"title\":\"Device Refused\",\"status\":502,\"detail\":\"" detail "\"}\n"
  char url[700];

  COR_CHECK_INT(driverStart("{}"), BRIDGE_OK);

  httpStatus = 404;
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/x?device=dev&cmd=on", "e1", "{}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("serviceUpdateIn iotaul e1 " PROBLEM("the device answered 404"), 5000));

  httpResult      = CORR_ERR_CONNECT;
  httpStatus      = 0;
  httpErrorDetail = "connection refused";
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/x?device=dev&cmd=on", "e2", "{}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("serviceUpdateIn iotaul e2 " PROBLEM("the command could not be sent to http://host/x: connection refused"), 5000));

  httpResult      = CORR_OK;
  httpErrorDetail = "";
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/x?device=dev&cmd=on", "e3", "{}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("serviceUpdateIn iotaul e3 " PROBLEM("the command could not be sent to http://host/x: no answer"), 5000));

  //
  // The longest detail there is, every byte of it escaped, is still said
  //
  int len = snprintf(url, sizeof(url), "iota-ul+http://");
  memset(&url[len], 1, 600);
  snprintf(&url[len + 600], sizeof(url) - len - 600, "?device=dev&cmd=on");
  COR_CHECK_INT(driver.serviceExecute(url, "e4", "{}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("e4 failed - - {\"type\":", 5000));
  COR_CHECK(strstr(testBrokerSaid(), "\\u0001\\u0001\\u0001\"}\n") != NULL);

  driver.close();
}



//
// letGoAndJoin - close() has told the worker to stop, and waits for it: only now does the device answer
//
static int letGoAndJoin(pthread_t tid, void** resultPP)
{
  httpHold(false);
  return __real_pthread_join(tid, resultPP);
}

COR_TEST(closedWithCommandsInTheQueue)
{
  COR_CHECK_INT(driverStart("{}"), BRIDGE_OK);
  httpBody = "dev@on|done";

  httpHold(true);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/1?device=dev&cmd=on", "e1", "{}"), BRIDGE_OK);
  COR_CHECK(httpAwait("POST http://host/1 "));        // the worker is with e1
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/2?device=dev&cmd=on", "e2", "{}"), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/3?device=dev&cmd=on", "e3", "{}"), BRIDGE_OK);
  httpHold(false);
  COR_CHECK(testBrokerAwait("e3 completed", 5000));   // in the order they came
  COR_CHECK_STR(testBrokerSaid(), "serviceUpdateIn iotaul e1 completed - \"done\" -\n"
                                  "serviceUpdateIn iotaul e2 completed - \"done\" -\n"
                                  "serviceUpdateIn iotaul e3 completed - \"done\" -\n");

  httpHold(true);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/4?device=dev&cmd=on", "e4", "{}"), BRIDGE_OK);
  COR_CHECK(httpAwait("POST http://host/4 "));
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/5?device=dev&cmd=on", "e5", "{}"), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/6?device=dev&cmd=on", "e6", "{}"), BRIDGE_OK);

  pthread_joinMock = letGoAndJoin;
  driver.close();                                     // waits for e4; what the worker had not come to is not sent
  pthread_joinMock = NULL;
  COR_CHECK(strstr(testBrokerSaid(), "e4 completed") != NULL);

  COR_CHECK_INT(driverStart("{}"), BRIDGE_OK);        // and is not there for the next start
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/7?device=dev&cmd=on", "e7", "{}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("e7 completed", 5000));
  COR_CHECK(strstr(httpSaid(), "http://host/5") == NULL);
  COR_CHECK(strstr(httpSaid(), "http://host/6") == NULL);
  driver.close();
}



COR_TEST(pullCommands)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);

  COR_CHECK_INT(testBrokerHttp("GET", "/iot/d", "k=key&i=dev&getCmd=1", NULL, NULL), 200);
  COR_CHECK_STR(testBrokerHttpBody, "");

  COR_CHECK_INT(driver.serviceExecute("iota-ul+poll://key/dev/on",   "e1", "{\"value\":\"x\"}"), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+poll://key/dev/off",  "e2", "{\"value\":3}"),     BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+poll://key/dev2/on",  "e3", "{\"value\":3}"),     BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+poll://key2/dev/on",  "e4", "{\"value\":3}"),     BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+poll://key/dev/dim",  "e5", "{\"value\":3}"),     BRIDGE_OK);
  COR_CHECK_INT(driver.serviceCancel("", "e5"), BRIDGE_OK);         // the device has not asked for it yet
  COR_CHECK_INT(driver.serviceCancel("", "e5"), BRIDGE_NOT_FOUND);

  //
  // An answer to a command the device has not been given is no answer: the command stays, to be given
  //
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/d", "k=key&i=dev", "Content-Type: text/plain", "dev@on|done"), 200);
  COR_CHECK_STR(testBrokerSaid(), "");

  COR_CHECK_INT(testBrokerHttp("GET", "/iot/d", "k=key&i=dev&getCmd=1", NULL, NULL), 200);
  COR_CHECK_STR(testBrokerHttpBody, "dev@on|x|dev@off|3");
  COR_CHECK_STR(testBrokerHttpType, "text/plain");
  COR_CHECK_STR(testBrokerSaid(), "serviceUpdateIn iotaul e1 executing {\"delivered\":true} - -\n"
                                  "serviceUpdateIn iotaul e2 executing {\"delivered\":true} - -\n");
  COR_CHECK_INT(driver.serviceCancel("", "e1"), BRIDGE_UNSUPPORTED);

  COR_CHECK_INT(testBrokerHttp("GET", "/iot/d", "k=key&i=dev&getCmd=1", NULL, NULL), 200);
  COR_CHECK_STR(testBrokerHttpBody, "");        // given once

  testBrokerForget();
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/d", "k=key&i=dev", "Content-Type: text/plain", "dev@on|done"), 200);
  COR_CHECK_STR(testBrokerSaid(), "serviceUpdateIn iotaul e1 completed - \"done\" -\n");

  driver.close();
}



//
// executeNoMemory - each allocation of the execute fails, one after the other: refused for that, not for its input, and
// nothing is left waiting
//
static void executeNoMemory(const char* id, const char* url, const char* input)
{
  int n = 0;

  for (;; n++)
  {
    memoryFailsAt(n);

    int  r      = driver.serviceExecute(url, id, input);
    bool failed = memoryBack();

    COR_CHECK_INT(r, (failed == true) ? BRIDGE_ERR : BRIDGE_OK);

    if (failed == false)
      break;

    COR_CHECK_INT(driver.serviceCancel(url, id), BRIDGE_NOT_FOUND);

    if ((r != BRIDGE_ERR) || (n > 100))
      break;
  }

  COR_CHECK(n > 2);
}

static char big[80 * 1024];                           // more than the buffers on the stack: the trees are malloc'd

COR_TEST(aCommandAndNoMemory)
{
  int len = snprintf(big, sizeof(big), "{\"value\":{\"l\":[0");

  while (len < 40 * 1024)
    len += snprintf(&big[len], sizeof(big) - len, ",1");
  snprintf(&big[len], sizeof(big) - len, "]}}");

  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  executeNoMemory("m1", "iota-ul+mqtt://key/dev/on", big);
  executeNoMemory("m2", "iota-ul+mqtt://key/dev/on", "{\"value\":\"x\"}");
  executeNoMemory("m3", "iota-ul+poll://key/dev/on", big);
  httpHold(true);                                     // the worker allocates nothing meanwhile
  executeNoMemory("m4", "iota-ul+http://host/x?device=dev&cmd=on", big);
  httpHold(false);
  COR_CHECK(testBrokerAwait("m4 completed", 5000));
  driver.close();
}



//
// answerNoMemory - each allocation of reading an HTTP device's answer fails: the execution ends, and says so
//
static void answerNoMemory(const char* body, const char* completed)
{
  char id[16];
  char text[64];
  int  n = 0;

  httpBody = body;

  for (;; n++)
  {
    testBrokerForget();
    httpHold(true);
    snprintf(id,   sizeof(id),   "n%d", n);
    snprintf(text, sizeof(text), "POST http://host/%d ", n);

    char url[128];
    snprintf(url, sizeof(url), "iota-ul+http://host/%d?device=dev&cmd=on", n);
    COR_CHECK_INT(driver.serviceExecute(url, id, "{}"), BRIDGE_OK);
    COR_CHECK(httpAwait(text));

    memoryFailsAt(n);
    httpHold(false);
    snprintf(text, sizeof(text), "serviceUpdateIn iotaul %s ", id);
    COR_CHECK(testBrokerAwait(text, 5000));

    if (memoryBack() == false)
    {
      COR_CHECK(strstr(testBrokerSaid(), completed) != NULL);
      break;
    }

    bool failed = (strstr(testBrokerSaid(), "\"title\":\"Out Of Memory\",\"status\":500") != NULL);

    COR_CHECK(failed);
    if ((failed == false) || (n > 100))
      break;
  }

  COR_CHECK(n > 1);
}

COR_TEST(anHttpAnswerAndNoMemory)
{
  COR_CHECK_INT(driverStart("{}"), BRIDGE_OK);

  int len = snprintf(big, sizeof(big), "dev@on|[0");
  while (len < 40 * 1024)
    len += snprintf(&big[len], sizeof(big) - len, ",1");
  snprintf(&big[len], sizeof(big) - len, "]");
  answerNoMemory(big, " completed - [0,1,1");

  memset(big, 'x', 40 * 1024);
  big[40 * 1024] = 0;
  answerNoMemory(big, " completed - \"xxxx");
  driver.close();
}



COR_TEST(pullAndNoMemory)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+poll://key/dev/on", "e1", "{\"value\":\"x\"}"), BRIDGE_OK);

  int n = 0;

  for (;; n++)
  {
    memoryFailsAt(n);
    int  status = testBrokerHttp("GET", "/iot/d", "k=key&i=dev&getCmd=1", NULL, NULL);
    bool failed = memoryBack();

    if (failed == false)
      break;

    COR_CHECK_INT(status, 500);
    COR_CHECK_STR(testBrokerSaid(), "");              // not given: it stays, for the next time the device asks

    if ((status != 500) || (n > 10))
      break;
  }

  COR_CHECK(n > 1);
  COR_CHECK_STR(testBrokerHttpBody, "dev@on|x");
  COR_CHECK_STR(testBrokerSaid(), "serviceUpdateIn iotaul e1 executing {\"delivered\":true} - -\n");
  driver.close();
}



COR_TEST(aCmdexeAndNoMemory)
{
  int len = snprintf(big, sizeof(big), "dev@on|[0");
  while (len < 40 * 1024)
    len += snprintf(&big[len], sizeof(big) - len, ",1");
  snprintf(&big[len], sizeof(big) - len, "]");

  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on", "e1", "{}"), BRIDGE_OK);

  int n = 0;

  for (;; n++)
  {
    memoryFailsAt(n);
    mqttMessage("/key/dev/cmdexe", big);

    if (memoryBack() == false)
      break;

    COR_CHECK_STR(testBrokerSaid(), "");              // lost, and logged so: the execution goes on waiting, with no wrong output

    if (n > 100)
      break;
  }

  COR_CHECK(n > 2);
  COR_CHECK(strstr(testBrokerSaid(), "serviceUpdateIn iotaul e1 completed - [0,1,1") != NULL);
  driver.close();
}



COR_TEST(whatADeviceIsSent)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);

  //
  // iotagent-ul's createCommandPayload: a scalar after a bar, an object as key=value fields
  //
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://k/d/c", "e1", "{\"value\":{\"id\":1,\"s\":\"x y\",\"l\":[1,\"a\"],\"o\":{\"n\":null}}}"), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://k/d/c", "e2", "{\"value\":[1,true]}"),                                  BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://k/d/c", "e3", "{\"value\":false,\"x\":1}"),                             BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://k/d/c", "e4", "{\"id\":\"urn:x\",\"a\":1,\"type\":\"T\",\"b\":\"y\"}"), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://k/d/c", "e5", NULL),                                                  BRIDGE_OK);
  COR_CHECK_STR(mqttSaid(), "publish /k/d/cmd d@c|id=1|s=x y|l=[1,\"a\"]|o={\"n\":null} 0 false\n"
                            "publish /k/d/cmd d@c|[1,true] 0 false\n"
                            "publish /k/d/cmd d@c|false 0 false\n"
                            "publish /k/d/cmd d@c|a=1|b=y 0 false\n"
                            "publish /k/d/cmd d@c 0 false\n");
  driver.close();
}



//
// answered - what an execution of the command 'c' is completed with when the device says this on cmdexe; "": nothing
//
static const char* answered(const char* payload)
{
  static char output[256];
  const char* start = "serviceUpdateIn iotaul e completed - ";

  testBrokerForget();
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://k/d/c", "e", "{}"), BRIDGE_OK);
  mqttMessage("/k/d/cmdexe", payload);

  if (strncmp(testBrokerSaid(), start, strlen(start)) != 0)
  {
    COR_CHECK_STR(testBrokerSaid(), "");
    mqttMessage("/k/d/cmdexe", "d@c");                // the execution still waits: ended here
    return "";
  }

  snprintf(output, sizeof(output), "%s", &testBrokerSaid()[strlen(start)]);
  output[strlen(output) - 3] = 0;                     // " -\n"
  return output;
}

COR_TEST(answersOnCmdexe)
{
  char payload[300];

  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);

  //
  // ulParser.result: the second field, JSON when it is JSON. The topic says the device, not the payload
  //
  COR_CHECK_STR(answered("d@c|on"),             "\"on\"");
  COR_CHECK_STR(answered("d@c|21.5"),           "21.5");
  COR_CHECK_STR(answered("d@c|{\"a\":1}"),      "{\"a\":1}");
  COR_CHECK_STR(answered("d@c|1 2"),            "\"1 2\"");
  COR_CHECK_STR(answered("d@c|a=1|b=2"),        "\"a=1\"");
  COR_CHECK_STR(answered("d@c|x@y"),            "\"x@y\"");
  COR_CHECK_STR(answered("other@c|on"),         "\"on\"");
  COR_CHECK_STR(answered("d@c@x|on"),           "\"on\"");
  COR_CHECK_STR(answered("@c|on"),              "\"on\"");
  COR_CHECK_STR(answered("d@c|"),               "\"\"");
  COR_CHECK_STR(answered("d@c"),                "-");

  COR_CHECK_STR(answered(""),                   "");
  COR_CHECK_STR(answered("on"),                 "");
  COR_CHECK_STR(answered("c|d@c"),              "");
  COR_CHECK_STR(answered("d@b|on"),             "");
  snprintf(payload, sizeof(payload), "d@c%0200d|on", 0);
  COR_CHECK_STR(answered(payload),              "");

  testBrokerForget();
  mqttMessageBytes("/k/d/cmdexe", NULL, 0);
  COR_CHECK_STR(testBrokerSaid(), "");
  driver.close();
}



//
// answeredAsMeasure - the same, in a measure: POST /iot/d
//
static const char* answeredAsMeasure(const char* payload, int status)
{
  static char output[256];
  const char* start = "serviceUpdateIn iotaul e completed - ";

  testBrokerForget();
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://k/d/c", "e", "{}"), BRIDGE_OK);
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/d", "k=k&i=d", NULL, payload), status);

  if (strncmp(testBrokerSaid(), start, strlen(start)) != 0)
  {
    mqttMessage("/k/d/cmdexe", "d@c");
    return "";
  }

  snprintf(output, sizeof(output), "%s", &testBrokerSaid()[strlen(start)]);
  output[strlen(output) - 3] = 0;
  return output;
}

COR_TEST(answersInAMeasure)
{
  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);         // and no DataChannel: a device may take commands and send no measures

  //
  // ulParser.command: one field without '=' as text, else key=value fields
  //
  COR_CHECK_STR(answeredAsMeasure("d@c|on", 200),              "\"on\"");
  COR_CHECK_STR(answeredAsMeasure("|d@c|on", 200),             "\"on\"");
  COR_CHECK_STR(answeredAsMeasure("d@c|21", 200),              "\"21\"");
  COR_CHECK_STR(answeredAsMeasure("d@c|", 200),                "\"\"");
  COR_CHECK_STR(answeredAsMeasure("d@c|a=1", 200),             "{\"a\":\"1\"}");
  COR_CHECK_STR(answeredAsMeasure("d@c|a=1|b=x y", 200),       "{\"a\":\"1\",\"b\":\"x y\"}");
  COR_CHECK_STR(answeredAsMeasure("d@c", 200),                 "{}");
  COR_CHECK_STR(answeredAsMeasure("d@c@x|on", 200),            "\"on\"");
  COR_CHECK_STR(answeredAsMeasure("d@c|on#t|21", 200),         "\"on\"");

  COR_CHECK_STR(answeredAsMeasure("d@c|on|off", 400),          "");
  COR_CHECK_STR(testBrokerHttpBody, "{\"name\":\"PARSE_ERROR\",\"message\":\"There was a syntax error in the Ultralight request: Parsing group:d@c|on|off\"}");
  COR_CHECK_STR(answeredAsMeasure("d@c|a=1=2#t|1", 400),       "");
  COR_CHECK_STR(testBrokerHttpBody, "{\"name\":\"PARSE_ERROR\",\"message\":\"There was a syntax error in the Ultralight request: Parsing group:d@c|a=1=2\"}");

  testBrokerForget();
  mqttMessageBytes("/k/d/attrs", "a\0@b|c", 6);       // a NUL before the '@'
  COR_CHECK_STR(testBrokerSaid(), "");
  driver.close();
}



COR_TEST(anAnswerInAMeasureAndNoMemory)
{
  char payload[8 * 1024];
  int  n   = 0;
  int  len = snprintf(payload, sizeof(payload), "d@c|a=1");

  while (len < (int) sizeof(payload) - 100)
    len += snprintf(&payload[len], sizeof(payload) - len, "|a=1");

  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://k/d/c", "e", "{}"), BRIDGE_OK);

  for (;; n++)
  {
    memoryFailsAt(n);
    int  status = testBrokerHttp("POST", "/iot/d", "k=k&i=d", NULL, payload);
    bool failed = memoryBack();

    if (strstr(testBrokerSaid(), "e completed - {\"a\":\"1\",") != NULL)
      break;                                          // answered: from here on only the reply can fail

    COR_CHECK(failed);
    COR_CHECK_INT(status, 500);

    if ((status != 500) || (n > 100))
      break;
  }

  COR_CHECK(n > 2);
  driver.close();
}



COR_TEST(whatAFailingHttpDeviceSays)
{
  COR_CHECK_INT(driverStart("{}"), BRIDGE_OK);
  httpStatus = 201;                                   // iotagent-ul takes 200 only
  httpBody   = "dev@on|21.5";
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host?cmd=on&device=dev", "e1", "{}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("\"status\":502,\"detail\":\"the device answered 201: 21.5\"}\n", 5000));
  httpBody   = "on fire";
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host?cmd=on&device=dev", "e2", "{}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("\"status\":502,\"detail\":\"the device answered 201: on fire\"}\n", 5000));
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host?cmd=on", "e3", "{}"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host?device=&cmd=on", "e3", "{}"), BRIDGE_BAD_INPUT);
  driver.close();
}



//
// noChunk - the allocator that a tree is built in gets no more than the buffer on the stack; anything else is there
//
static void* noChunk(size_t size)
{
  return (size == 16 * 1024) ? NULL : __real_malloc(size);
}

COR_TEST(anAnswerThatDoesNotFitOnTheStackAndNoMemory)
{
  int len = snprintf(big, sizeof(big), "dev@on|");

  memset(&big[len], 'x', 5000);
  big[len + 5000] = 0;
  httpBody = big;

  COR_CHECK_INT(driverStartAll(), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on", "e1", "{}"), BRIDGE_OK);

  mallocMock = noChunk;
  mqttMessage("/key/dev/cmdexe", big);
  mqttMessage("/key/dev/attrs", big);
  COR_CHECK_STR(testBrokerSaid(), "");                // lost, and logged so - never an execution completed with something else
  COR_CHECK_INT(driver.serviceExecute("iota-ul+http://host/x?device=dev&cmd=on", "e2", "{}"), BRIDGE_OK);
  COR_CHECK(testBrokerAwait("serviceUpdateIn iotaul e2 failed - - {", 5000));
  COR_CHECK(strstr(testBrokerSaid(), "\"title\":\"Out Of Memory\"") != NULL);
  mallocMock = NULL;

  driver.close();
}
