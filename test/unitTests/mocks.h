#ifndef TEST_MOCKS_H_
#define TEST_MOCKS_H_

//
// FILE            mocks.h
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The functions that a unit test can replace (corBase corUnitTest.h, COR_MOCK) - one line each, the makefile reads them: the
// system's, and libmosquitto's - its callbacks are caught, and called by the test as libmosquitto calls them
//
#include <pthread.h>                                  // pthread_t
#include <stdio.h>                                    // FILE
#include <stdlib.h>                                   // size_t

#include <mosquitto.h>                                // struct mosquitto

#include "corBase/corUnitTest.h"                      // COR_MOCK

typedef void (*OnConnect)(struct mosquitto* m, void* userdata, int rc);
typedef void (*OnMessage)(struct mosquitto* m, void* userdata, const struct mosquitto_message* msgP);

COR_MOCK(void*, malloc, (size_t size), (size))
COR_MOCK(void*, calloc, (size_t n, size_t size), (n, size))
COR_MOCK(void*, realloc, (void* p, size_t size), (p, size))
COR_MOCK(char*, strdup, (const char* s), (s))
COR_MOCK(size_t, fread, (void* buf, size_t size, size_t n, FILE* fP), (buf, size, n, fP))
COR_MOCK(int, pthread_create, (pthread_t* tidP, const pthread_attr_t* attrP, void* (*func)(void*), void* arg), (tidP, attrP, func, arg))
COR_MOCK(int, pthread_join, (pthread_t tid, void** resultPP), (tid, resultPP))

COR_MOCK(struct mosquitto*, mosquitto_new, (const char* id, bool clean, void* userdata), (id, clean, userdata))
COR_MOCK(int, mosquitto_connect_async, (struct mosquitto* m, const char* host, int port, int keepalive), (m, host, port, keepalive))
COR_MOCK(int, mosquitto_reconnect_async, (struct mosquitto* m), (m))
COR_MOCK(int, mosquitto_loop_start, (struct mosquitto* m), (m))
COR_MOCK(int, mosquitto_subscribe, (struct mosquitto* m, int* mid, const char* topic, int qos), (m, mid, topic, qos))
COR_MOCK(int, mosquitto_publish, (struct mosquitto* m, int* mid, const char* topic, int len, const void* payload, int qos, bool retain), (m, mid, topic, len, payload, qos, retain))
COR_MOCK(void, mosquitto_connect_callback_set, (struct mosquitto* m, OnConnect onConnect), (m, onConnect))
COR_MOCK(void, mosquitto_disconnect_callback_set, (struct mosquitto* m, OnConnect onDisconnect), (m, onDisconnect))
COR_MOCK(void, mosquitto_message_callback_set, (struct mosquitto* m, OnMessage onMessage), (m, onMessage))

#endif  // TEST_MOCKS_H_
