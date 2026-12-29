#ifndef TEST_IOTATEST_H_
#define TEST_IOTATEST_H_

//
// FILE            iotaTest.h
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// What the unit tests share: the plugin registered and started as the broker does it, and the devices' side of its three
// transports - the MQTT server (libmosquitto's functions, mocked), a device that is an HTTP server (corRest's client, played
// here: no corRest in the test program) and the southbound port (bridgeTestBroker's testBrokerHttp)
//
#include <stdbool.h>                                  // bool

#include "corBase/corUnitTest.h"                      // COR_TEST, COR_CHECK*
#include "corBridge/BridgeDriver.h"                   // BridgeDriver
#include "corBridge/bridgeTestBroker.h"               // testBroker*

#include "mocks.h"                                    // *Mock, OnConnect, OnMessage

extern BridgeDriver  driver;                          // the plugin's, once driverStart is called

//
// driverStart - bridgeRegister, and init with a file that holds the configuration; driverStartAll: MQTT and the southbound port
//
extern int           driverStart(const char* config);
extern int           driverStartAll(void);

//
// MQTT: what libmosquitto was asked, a line each - "connect <host> <port>", "reconnect", "subscribe <topic>",
// "publish <topic> <payload> <qos> <retain>" - and the callbacks it was given
//
extern void          mqttPlay(void);
extern const char*   mqttSaid(void);
extern void          mqttForget(void);
extern bool          mqttAwait(const char* text);     // until it was asked this
extern int           mqttAnswer;                      // what connect, reconnect and publish answer: MOSQ_ERR_SUCCESS until a test says otherwise
extern void        (*mqttDuringPublish)(void);        // called inside a publish, before it answers; NULL: nothing
extern OnConnect     mqttOnConnect;
extern OnConnect     mqttOnDisconnect;
extern void          mqttMessage(const char* topic, const char* payload);
extern void          mqttMessageBytes(const char* topic, const void* payload, int len);

//
// The device that is an HTTP server: what it answers, and what it was sent - "POST <url> <content type> <body>", a line each
//
extern int           httpResult;                      // corRestClientSend's: CORR_OK
extern int           httpStatus;
extern const char*   httpBody;
extern const char*   httpErrorDetail;
extern const char*   httpSaid(void);
extern void          httpHold(bool hold);             // the device answers nothing until it is let go
extern bool          httpAwait(const char* text);     // until the device was sent this

//
// No memory: the n:th allocation from now on fails, and every one after it (n 0: the first); memoryBack: none fails any more -
// true if one did
//
extern void          memoryFailsAt(int n);
extern bool          memoryBack(void);

#endif  // TEST_IOTATEST_H_
