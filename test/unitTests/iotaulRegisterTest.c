//
// FILE            iotaulRegisterTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The seam: the plugin registered, configured, given channels and stopped as the broker does it
//
#include <stdio.h>                                    // FILE
#include <string.h>                                   // strncmp

#include "iotaTest.h"                                 // driver, driverStart, mqttPlay, testBroker*, *Mock

extern void bridgeRegister(BridgeDriver* driverP);



COR_TEST(registerFillsWhatTheBrokerHas)
{
  BridgeDriver old = { 0 };

  bridgeRegister(&old);                               // a broker from before the handshake
  COR_CHECK_STR(old.alias, "iotaul");
  COR_CHECK_INT(old.abiVersion, BRIDGE_ABI_VERSION);
  COR_CHECK(old.channelAdd != NULL);
  COR_CHECK(old.channelAddInfo == NULL);
  COR_CHECK(old.serviceExecute == NULL);
  COR_CHECK(old.channelTypedAdd == NULL);
  COR_CHECK(strncmp(old.versionInfo(), "iotaul 0.1.0 (libmosquitto ", 27) == 0);

  BridgeDriver eleven = { .abiVersion = 11 };
  bridgeRegister(&eleven);
  COR_CHECK(eleven.channelAddInfo != NULL);
  COR_CHECK_STR(eleven.serviceSchemes, "iota-ul+mqtt,iota-ul+http,iota-ul+https,iota-ul+poll");
  COR_CHECK(eleven.serviceExecute != NULL);
  COR_CHECK(eleven.serviceCancel != NULL);
  COR_CHECK(eleven.channelTypedAdd == NULL);

  BridgeDriver current = { .abiVersion = BRIDGE_ABI_VERSION };
  bridgeRegister(&current);
  COR_CHECK(current.channelTypedAdd != NULL);
}



COR_TEST(dataChannelsOnlyAndInboundOnly)
{
  COR_CHECK_INT(driverStart("{}"), BRIDGE_OK);

  COR_CHECK_INT(driver.channelTypedAdd("key/dev", BridgeChannelTypeDataChannel, BridgeChannelTopic, BridgeDirectionIn, NULL), BRIDGE_OK);
  COR_CHECK_INT(driver.channelDel("key/dev"), BRIDGE_OK);
  COR_CHECK_INT(driver.channelTypedAdd("key", BridgeChannelTypeDataChannel, BridgeChannelTopic, BridgeDirectionOut, NULL), BRIDGE_UNSUPPORTED);
  COR_CHECK_INT(driver.channelAddInfo("key", BridgeChannelTopic, BridgeDirectionBoth, NULL), BRIDGE_UNSUPPORTED);
  COR_CHECK_STR(testBrokerSaid(), "");

  COR_CHECK_INT(driver.channelTypedAdd("key", BridgeChannelTypeChannel, BridgeChannelTopic, BridgeDirectionIn, NULL), BRIDGE_UNSUPPORTED);
  COR_CHECK_STR(testBrokerSaid(), "channelStatusIn iotaul key 1 the iotaul bridge carries DataChannels only - a device's command is a Service Execution\n");
  COR_CHECK_INT(driver.channelDel("key"), BRIDGE_NOT_FOUND);

  COR_CHECK_INT(driver.publish("key", "1"), BRIDGE_UNSUPPORTED);    // nothing goes out on a DataChannel
  driver.close();
}



COR_TEST(whatTheConfigurationStarts)
{
  mqttPlay();

  COR_CHECK_INT(driver.init == NULL, true);
  COR_CHECK_INT(driverStart("{ \"other\": {} }"), BRIDGE_OK);
  driver.close();
  COR_CHECK_INT(driver.init(NULL, &testBroker), BRIDGE_OK);
  driver.close();
  COR_CHECK_INT(driverStart("{ \"iotaul\": { \"server\": {}, \"southbound\": {} } }"), BRIDGE_OK);
  driver.close();
  COR_CHECK_STR(mqttSaid(), "");
  COR_CHECK_STR(testBrokerSaid(), "");

  COR_CHECK_INT(driverStart("{ \"iotaul\": { \"server\": { \"uri\": \"mqtt://mosquitto\" }, \"southbound\": { \"port\": 7896 } } }"), BRIDGE_OK);
  driver.close();
  COR_CHECK_INT(driverStart("{ \"iotaul\": { \"server\": { \"uri\": \"mqtt://10.0.0.1:11883\" } } }"), BRIDGE_OK);
  driver.close();
  COR_CHECK_INT(driverStart("{ \"iotaul\": { \"server\": { \"uri\": \"mqtt://host/\" } } }"), BRIDGE_OK);
  driver.close();
  COR_CHECK_STR(mqttSaid(), "connect mosquitto 1883\nconnect 10.0.0.1 11883\nconnect host 1883\n");
  COR_CHECK_STR(testBrokerSaid(), "httpListen iotaul 7896\n");
}



COR_TEST(theMqttServerIsNotThereYet)
{
  #define LOCAL "{ \"iotaul\": { \"server\": { \"uri\": \"mqtt://localhost\" } } }"

  mqttPlay();

  mqttAnswer = MOSQ_ERR_ERRNO;
  COR_CHECK_INT(driverStart(LOCAL), BRIDGE_OK);       // the broker starts all the same
  COR_CHECK(mqttAwait("reconnect\n"));
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on", "e1", "{}"), BRIDGE_ERR);
  __atomic_store_n(&mqttAnswer, MOSQ_ERR_SUCCESS, __ATOMIC_SEQ_CST);
  COR_CHECK(mqttAwait("reconnect\npublish /key/dev/cmd dev@on 0 false\nreconnect\n"));
  driver.close();

  mqttAnswer = MOSQ_ERR_ERRNO;                        // closed while it is not there
  COR_CHECK_INT(driverStart(LOCAL), BRIDGE_OK);
  driver.close();
}



static size_t halfRead(void* buf, size_t size, size_t n, FILE* fP)
{
  (void) buf;
  (void) size;
  (void) fP;
  return n / 2;
}

static struct mosquitto* noClient(const char* id, bool clean, void* userdata)
{
  (void) id;
  (void) clean;
  (void) userdata;
  return NULL;
}

static int noLoop(struct mosquitto* m)
{
  (void) m;
  return MOSQ_ERR_NOT_SUPPORTED;
}

static int noThread(pthread_t* tidP, const pthread_attr_t* attrP, void* (*func)(void*), void* arg)
{
  (void) tidP;
  (void) attrP;
  (void) func;
  (void) arg;
  return 11;
}

COR_TEST(aConfigurationThatCannotBeUsed)
{
  #define SERVER(uri) "{ \"iotaul\": { \"server\": { \"uri\": " uri " } } }"
  #define PORT(port)  "{ \"iotaul\": { \"southbound\": { \"port\": " port " } } }"

  mqttPlay();

  COR_CHECK_INT(driverStart(SERVER("\"mqtts://host\"")),  BRIDGE_ERR);
  COR_CHECK_INT(driverStart(SERVER("\"mqtt://\"")),       BRIDGE_ERR);
  COR_CHECK_INT(driverStart(SERVER("\"mqtt://:1883\"")),  BRIDGE_ERR);
  COR_CHECK_INT(driverStart(SERVER("12")),                BRIDGE_ERR);
  COR_CHECK_INT(driverStart(PORT("0")),                   BRIDGE_ERR);
  COR_CHECK_INT(driverStart(PORT("65536")),               BRIDGE_ERR);
  COR_CHECK_INT(driverStart(PORT("\"7896\"")),            BRIDGE_ERR);
  COR_CHECK_INT(driver.init("/no/such/file", &testBroker), BRIDGE_ERR);
  COR_CHECK_STR(mqttSaid(), "");

  freadMock = halfRead;                               // a file that cannot be read is not an empty configuration
  COR_CHECK_INT(driverStart(PORT("7896")), BRIDGE_ERR);
  freadMock = NULL;
  memoryFailsAt(0);
  COR_CHECK_INT(driver.init("/proc/self/maps", &testBroker), BRIDGE_ERR);
  memoryBack();

  mosquitto_newMock = noClient;
  COR_CHECK_INT(driverStart(SERVER("\"mqtt://host\"")), BRIDGE_ERR);
  mosquitto_newMock = NULL;

  mosquitto_loop_startMock = noLoop;
  COR_CHECK_INT(driverStart(SERVER("\"mqtt://host\"")), BRIDGE_ERR);

  mqttPlay();

  pthread_createMock = noThread;
  COR_CHECK_INT(driverStart(SERVER("\"mqtt://host\"")), BRIDGE_ERR);
  mqttAnswer = MOSQ_ERR_ERRNO;                        // ... nor the one that would go on trying to connect
  COR_CHECK_INT(driverStart(SERVER("\"mqtt://host\"")), BRIDGE_ERR);
  mqttAnswer = MOSQ_ERR_INVAL;
  COR_CHECK_INT(driverStart(SERVER("\"mqtt://host\"")), BRIDGE_ERR);
  mqttAnswer = MOSQ_ERR_SUCCESS;
  pthread_createMock = NULL;

  //
  // The southbound port: the broker cannot listen on it, or cannot listen at all (ABI 15)
  //
  testBrokerAnswer = BRIDGE_ERR;
  COR_CHECK_INT(driverStart("{ \"iotaul\": { \"server\": { \"uri\": \"mqtt://host\" }, \"southbound\": { \"port\": 7896 } } }"), BRIDGE_ERR);
  testBrokerAnswer = BRIDGE_OK;
  COR_CHECK_STR(testBrokerSaid(), "httpListen iotaul 7896\n");
  testBroker.abiVersion = 15;
  COR_CHECK_INT(driverStart(PORT("7896")), BRIDGE_ERR);
  testBroker.abiVersion = BRIDGE_ABI_VERSION;

  //
  // Nothing of a start that failed is left: with no port, a pull command has nobody to ask for it
  //
  COR_CHECK_INT(driverStart("{}"), BRIDGE_OK);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+mqtt://key/dev/on", "e1", "{}"), BRIDGE_ERR);
  COR_CHECK_INT(driver.serviceExecute("iota-ul+poll://key/dev/on", "e1", "{}"), BRIDGE_ERR);
  driver.close();
}
