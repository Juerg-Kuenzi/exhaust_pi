// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Juerg Kuenzi

// Motorsignal vom Tracker: N2K-Nutzdaten, PGN 127501, Schonfrist.
// Bauen und ausführen:
//   g++ -std=c++14 -Isrc tests/test_engine.cpp src/engine_signal.cpp src/exhaust_logic.cpp -o test_engine && ./test_engine

#include <cstdio>
#include <vector>

#include "engine_signal.h"
#include "exhaust_logic.h"

static int failures = 0;
#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) {                                                     \
      std::printf("FEHLER Zeile %d: %s\n", __LINE__, #c);           \
      ++failures;                                                   \
    }                                                               \
  } while (0)

// Nutzdaten wie von GetN2000Payload, Typ 0x93 mit Quelle und Zeit.
// Inhalt: die Zeile des Trackers "12:34:56.789 R 0DF20DE6 00 FD FF FF FF FF FF FF"
static std::vector<uint8_t> Payload93(uint8_t source, std::vector<uint8_t> data) {
  std::vector<uint8_t> v = {0x93, 0, 3, 0x0D, 0xF2, 0x01, 0xFF, source, 1, 2, 3, 4,
                            static_cast<uint8_t>(data.size())};
  v.insert(v.end(), data.begin(), data.end());
  v.push_back(0x55);  // Prüfbyte
  v[1] = static_cast<uint8_t>(v.size() - 3);
  return v;
}

static void TestDecode() {
  N2kMessage m;
  auto v = Payload93(230, {0x00, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF});
  CHECK(DecodeN2kPayload(v, m) && m.pgn == kPgnBinarySwitchBank && m.source == 230 && m.length == 8);
  uint8_t val = 9;
  CHECK(DecodeSwitchBank(m.data, m.length, kEngineBank, kEngineChannel, val) && val == 1);
  CHECK(!DecodeSwitchBank(m.data, m.length, 1, kEngineChannel, val));  // andere Bank
  CHECK(DecodeSwitchBank(m.data, m.length, 0, 2, val) && val == 3);
  CHECK(!DecodeSwitchBank(m.data, m.length, 0, 0, val) && !DecodeSwitchBank(m.data, m.length, 0, 29, val));

  // Aufbau ohne Quelle und Zeit (Typ ungleich 0x93)
  std::vector<uint8_t> w = {0x94, 0, 3, 0x0D, 0xF2, 0x01, 0xFF, 8, 0x00, 0xFC, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0};
  CHECK(DecodeN2kPayload(w, m) && m.pgn == 127501 && m.source == 255 && m.length == 8);
  CHECK(DecodeSwitchBank(m.data, m.length, 0, 1, val) && val == 0);

  // zu kurz oder Datenlänge zu gross
  std::vector<uint8_t> kurz = {0x93, 0, 3, 0x0D, 0xF2};
  CHECK(!DecodeN2kPayload(kurz, m));
  auto lang = Payload93(230, {0x00, 0xFD});
  lang[12] = 20;
  CHECK(!DecodeN2kPayload(lang, m));

  const uint8_t d[8] = {0x07, 0xE4, 0xF1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};  // 0,1,2,3, dann 1,0
  CHECK(DecodeSwitchBank(d, 8, 7, 1, val) && val == 0);
  CHECK(DecodeSwitchBank(d, 8, 7, 3, val) && val == 2);
  CHECK(DecodeSwitchBank(d, 8, 7, 5, val) && val == 1);
  CHECK(DecodeSwitchBank(d, 8, 7, 6, val) && val == 0);
}

static void TestSignal() {
  EngineSignal s;
  CHECK(s.State(0) == EngineState::Unknown && s.Reason(0) == EngineReason::NoMessage);
  s.OnValue(1, 1000);
  CHECK(s.State(1000) == EngineState::Running && s.Reason(6999) == EngineReason::Ok);
  CHECK(s.State(7000) == EngineState::Unknown && s.Reason(7000) == EngineReason::Stale);
  s.OnValue(0, 8000);
  CHECK(s.State(8000) == EngineState::Off);
  s.OnValue(2, 9000);
  CHECK(s.State(9000) == EngineState::Unknown && s.Reason(9000) == EngineReason::CerboError);
  s.OnValue(3, 9500);
  CHECK(s.Reason(9500) == EngineReason::CerboUnavailable);
}

// Ablauf mit Alarmlogik: Werte alle 2 s, Vorwarnung 50 °C, Alarm 60 °C
struct Sim {
  ExhaustLogic logic;
  EngineGate gate;
  bool warned = false, alarmed = false;
  void Step(double temp, uint32_t ms, EngineState s) {
    gate.SetEnabled(true, ms);
    gate.OnState(s, ms);
    gate.OnReading(temp);
    auto ev = logic.AddSample(ms / 1000.0, temp, gate.MonitorAllowed(temp, ms));
    warned |= ev.warnRaised;
    alarmed |= ev.alarmRaised;
  }
};

static void TestGate() {
  // Ohne Motorsignal: Nachheizen nach dem Abstellen löst Alarm aus (bisheriges Verhalten)
  {
    ExhaustLogic l;
    bool a = false;
    for (int i = 0; i < 300; ++i) a |= l.AddSample(i * 2, 42 + i * 0.1).alarmRaised;  // bis 72 °C
    CHECK(a);
  }
  // Motor aus: Nachheizen auf 64 °C ohne Vorwarnung und Alarm
  {
    Sim s;
    for (uint32_t t = 0; t < 600000; t += 2000) s.Step(42 + t / 600000.0 * 22, t, EngineState::Off);
    CHECK(!s.warned && !s.alarmed && s.logic.GetLevel() == Level::Normal);
  }
  // Warmstart von 64 °C: Temperatur fällt auf 42 °C, Schonfrist, kein Alarm
  {
    Sim s;
    s.Step(64, 0, EngineState::Off);
    for (uint32_t t = 2000; t < 1200000; t += 2000) {
      double v = t < 120000 ? 64 - t / 120000.0 * 22 : 42;
      s.Step(v, t, EngineState::Running);
    }
    CHECK(!s.warned && !s.alarmed);
  }
  // Impeller defekt beim Start: von 30 °C steigt es schnell -> Alarm trotz Schonfrist
  {
    Sim s;
    s.Step(30, 0, EngineState::Off);
    for (uint32_t t = 2000; t < 300000; t += 2000) s.Step(30 + t / 60000.0 * 20, t, EngineState::Running);
    CHECK(s.alarmed);
  }
  // Motor wird abgestellt, während ein Alarm läuft: Alarm endet
  {
    Sim s;
    for (uint32_t t = 0; t < 20000; t += 2000) s.Step(70, t, EngineState::Running);  // ohne Start: keine Schonfrist
    CHECK(s.alarmed && s.logic.GetLevel() == Level::Alarm);
    s.Step(70, 20000, EngineState::Off);
    CHECK(s.logic.GetLevel() == Level::Normal);
  }
  // Startüberbrückung: Motorsignal ein, noch keine Meldung -> 60 s keine Überwachung
  {
    Sim s;
    s.Step(64, 0, EngineState::Unknown);
    CHECK(!s.warned && !s.alarmed && s.gate.InStartupHold(0));
    for (uint32_t t = 2000; t <= 62000; t += 2000) s.Step(64, t, EngineState::Unknown);
    CHECK(s.alarmed);  // nach 60 s wie ohne Motorsignal
  }
}

int main() {
  TestDecode();
  TestSignal();
  TestGate();
  if (failures) {
    std::printf("%d Fehler\n", failures);
    return 1;
  }
  std::printf("Motorsignal: alle Tests OK\n");
  return 0;
}
