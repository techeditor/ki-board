/**
 * ota_manager.cpp - OTA firmware update via CDC/GATT
 *
 * Protocol:
 * 1. Companion sends: {"type":"ota_begin","size":<total_bytes>}
 *    Board replies:    {"type":"ota_begin_ack","ok":true}
 * 2. Companion sends: {"type":"ota_data","offset":<n>,"data":"<base64>"}
 *    Board writes chunk to OTA partition, replies: {"type":"ota_data_ack","offset":<n>,"ok":true}
 * 3. Companion sends: {"type":"ota_end"}
 *    Board validates, sets boot partition, replies: {"type":"ota_end_ack","ok":true}
 *    Board reboots.
 *
 * Chunk size should be <= 1024 bytes (base64 encoded ~ 1368 chars).
 */

#include "ota_manager.h"
#include <Update.h>
#include <ArduinoJson.h>
#include <mbedtls/base64.h>

static bool s_active = false;
static uint8_t s_progress = 0;
static size_t s_totalSize = 0;
static size_t s_written = 0;
static const char* s_phase = "idle";

bool otaHandleCommand(const JsonDocument& doc, Print& output) {
  const char* type = doc["type"] | "";

  // ota_begin: start update
  if (strcmp(type, "ota_begin") == 0) {
    s_totalSize = doc["size"] | 0;
    if (s_totalSize == 0) {
      output.println("{\"type\":\"ota_begin_ack\",\"ok\":false,\"reason\":\"size required\"}");
      return true;
    }

    if (!Update.begin(s_totalSize, U_FLASH)) {
      char resp[128];
      snprintf(resp, sizeof(resp),
        "{\"type\":\"ota_begin_ack\",\"ok\":false,\"reason\":\"begin failed: %s\"}",
        Update.errorString());
      output.println(resp);
      return true;
    }

    s_active = true;
    s_written = 0;
    s_progress = 0;
    s_phase = "receiving";
    output.println("{\"type\":\"ota_begin_ack\",\"ok\":true}");
    Serial.printf("[OTA] Begin, size=%u bytes\n", s_totalSize);
    return true;
  }

  // ota_data: receive a chunk
  if (strcmp(type, "ota_data") == 0) {
    if (!s_active) {
      output.println("{\"type\":\"ota_data_ack\",\"ok\":false,\"reason\":\"not active\"}");
      return true;
    }

    const char* b64data = doc["data"] | "";
    size_t offset = doc["offset"] | 0;

    // Decode base64 using mbedtls
    size_t b64len = strlen(b64data);
    size_t outLen = 0;
    // First pass: get required output length
    mbedtls_base64_decode(nullptr, 0, &outLen, (const uint8_t*)b64data, b64len);
    if (outLen == 0) {
      output.println("{\"type\":\"ota_data_ack\",\"ok\":false,\"reason\":\"decode failed\"}");
      return true;
    }
    uint8_t* buf = (uint8_t*)malloc(outLen);
    if (!buf) {
      output.println("{\"type\":\"ota_data_ack\",\"ok\":false,\"reason\":\"alloc failed\"}");
      return true;
    }
    size_t len = 0;
    int ret = mbedtls_base64_decode(buf, outLen, &len, (const uint8_t*)b64data, b64len);
    if (ret != 0 || len == 0) {
      free(buf);
      output.println("{\"type\":\"ota_data_ack\",\"ok\":false,\"reason\":\"decode failed\"}");
      return true;
    }

    size_t written = Update.write(buf, len);
    free(buf);
    if (written != len) {
      char resp[128];
      snprintf(resp, sizeof(resp),
        "{\"type\":\"ota_data_ack\",\"ok\":false,\"reason\":\"write failed: %s\"}",
        Update.errorString());
      output.println(resp);
      s_active = false;
      s_phase = "error";
      Update.abort();
      return true;
    }

    s_written += len;
    s_progress = (s_totalSize > 0) ? (uint8_t)((s_written * 100) / s_totalSize) : 0;

    char resp[64];
    snprintf(resp, sizeof(resp),
      "{\"type\":\"ota_data_ack\",\"offset\":%u,\"ok\":true}", (unsigned)offset);
    output.println(resp);
    return true;
  }

  // ota_end: finalize and reboot
  if (strcmp(type, "ota_end") == 0) {
    if (!s_active) {
      output.println("{\"type\":\"ota_end_ack\",\"ok\":false,\"reason\":\"not active\"}");
      return true;
    }

    if (!Update.end(true)) {
      char resp[128];
      snprintf(resp, sizeof(resp),
        "{\"type\":\"ota_end_ack\",\"ok\":false,\"reason\":\"%s\"}",
        Update.errorString());
      output.println(resp);
      s_active = false;
      s_phase = "error";
      return true;
    }

    s_progress = 100;
    s_phase = "rebooting";
    output.println("{\"type\":\"ota_end_ack\",\"ok\":true}");
    Serial.println("[OTA] Update complete, rebooting in 1s...");
    delay(1000);
    ESP.restart();
    return true;  // won't reach here
  }

  // ota_abort: cancel in-progress update
  if (strcmp(type, "ota_abort") == 0) {
    if (s_active) {
      Update.abort();
      s_active = false;
      s_phase = "idle";
      s_progress = 0;
      Serial.println("[OTA] Aborted");
    }
    output.println("{\"type\":\"ota_abort_ack\",\"ok\":true}");
    return true;
  }

  return false;  // not an OTA command
}

bool otaIsActive() {
  return s_active;
}

uint8_t otaProgressPercent() {
  return s_progress;
}

const char* otaPhase() {
  return s_phase;
}

void otaLoop() {
  // Currently no async work needed — OTA is driven by incoming commands.
  // Future: could add a watchdog timeout if no data received for N seconds.
}
