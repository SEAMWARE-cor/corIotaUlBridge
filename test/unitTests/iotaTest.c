//
// FILE            iotaTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#include <pthread.h>                                  // pthread_mutex_*, pthread_cond_*
#include <stdarg.h>                                   // va_list
#include <stdio.h>                                    // snprintf, fopen, fprintf, remove
#include <string.h>                                   // memset, strlen, strstr
#include <time.h>                                     // nanosleep
#include <unistd.h>                                   // getpid

#include "corRest/corRestClient.h"                    // CorRestClientRequest, CorRestClientResponse

#include "iotaTest.h"                                 // Own interface

extern void bridgeRegister(BridgeDriver* driverP);

BridgeDriver  driver;



// -----------------------------------------------------------------------------
//
// Lines - what a peer was asked, written down: from any thread
//
typedef struct Lines
{
  char  text[32 * 1024];
  int   len;
  char  copy[32 * 1024];
} Lines;

static pthread_mutex_t  mutex = PTHREAD_MUTEX_INITIALIZER;
static Lines            mqttLines;
static Lines            httpLines;

static void lineAdd(Lines* linesP, const char* format, ...)
{
  va_list args;

  pthread_mutex_lock(&mutex);
  va_start(args, format);
  linesP->len += vsnprintf(&linesP->text[linesP->len], sizeof(linesP->text) - linesP->len, format, args);
  va_end(args);
  if (linesP->len >= (int) sizeof(linesP->text))
    linesP->len = sizeof(linesP->text) - 1;
  pthread_mutex_unlock(&mutex);
}

static const char* linesCopy(Lines* linesP)
{
  pthread_mutex_lock(&mutex);
  memcpy(linesP->copy, linesP->text, linesP->len + 1);
  pthread_mutex_unlock(&mutex);
  return linesP->copy;
}



// -----------------------------------------------------------------------------
//
// driverStart -
//
int driverStart(const char* config)
{
  char path[64];

  snprintf(path, sizeof(path), "/tmp/iotaulTest-%d.json", (int) getpid());

  FILE* fP = fopen(path, "w");
  COR_CHECK(fP != NULL);
  fprintf(fP, "%s", config);
  fclose(fP);

  driver            = (BridgeDriver) { 0 };
  driver.abiVersion = BRIDGE_ABI_VERSION;
  bridgeRegister(&driver);

  int r = driver.init(path, &testBroker);

  remove(path);
  return r;
}

int driverStartAll(void)
{
  mqttPlay();

  int r = driverStart("{ \"iotaul\": { \"server\": { \"uri\": \"mqtt://mosquitto\" }, \"southbound\": { \"port\": 7896 } } }");

  mqttForget();
  testBrokerForget();
  return r;
}



// -----------------------------------------------------------------------------
//
// libmosquitto -
//
int               mqttAnswer               = MOSQ_ERR_SUCCESS;
void            (*mqttDuringPublish)(void) = NULL;
OnConnect         mqttOnConnect            = NULL;
OnConnect         mqttOnDisconnect         = NULL;
static OnMessage  mqttOnMessage            = NULL;

static int connectAsync(struct mosquitto* m, const char* host, int port, int keepalive)
{
  (void) m;
  (void) keepalive;
  lineAdd(&mqttLines, "connect %s %d\n", host, port);
  return mqttAnswer;
}

static int reconnectAsync(struct mosquitto* m)
{
  (void) m;
  lineAdd(&mqttLines, "reconnect\n");
  return __atomic_load_n(&mqttAnswer, __ATOMIC_SEQ_CST);
}

static int loopStart(struct mosquitto* m)
{
  (void) m;
  return MOSQ_ERR_SUCCESS;
}

static int subscribe(struct mosquitto* m, int* mid, const char* topic, int qos)
{
  (void) m;
  (void) mid;

  int state;                                          // called by onConnect: its thread is not to be cancelled in there

  pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &state);
  pthread_setcancelstate(state, NULL);
  COR_CHECK_INT(state, PTHREAD_CANCEL_DISABLE);

  lineAdd(&mqttLines, "subscribe %s %d\n", topic, qos);
  return MOSQ_ERR_SUCCESS;
}

static int publish(struct mosquitto* m, int* mid, const char* topic, int len, const void* payload, int qos, bool retain)
{
  (void) m;
  (void) mid;
  lineAdd(&mqttLines, "publish %s %.*s %d %s\n", topic, len, (const char*) payload, qos, (retain == true) ? "true" : "false");

  if (mqttDuringPublish != NULL)
    mqttDuringPublish();

  return mqttAnswer;
}

static void connectCallback(struct mosquitto* m, OnConnect onConnect)       { (void) m; mqttOnConnect    = onConnect;    }
static void disconnectCallback(struct mosquitto* m, OnConnect onDisconnect) { (void) m; mqttOnDisconnect = onDisconnect; }
static void messageCallback(struct mosquitto* m, OnMessage onMessage)       { (void) m; mqttOnMessage    = onMessage;    }

void mqttPlay(void)
{
  mosquitto_connect_asyncMock           = connectAsync;
  mosquitto_reconnect_asyncMock         = reconnectAsync;
  mosquitto_loop_startMock              = loopStart;
  mosquitto_subscribeMock               = subscribe;
  mosquitto_publishMock                 = publish;
  mosquitto_connect_callback_setMock    = connectCallback;
  mosquitto_disconnect_callback_setMock = disconnectCallback;
  mosquitto_message_callback_setMock    = messageCallback;
}

const char* mqttSaid(void)
{
  return linesCopy(&mqttLines);
}

void mqttForget(void)
{
  mqttLines.len     = 0;
  mqttLines.text[0] = 0;
}

void mqttMessageBytes(const char* topic, const void* payload, int len)
{
  struct mosquitto_message msg = { .topic = (char*) topic, .payload = (void*) payload, .payloadlen = len };

  mqttOnMessage(NULL, NULL, &msg);
}

void mqttMessage(const char* topic, const char* payload)
{
  mqttMessageBytes(topic, payload, strlen(payload));
}



// -----------------------------------------------------------------------------
//
// corRest's client -
//
int                    httpResult      = CORR_OK;
int                    httpStatus      = 200;
const char*            httpBody        = NULL;
const char*            httpErrorDetail = "";
static bool            httpHeld        = false;
static pthread_cond_t  httpCond        = PTHREAD_COND_INITIALIZER;

const char* httpSaid(void)
{
  return linesCopy(&httpLines);
}

void httpHold(bool hold)
{
  pthread_mutex_lock(&mutex);
  httpHeld = hold;
  pthread_cond_broadcast(&httpCond);
  pthread_mutex_unlock(&mutex);
}

static bool linesAwait(Lines* linesP, const char* text)
{
  struct timespec ms = { 0, 1000000 };

  for (int ix = 0; ix < 5000; ix++)
  {
    if (strstr(linesCopy(linesP), text) != NULL)
      return true;
    nanosleep(&ms, NULL);
  }

  return false;
}

bool httpAwait(const char* text)
{
  return linesAwait(&httpLines, text);
}

bool mqttAwait(const char* text)
{
  return linesAwait(&mqttLines, text);
}

void corRestClientRequestInit(CorRestClientRequest* req, CorRestVerb verb, const char* url, CorAlloc* allocP)
{
  (void) allocP;
  memset(req, 0, sizeof(*req));
  COR_CHECK_INT(verb, CorVerbPost);
  req->url = (char*) url;
}

void corRestClientRequestHeader(CorRestClientRequest* req, const char* name, const char* value)
{
  COR_CHECK_STR(name, "Content-Type");
  req->headers[0].value = (char*) value;
}

void corRestClientRequestBody(CorRestClientRequest* req, const char* body, int bodyLen)
{
  req->body    = (char*) body;
  req->bodyLen = bodyLen;
}

void corRestClientRequestTimeout(CorRestClientRequest* req, int connectMs, int requestMs)
{
  req->connectTimeoutMs = connectMs;
  req->requestTimeoutMs = requestMs;
}

int corRestClientSend(CorRestClientRequest* req, CorRestClientResponse* resp)
{
  lineAdd(&httpLines, "POST %s %s %.*s\n", req->url, req->headers[0].value, req->bodyLen, req->body);

  pthread_mutex_lock(&mutex);
  while (httpHeld == true)
    pthread_cond_wait(&httpCond, &mutex);
  pthread_mutex_unlock(&mutex);

  memset(resp, 0, sizeof(*resp));
  resp->statusCode = httpStatus;
  resp->body       = (char*) httpBody;
  resp->bodyLen    = (httpBody != NULL) ? strlen(httpBody) : 0;
  snprintf(resp->errorDetail, sizeof(resp->errorDetail), "%s", httpErrorDetail);
  return httpResult;
}

void corRestClientResponseCleanup(CorRestClientResponse* resp)
{
  (void) resp;
}

void corRestClientRequestCleanup(CorRestClientRequest* req)
{
  (void) req;
}



// -----------------------------------------------------------------------------
//
// memoryFailsAt -
//
static int memoryLeft = 0;

static bool memoryOut(void)
{
  return __atomic_fetch_sub(&memoryLeft, 1, __ATOMIC_SEQ_CST) <= 0;
}

static void* noMalloc(size_t size)              { return (memoryOut() == true) ? NULL : __real_malloc(size);     }
static void* noCalloc(size_t n, size_t size)    { return (memoryOut() == true) ? NULL : __real_calloc(n, size);  }
static void* noRealloc(void* p, size_t size)    { return (memoryOut() == true) ? NULL : __real_realloc(p, size); }
static char* noStrdup(const char* s)            { return (memoryOut() == true) ? NULL : __real_strdup(s);        }

void memoryFailsAt(int n)
{
  __atomic_store_n(&memoryLeft, n, __ATOMIC_SEQ_CST);
  mallocMock  = noMalloc;
  callocMock  = noCalloc;
  reallocMock = noRealloc;
  strdupMock  = noStrdup;
}

bool memoryBack(void)
{
  mallocMock  = NULL;
  callocMock  = NULL;
  reallocMock = NULL;
  strdupMock  = NULL;
  return __atomic_load_n(&memoryLeft, __ATOMIC_SEQ_CST) < 0;
}
