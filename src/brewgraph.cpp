/*
MIT License

Copyright (c) 2026 Magnus

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
 */
#include <brewgraph.hpp>

#include <ctime>

#include <kegconfig.hpp>
#include <log.hpp>

constexpr auto BREWGRAPH_API = "/ingest/kegmon";
constexpr auto BREWGRAPH_BEER_API = "/ingest/kegmon/beer";

namespace {
constexpr time_t MIN_VALID_EVENT_TIME = 1700000000;
uint32_t fallbackBootNonce() {
  static const uint32_t nonce = static_cast<uint32_t>(random(1, 0x7fffffffL));
  return nonce;
}
}  // namespace

String BrewGraph::getApiUrl(const char* path) const {
  String url = myConfig.getBrewGraphUrl();
  while (url.endsWith("/")) url.remove(url.length() - 1);
  return url + path;
}

void BrewGraph::sendPourInformation(UnitIndex idx, float pourVol,
                                    float kegVol, uint32_t eventTimeMs,
                                    float temperature) {
  const uint8_t kegIdx = static_cast<uint8_t>(idx);
  if (strlen(myConfig.getBrewGraphUrl()) == 0 ||
      strlen(myConfig.getBrewGraphToken(kegIdx)) == 0)
    return;

  JsonDocument doc;
  doc["token"] = myConfig.getBrewGraphToken(kegIdx);
  if (!isnan(pourVol)) doc["pour"] = pourVol;
  if (!isnan(kegVol)) doc["volume"] = kegVol;
  const float maxVolume = myConfig.getKegVolume(idx);
  if (!isnan(maxVolume)) doc["maxVolume"] = maxVolume;
  const float glassSize = myConfig.getGlassVolume(idx);
  if (!isnan(glassSize)) doc["glassSize"] = glassSize;
  if (!isnan(temperature)) doc["temperature"] = temperature;
  char eventId[48];
  const time_t now = time(nullptr);
  if (now >= MIN_VALID_EVENT_TIME) {
    snprintf(eventId, sizeof(eventId), "keg-%u-%llu-%lu", kegIdx + 1,
             static_cast<unsigned long long>(now),
             static_cast<unsigned long>(eventTimeMs));
  } else {
    snprintf(eventId, sizeof(eventId), "keg-%u-%lu-%lu", kegIdx + 1,
             static_cast<unsigned long>(fallbackBootNonce()),
             static_cast<unsigned long>(eventTimeMs));
  }
  doc["eventId"] = eventId;

  String out;
  out.reserve(120);
  serializeJson(doc, out);

  String logPayload;
  serializeJson(doc, logPayload);
  Log.notice(F("BGRF: Pour payload for keg %d: %s" CR), kegIdx + 1,
             logPayload.c_str());

  Log.notice(F("BGRF: Sending pour information for keg %d." CR), kegIdx + 1);
  const String response = _push->sendHttpPost(
      out, getApiUrl(BREWGRAPH_API).c_str(), "Content-Type: application/json",
      "");
  updateStatus(response);
  Log.info(F("BGRF: Response code %d." CR), _lastHttpError);
}

void BrewGraph::sendKegInformation(UnitIndex idx, float kegVol,
                                   float temperature) {
  const uint8_t kegIdx = static_cast<uint8_t>(idx);
  if (strlen(myConfig.getBrewGraphUrl()) == 0 ||
      strlen(myConfig.getBrewGraphToken(kegIdx)) == 0)
    return;

  JsonDocument doc;
  doc["token"] = myConfig.getBrewGraphToken(kegIdx);
  if (!isnan(kegVol)) doc["volume"] = kegVol;
  const float maxVolume = myConfig.getKegVolume(idx);
  if (!isnan(maxVolume)) doc["maxVolume"] = maxVolume;
  if (!isnan(temperature)) doc["temperature"] = temperature;

  String out;
  out.reserve(100);
  serializeJson(doc, out);

  String logPayload;
  serializeJson(doc, logPayload);
  Log.notice(F("BGRF: Level payload for keg %d: %s" CR), kegIdx + 1,
             logPayload.c_str());

  Log.notice(F("BGRF: Sending level information for keg %d." CR), kegIdx + 1);
  const String response = _push->sendHttpPost(
      out, getApiUrl(BREWGRAPH_API).c_str(), "Content-Type: application/json",
      "");
  updateStatus(response);
  Log.info(F("BGRF: Response code %d." CR), _lastHttpError);
}

bool BrewGraph::getBeerInformation(JsonObject& obj, UnitIndex idx) {
  const uint8_t kegIdx = static_cast<uint8_t>(idx);
  if (strlen(myConfig.getBrewGraphUrl()) == 0 ||
      strlen(myConfig.getBrewGraphToken(kegIdx)) == 0)
    return false;

  JsonDocument request;
  request["token"] = myConfig.getBrewGraphToken(kegIdx);

  String payload;
  payload.reserve(80);
  serializeJson(request, payload);

  String logPayload;
  serializeJson(request, logPayload);
  Log.notice(F("BGRF: Beer request payload for keg %d: %s" CR), kegIdx + 1,
             logPayload.c_str());

  Log.notice(F("BGRF: Requesting beer information for keg %d." CR),
             kegIdx + 1);
  const String response = _push->sendHttpPost(
      payload, getApiUrl(BREWGRAPH_BEER_API).c_str(),
      "Content-Type: application/json", "");
  if (!_push->wasLastSuccessful()) return false;

  JsonDocument beer;
  if (deserializeJson(beer, response) || beer["name"].isNull()) return false;

  obj["name"] = beer["name"];
  obj["abv"] = beer["abv"];
  obj["ibu"] = beer["ibu"];
  obj["ebc"] = beer["ebc"];
  return true;
}

void BrewGraph::updateStatus(const String& response) {
  _lastTimestamp = millis();
  _lastStatus = _push->wasLastSuccessful();
  _lastHttpError = _push->getLastResponseCode();
  _lastResponse = response.substring(0, 160);
  _hasRun = true;
}

// EOF
