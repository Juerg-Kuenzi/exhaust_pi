// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Juerg Kuenzi

#pragma once
// Motorsignal vom Ismé Tracker (Cerbo-Gateway) – ohne wxWidgets, testbar.
//
// Der Tracker fragt den Digitaleingang "Motor" des Cerbo GX ab und sendet den
// Zustand als NMEA-2000-Meldung PGN 127501 (Binary Switch Bank Status) im
// YD-RAW-Format per UDP, Port 1459: sofort bei einer Änderung, sonst alle 2 s.
// Bank 0, Kanal 1 = Motor. Kanalwert 0 = aus, 1 = läuft, 2 = Fehler (Eingang
// im Cerbo fehlt oder Typ passt nicht), 3 = nicht verfügbar (Cerbo nicht
// erreichbar). In OpenCPN: Verbindung Netzwerk, UDP, Port 1459, Protokoll
// NMEA 2000.
//
// Gleiche Logik wie im Wio-Display (Isme-Display-Wio, core.h):
//   unbekannt (aus, keine Meldung): Überwachung wie bisher
//   Motor aus: keine Vorwarnung, kein Alarm (ein nasser Auspuff heizt sich nach
//     dem Abstellen auf die Motorraumtemperatur auf, ~64 °C)
//   nach dem Start: Schonfrist kGraceMs. Überwacht wird nur, wenn die
//     Temperatur über den Wert beim Start + kGraceRise steigt (ein Warmstart
//     fällt von ~64 °C, ein Impellerausfall steigt)
//   danach: Überwachung wie bisher

#include <cstddef>
#include <cstdint>
#include <vector>

const uint32_t kPgnBinarySwitchBank = 127501;
const uint8_t kEngineBank = 0;
const uint8_t kEngineChannel = 1;

// Nutzdaten einer N2K-Meldung, wie OpenCPN sie Plugins übergibt
// (GetN2000Payload, Actisense-Aufbau: Typ, Länge, Priorität, PGN (3 Byte),
// Ziel, [Quelle, Zeit (4 Byte), wenn Typ 0x93], Datenlänge, Daten, Prüfbyte).
struct N2kMessage {
  uint32_t pgn = 0;
  uint8_t source = 255;
  uint8_t length = 0;
  const uint8_t* data = nullptr;
};
bool DecodeN2kPayload(const std::vector<uint8_t>& v, N2kMessage& out);

// Kanal 1-28 einer Bank aus PGN 127501. false bei anderer Bank.
bool DecodeSwitchBank(const uint8_t* data, size_t len, uint8_t bank, uint8_t channel,
                      uint8_t& value);

enum class EngineState { Unknown, Off, Running };
enum class EngineReason { Ok, NoMessage, Stale, CerboError, CerboUnavailable };

// Letzte Meldung des Trackers. Kanalwert 2 oder 3 und 6 s ohne Meldung
// gelten als unbekannt.
class EngineSignal {
public:
  static const uint32_t kStaleMs = 6000;
  void OnValue(uint8_t value, uint32_t nowMs);
  EngineState State(uint32_t nowMs) const;
  EngineReason Reason(uint32_t nowMs) const;
  uint32_t SecondsSinceData(uint32_t nowMs) const { return (nowMs - m_at) / 1000; }

private:
  bool m_has = false;
  uint8_t m_value = 3;
  uint32_t m_at = 0;
};

class EngineGate {
public:
  static const uint32_t kGraceMs = 10UL * 60 * 1000;
  static constexpr double kGraceRise = 2.0;
  // Nach dem Einschalten (Start von OpenCPN oder Motorsignal neu gewählt): bis
  // eine erste Meldung kommt, höchstens so lange keine Überwachung. Sonst löst
  // ein noch heisser Auspuff bei stehendem Motor gleich Alarm aus.
  static const uint32_t kStartupHoldMs = 60000;

  void SetEnabled(bool enabled, uint32_t nowMs);  // regelmässig aufrufen
  void OnState(EngineState s, uint32_t nowMs);
  void OnReading(double celsius);                 // jede Abgastemperatur
  EngineState State() const { return m_state; }
  bool InStartupHold(uint32_t nowMs) const;
  bool InGrace(uint32_t nowMs) const;
  bool MonitorAllowed(double celsius, uint32_t nowMs) const;

private:
  EngineState m_state = EngineState::Unknown;
  bool m_grace = false, m_startKnown = false;
  uint32_t m_startAt = 0;
  double m_startCelsius = 0, m_lastCelsius = 0;
  bool m_hasLast = false;
  bool m_enabled = false, m_everKnown = false;
  uint32_t m_enabledAt = 0;
};
